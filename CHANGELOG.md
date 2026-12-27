# Changelog

Changes in Reikai's fork of [mpreg-ca/imagedecoder](https://github.com/mpreg-ca/imagedecoder).

## [19.1.0] - 2026-12-27

Based on upstream 19.

### Fixed

- **Streamed WebP images respect orientation** even when the EXIF data follows
  the pixels. Animated WebP reports the frame count when the stream ends.
- **AVIF grids avoid repeatedly converting earlier rows** as more tiles arrive.
  Conversion includes the neighbouring rows needed for chroma interpolation.
- **PNGs with unusable colour primaries keep their gamma correction** when the
  optional RGB profile cannot be built.
- **Closing an Android decoder invalidates its borrowed partial frame.** Whole
  frames stay readable until closed. Native failure paths release their handles.
