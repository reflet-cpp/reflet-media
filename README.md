# reflet-media

[![CI](https://github.com/reflet-cpp/reflet-media/actions/workflows/ci.yml/badge.svg)](https://github.com/reflet-cpp/reflet-media/actions/workflows/ci.yml)
[![OpenSSF Scorecard](https://api.scorecard.dev/projects/github.com/reflet-cpp/reflet-media/badge)](https://scorecard.dev/viewer/?uri=github.com/reflet-cpp/reflet-media)
[![C++20/23/26](https://img.shields.io/badge/C%2B%2B-20%2F23%2F26-blue.svg)](https://en.cppreference.com/w/cpp/23)
[![Platforms](https://img.shields.io/badge/Platforms-Linux%20%7C%20Windows%20%7C%20macOS%20%7C%20Android%20%7C%20Web-lightgrey.svg)](#connect-with-cmake)
[![License](https://img.shields.io/badge/License-Apache_2.0-blue.svg)](LICENSE)

Cross-platform media codec kit for [Reflet](https://github.com/reflet-cpp/reflet), built on top of `Reflet::Graphics`.

## Codecs

- `gif.h` / `gif.cpp` — Animated GIF decoder and GPU upload helper.
- `qoi.h` — Header-only Quite OK Image (QOI) decoder.
- `tvg.h` — Header-only TinyVG binary vector decoder.

## Connect with `reflet` CLI

Run inside a project directory with `reflet.toml`:

```bash
reflet kit add media                    # sibling ../reflet-media
reflet kit add media --source github    # fetch from GitHub via CMake
reflet kit add media --source submodule # vendor into kits/media
```

This updates `reflet.toml` and regenerates `reflet.config.cmake` and `reflet.kits.cmake`:

```toml
[kits]
source = "github"
enabled = ["media"]
```

Link the target in `CMakeLists.txt`:

```cmake
target_link_libraries(my_app PRIVATE Reflet::Kit::Media)
```

See [kits-and-registry.md](https://github.com/reflet-cpp/reflet-buildtools/blob/main/docs/kits-and-registry.md) for registry sync and custom kit options.

## Connect with CMake

Enable the kit via `reflet_configure(KITS MEDIA)` or `-DREFLET_KITS=MEDIA`. Reflet resolves it from `-DREFLET_KIT_MEDIA_DIR=/path/to/reflet-media`, submodule `reflet_kits/media/`, sibling `../reflet-media`, `CMAKE_PREFIX_PATH`, or GitHub when `REFLET_OFFLINE=OFF`:

```cmake
reflet_configure(KITS MEDIA)
target_link_libraries(my_app PRIVATE Reflet::Kit::Media)
```

Standalone build against an installed Reflet prefix:

```bash
cmake -S . -B build -DCMAKE_PREFIX_PATH=/path/to/reflet-install
cmake --build build
```

## Minimal usage

```cpp
#include <reflet_kits/media/media_kit.h>
```

## Integration hooks

- Configure summary: self-registers `REFLET_ENABLE_GIF` when defined via `reflet_kit_register_summary_option`.
- Tests: self-registers `reflet_kit_media_tests` (`RefletKitMediaTests`) and appends `tests/test_images_and_animated_icons.cpp` when `RefletImageData` and `RefletMultiAtlasTestData` are present.
- Benchmarks: self-registers `benchmarks/bench_media_pipeline.cpp` on the `pipeline` runner via `reflet_kit_register_benchmarks`.

## License

Apache License 2.0. See [LICENSE](LICENSE).
