# reflet-media

Optional media codec kit for [Reflet](https://github.com/reflet-cpp/reflet), built on top of `Reflet::Graphics`.

## Codecs

- `gif.h` / `gif.cpp` — Animated GIF decoder & GPU upload helper.
- `qoi.h` — Header-only Quite OK Image (QOI) decoder.
- `tvg.h` — Header-only TinyVG binary vector decoder.

## Usage

Place as a sibling checkout (`../reflet-media`), submodule (`reflet_kits/media/`), or pass `-DREFLET_KIT_MEDIA_DIR=/path/to/reflet-media`.
Link `Reflet::Kit::Media`.
