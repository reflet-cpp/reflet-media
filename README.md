# reflet-media

Optional media codec kit for [Reflet](https://github.com/reflet-cpp/reflet), built on top of `Reflet::Graphics`.

## Codecs

- `gif.h` / `gif.cpp` — Animated GIF decoder and GPU upload helper.
- `qoi.h` — Header-only Quite OK Image (QOI) decoder.
- `tvg.h` — Header-only TinyVG binary vector decoder.

## Quick start

Place as a sibling checkout (`../reflet-media`), submodule (`reflet_kits/media/`), or pass `-DREFLET_KIT_MEDIA_DIR=/path/to/reflet-media`, then link `Reflet::Kit::Media`.

For standalone builds against an installed Reflet prefix:

```bash
cmake -S . -B build -DCMAKE_PREFIX_PATH=/path/to/reflet-install
cmake --build build
```

## Integration hooks

- Configure summary: self-registers `REFLET_ENABLE_GIF` when defined via `reflet_kit_register_summary_option`.
- Tests: self-registers `reflet_kit_media_tests` (`RefletKitMediaTests`) and appends `tests/test_images_and_animated_icons.cpp` when `RefletImageData` and `RefletMultiAtlasTestData` are present.
- Benchmarks: self-registers `benchmarks/bench_media_pipeline.cpp` on the `pipeline` runner via `reflet_kit_register_benchmarks`.

## License

PolyForm Small Business License 1.0.0. See [LICENSE](LICENSE).
