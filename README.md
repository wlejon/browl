# browl

[![CI](https://github.com/wlejon/browl/actions/workflows/ci.yml/badge.svg)](https://github.com/wlejon/browl/actions/workflows/ci.yml)
[![CodeQL](https://github.com/wlejon/browl/actions/workflows/codeql.yml/badge.svg)](https://github.com/wlejon/browl/actions/workflows/codeql.yml)

C++20 client library for Wayland desktop shell and application protocols:
layer-shell panels/docks, xdg windows and popups, foreign toplevels, session
lock, screencopy, idle control, and seat input/selections. Objects are RAII
wrappers delivering immutable snapshots into a thread-safe `EventQueue`.

Part of the **[bro ecosystem](https://github.com/wlejon/bro/blob/main/docs/ecosystem.md)**,
alongside [brodisplays](https://github.com/wlejon/brodisplays) and
[brocompositor](https://github.com/wlejon/brocompositor).

## Platforms & Scope

- **Linux**: Native Wayland client using `libwayland-client`,
  `libwayland-cursor`, and `libxkbcommon`. Works against any Wayland compositor
  (queryable via `Display::has_*()`; wlroots compositors expose all 19 bound
  extension protocols (plus core Wayland)).
- **Windows & macOS**: Compiles and links cleanly with zero Wayland
  dependencies; `Display::connect()` fails cleanly with
  `browl::unavailable_reason()`.

## Quick Start

```cpp
#include <browl/browl.h>

std::string error;
auto display = browl::Display::connect("", &error); // $WAYLAND_DISPLAY
if (!display) return fail(error);

browl::LayerSurfaceConfig cfg{
    .name_space = "panel",
    .layer = browl::Layer::Top,
    .anchor = browl::Anchor::Top | browl::Anchor::Left | browl::Anchor::Right,
    .size = {0, 30},
    .exclusive_zone = 30,
};
auto panel = display->create_layer_surface(cfg);
panel->commit();

display->roundtrip();
for (auto& ev : display->events().drain()) {
    if (auto* c = std::get_if<browl::LayerConfigureEvent>(&ev)) {
        auto pool = display->create_shm_pool(c->width * c->height * 4);
        auto buf = pool->allocate_buffer(c->width, c->height, c->width * 4, 0 /* ARGB8888 */);
        panel->ack_configure(c->serial);
        panel->attach_buffer(buf->wl_buffer_ptr());
        panel->damage(0, 0, c->width, c->height);
        panel->commit();
    }
}
```

## Building

Requires CMake 3.24+ and a C++20 compiler. Linux needs `libwayland-dev`,
`libwayland-bin`, and `libxkbcommon-dev` (Arch: `wayland libxkbcommon`), plus
`sway` for real-compositor tests; Windows and macOS need no extra libraries.

```bash
# Linux / macOS
cmake -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-release
ctest --test-dir build-release --output-on-failure
```

```powershell
# Windows (MSVC)
cmake -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

### Consuming in CMake

```cmake
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/bro_deps.cmake)
bro_dependency(browl)
target_link_libraries(your_target PRIVATE browl::browl)
```

Options: `BROWL_BUILD_TESTS`, `BROWL_COVERAGE`, `BROWL_ENABLE_API` (Bronze JS
binding on Linux).

## Documentation

- [Wayland Protocols, Architecture & Tests](docs/protocols.md) — full protocol
  version table, header reference, session-lock semantics, `HeadlessCompositor`
  and headless `sway` test fixtures, and CI matrix.

## License

[MIT](LICENSE)
