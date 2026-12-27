// GNU ld's --wrap confines allocation failure to the exact call under test.
// See tools/TESTING.md for how to link against the normal static library.
#include "decoder_avif.h"
#include "decoder_png.h"
#include "decoder_webp.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <new>

using namespace imagedecoder;

static int profiles, rgb_profiles, releases, demuxes;
static bool fail_copy;

extern "C" cmsHPROFILE __wrap_cmsCreate_sRGBProfile() {
  ++profiles;
  return nullptr;
}

extern "C" cmsHPROFILE __wrap_cmsCreateRGBProfile(const cmsCIExyY *,
                                                 const cmsCIExyYTRIPLE *,
                                                 cmsToneCurve *const[3]) {
  ++rgb_profiles;
  return nullptr;
}

extern "C" int __real_WebPDemuxGetChunk(const WebPDemuxer *, const char *,
                                       int, WebPChunkIterator *);
extern "C" int __wrap_WebPDemuxGetChunk(const WebPDemuxer *d, const char *tag,
                                       int nth, WebPChunkIterator *it) {
  int found = __real_WebPDemuxGetChunk(d, tag, nth, it);
  fail_copy = found && !memcmp(tag, "EXIF", 4);
  return found;
}

extern "C" void *__real__Znwm(size_t);
extern "C" void *__wrap__Znwm(size_t bytes) {
  if (fail_copy) {
    fail_copy = false;
    throw std::bad_alloc();
  }
  return __real__Znwm(bytes);
}

extern "C" void __real_WebPDemuxReleaseChunkIterator(WebPChunkIterator *);
extern "C" void __wrap_WebPDemuxReleaseChunkIterator(WebPChunkIterator *it) {
  ++releases;
  __real_WebPDemuxReleaseChunkIterator(it);
}

extern "C" void __real_WebPDemuxDelete(WebPDemuxer *);
extern "C" void __wrap_WebPDemuxDelete(WebPDemuxer *d) {
  ++demuxes;
  __real_WebPDemuxDelete(d);
}

static std::vector<uint8_t> read_bytes(const char *path) {
  std::ifstream input(path, std::ios::binary);
  if (!input) throw std::runtime_error(path);
  return {std::istreambuf_iterator<char>(input), {}};
}

static uint32_t converted;
extern "C" avifResult __real_avifImageYUVToRGB(const avifImage *, avifRGBImage *);
extern "C" avifResult __wrap_avifImageYUVToRGB(const avifImage *image,
                                               avifRGBImage *rgb) {
  converted += image->height;
  return __real_avifImageYUVToRGB(image, rgb);
}

// Each newly decoded cell row can also fix two rows at its 4:2:0 edge.
// A decoder that delays all output until EOF must fail this check.
static bool check_grid(const std::vector<uint8_t> &grid) {
  AvifDecoder decoder;
  DecodeOptions opts;
  opts.output_mode = OutputMode::Rgba8;
  uint32_t rows = 0, partials = 0;
  size_t at = 0;
  while (at < grid.size()) {
    size_t length = std::min<size_t>(157, grid.size() - at);
    decoder.push_data(grid.data() + at, length);
    at += length;
    if (at == grid.size()) decoder.mark_complete();
    const auto step = decoder.decode(opts);
    if (step.complete) {
      // Count actual conversion work as well as the advertised dirty bands.
      // Each boundary needs at most two edge rows and two rows of context.
      return step.finished && partials >= 2 && converted >= 512 &&
             converted <= 512 + 4 * partials;
    }
    if (!step.changed) continue;
    const auto &r = step.rect;
    if (r.x != 0 || r.width != 256 || r.y > rows || rows - r.y > 2 ||
        r.y + r.height <= rows || r.y + r.height > 512) {
      return false;
    }
    rows = r.y + r.height;
    ++partials;
  }
  return false;
}

int main(int argc, char **argv) {
  if (argc != 5 && argc != 6) return 2;
  if (argc == 6) {
    if (!check_grid(read_bytes(argv[5]))) return 1;
    puts("AVIF grid produced incremental row updates");
  }
  const auto png = read_bytes(argv[1]);
  const auto webp = read_bytes(argv[2]);
  const auto animation = read_bytes(argv[3]);

  try {
    PngDecoder decoder;
    decoder.set_data(png.data(), png.size());
    decoder.read_header();
    return 1;
  } catch (const std::runtime_error &) {
    if (profiles != 1) return 1;
    puts("sRGB allocation failure rejected");
  }

  const auto chroma = read_bytes(argv[4]);
  for (bool srgb : {false, true}) {
    PngDecoder decoder;
    decoder.set_data(chroma.data(), chroma.size());
    DecodeOptions opts;
    opts.output_mode = OutputMode::Rgba8;
    opts.srgb_output = srgb;
    const int before = rgb_profiles;
    const auto step = decoder.decode(opts);
    const std::vector<uint8_t> expected{112, 142, 229, 255, 228, 158, 175, 255};
    if (!step.finished || rgb_profiles != before + 1 || decoder.buffer() != expected)
      return 1;
  }
  puts("unavailable RGB profile preserved gamma-corrected pixels");

  try {
    WebpDecoder decoder;
    decoder.set_data(webp.data(), webp.size());
    decoder.read_header();
    return 1;
  } catch (const std::bad_alloc &) {
    if (releases != 1 || demuxes != 1) return 1;
    puts("EXIF allocation failure released both handles exactly once");
  }

  WebpDecoder decoder;
  for (size_t i = 0; i + 1 < animation.size(); i++) {
    decoder.push_data(&animation[i], 1);
    if (decoder.read_header()) {
      if (decoder.decode({}).complete) return 1;
      decoder.push_data(&animation[i + 1], animation.size() - i - 1);
      BaseDecoder &stream = decoder;
      stream.mark_complete();
      if (stream.frame_count() != 2) {
        fprintf(stderr, "missing WebP frame count at EOF before first decode\n");
        return 1;
      }
      if (!decoder.decode({}).finished || decoder.frame_count() != 2) return 1;
      puts("animation opened before EOF and completed without reopening");
      return 0;
    }
  }
  return 1;
}
