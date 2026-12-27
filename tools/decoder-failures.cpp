// GNU ld's --wrap confines allocation failure to the exact call under test.
// See tools/TESTING.md for how to link against the normal static library.
#include "decoder_png.h"
#include "decoder_webp.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <new>

using namespace imagedecoder;

static int profiles, releases, demuxes;
static bool fail_copy;

extern "C" cmsHPROFILE __wrap_cmsCreate_sRGBProfile() {
  ++profiles;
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

int main(int argc, char **argv) {
  if (argc != 4) return 2;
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
      decoder.mark_complete();
      if (!decoder.decode({}).finished || decoder.frame_count() != 2) return 1;
      puts("animation opened before EOF and completed without reopening");
      return 0;
    }
  }
  return 1;
}
