# browl: Agent Guide

## Role & API Surface
- **Role**: C++20 Wayland client library for desktop shell and application protocols (layer-shell, xdg-shell/popups, foreign toplevels, session lock, screencopy, idle inhibit/notify, seat input/selections/DnD, text-input, shm pools). Compiles clean unavailable stubs on Windows and macOS with zero Wayland dependencies.
- **Namespace**: `browl` (umbrella header `<browl/browl.h>`).
- **JS API status**: Ships optional Linux-only `browl_api` (`bro.wl` namespace, controlled by `BROWL_ENABLE_API`, `ON` top-level on Linux / forced `OFF` off Linux) via `<browl/api.h>` and `src/api/`.
- **Consumers**: `bro` (Linux Wayland client integration).

## Build & Test
```bash
# Linux / macOS (Ninja)
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure

# Windows (MSVC / Visual Studio 2022)
cmake -B build
cmake --build build --config Release --parallel 4
ctest --test-dir build -C Release --output-on-failure
```
- Top-level Ninja builds set `BRO_COMPILE_JOBS` (default 4) and `BRO_LINK_JOBS` (default 2) job pools.
- Linux tests run against an in-process `HeadlessCompositor` (`test_*`) and isolated headless `sway` (`test_sway_*`, skipping exit 77 if `sway` is absent); `browl_drag_source` is built as a manual test client (not a ctest).
- When `BROWL_ENABLE_API=ON` (Linux) and `BRASS_HOST_BACKEND` is set, ctest runs `browl_test_api` and `browl_test_api_gc_stress`.

## CMake Targets & Options
- **Targets**: `browl` (alias `browl::browl`, static library), `browl_protocols` (Linux object library), optional `browl_api` (Linux).
- **Options**:
  - `BROWL_BUILD_TESTS` (`ON` top-level / `OFF` embedded): build ctest suite and `browl_drag_source`.
  - `BROWL_ENABLE_API` (`ON` top-level on Linux / forced `OFF` on Windows & macOS): build `browl_api`.
  - `BROWL_COVERAGE` (`OFF`): atomic gcov instrumentation (GCC/Clang, top-level only).

## Dependencies
- Core `browl`: zero sibling dependencies.
  - Linux: `wayland-client`, `wayland-cursor`, `xkbcommon`, `wayland-scanner`, `Threads`; tests also require `wayland-server` (and optionally `sway`).
  - Windows / macOS: zero external libraries.
- Optional `browl_api` (Linux): resolves `bronze` (`GITHUB wlejon/bronze`, pulling `brass`) via `cmake/bro_deps.cmake` (existing target → sibling `../<name>` → GitHub `main` head; no git submodules or commit pins).

## Directory Map
- `include/browl/`: public headers (`browl.h`, `api.h`, `types.h`, `display.h`, `window.h`, `layer_surface.h`, `popup.h`, `foreign_toplevel.h`, `session_lock.h`, `screencopy.h`, `idle_inhibit.h`, `idle_notify.h`, `shm_pool.h`, `keymap.h`, `output.h`, `seat.h`, `events.h`, `event_queue.h`).
- `protocols/`: 20 vendored Wayland XML protocol specs processed by `wayland-scanner` (19 bound extensions plus `tablet-v2.xml`, required by `cursor-shape-v1.xml`).
- `src/`: Linux Wayland client implementations, `src/api/` (`browl_api`), and `src/unavailable/browl.cpp` (Windows/macOS stubs).
- `tests/`: `HeadlessCompositor`, `sway_harness`, ctests, and `tool_drag_source.cpp`.
- `docs/protocols.md`: bound protocol versions, headers, and test suite.

## Invariants
- Keep every source and documentation file strictly under 1,000 lines; decompose oversized files.
- Edit sibling dependencies in `../bronze` or `../brass`, never inside `_deps/<name>-src`.
- Preserve `ext-session-lock-v1` safety: only `SessionLock::unlock_and_destroy()` unlocks; destroying a locked `SessionLock` without unlocking must leave the session locked.
- Headless sway tests must run in isolated `XDG_RUNTIME_DIR` sessions and never touch the host's `$WAYLAND_DISPLAY`.
