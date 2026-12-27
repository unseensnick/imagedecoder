#!/bin/sh
# Link the Linux failure probes into a separate binary so production builds
# never redirect allocations or decoder calls through the test wrappers.
set -eu
. tools/harness-flags.sh
c++ -std=c++20 -O2 -Isrc $INC tools/decoder-failures.cpp \
  -o build/decoder-failures -L"$F/lib" -limagedecoder $LIBS \
  -Wl,--wrap=cmsCreate_sRGBProfile,--wrap=cmsCreateRGBProfile \
  -Wl,--wrap=WebPDemuxGetChunk,--wrap=_Znwm \
  -Wl,--wrap=WebPDemuxReleaseChunkIterator,--wrap=WebPDemuxDelete,--wrap=avifImageYUVToRGB
FAILURE_TEST=build/decoder-failures sh tools/run-tests.sh
