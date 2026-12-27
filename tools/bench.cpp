// bench <load|bands|whole> <file> <sample> <reps>: best wall time (ms) of a decode,
// 19 full-width bands for `bands`. Built and run by tools/bench.sh.
#include "decoder_factory.h"
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>
using namespace imagedecoder;
static bool positive(const char *text, int &value) {
  const char *end = text + strlen(text);
  const auto number = std::from_chars(text, end, value);
  return number.ec == std::errc{} && number.ptr == end && value > 0;
}

int main(int argc, char **argv) try {
  int sample, reps;
  if (argc != 5 || (strcmp(argv[1], "load") && strcmp(argv[1], "bands") &&
                    strcmp(argv[1], "whole")) ||
      !positive(argv[3], sample) || !positive(argv[4], reps)) {
    fprintf(stderr, "usage: bench <load|bands|whole> <file> <sample> <reps>\n");
    return 2;
  }
  const char *mode = argv[1];
  std::ifstream f(argv[2], std::ios::binary);
  if (!f) throw std::runtime_error("Cannot open input");
  std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), {});
  const uint32_t s = sample;
  DecodeOptions o; o.output_mode = OutputMode::Rgba8;
  double best = 1e30;
  for (int i = 0; i < reps; i++) {
    auto dec = create_decoder(data.data(), data.size());
    if (!dec) throw std::runtime_error("Unsupported image");
    dec->set_data(data.data(), data.size());
    if (!dec->read_header()) throw std::runtime_error("Incomplete header");
    if (!strcmp(mode, "load")) { best = 0; continue; }
    const uint32_t W = dec->info.width, H = dec->info.height;
    auto t0 = std::chrono::steady_clock::now();
    if (!strcmp(mode, "whole")) {
      dec->decode_region(o, nullptr, s);
    } else {
      const uint32_t band = (H + 18) / 19;
      for (uint32_t y = 0; y < H; y += band) {
        InvalidRect r{0, y, W, std::min(band, H - y)};
        dec->decode_region(o, &r, s);
      }
    }
    best = std::min(best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
  }
  printf("%.1f\n", best);
} catch (const std::exception &error) {
  fprintf(stderr, "bench: %s: %s\n", argv[2], error.what());
  return 1;
}
