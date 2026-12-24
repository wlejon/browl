# browl Wayland Protocols, Architecture & Tests

## Architecture & Platform Semantics

`browl` wraps client-side Wayland objects in RAII handles and delivers
compositor state as immutable snapshots plus events on a thread-safe
`EventQueue` that the host drains on its own thread.

- **Linux**: Requires `libwayland-client`, `libwayland-cursor`, `libxkbcommon`,
  and `wayland-scanner`. Runs against any compositor offering the needed
  protocols (wlroots-based compositors such as `sway` expose all of them;
  others expose a subset queryable via `Display::has_*()`).
- **Windows & macOS**: Configures and builds with clean stubs and no Wayland
  dependencies. The full API compiles and links unconditionally, and
  `Display::connect()` fails with `browl::unavailable_reason()` rather than
  returning broken objects.

### Session Lock Semantics

Only `SessionLock::unlock_and_destroy()` unlocks a session. Destroying a locked
`SessionLock` without calling `unlock_and_destroy()` leaves the session locked
(the compositor displays a solid colour once the client disconnects), matching
the `ext-session-lock-v1` protocol contract for crashed lockers.

## Bound Wayland Protocols

| Protocol | Interface | Bound up to |
| :--- | :--- | :--- |
| Layer shell | `zwlr_layer_shell_v1` | v4 |
| XDG shell (windows, popups) | `xdg_wm_base` | v6 |
| XDG decoration | `zxdg_decoration_manager_v1` | v1 |
| XDG output | `zxdg_output_manager_v1` | v3 |
| XDG activation | `xdg_activation_v1` | v1 |
| XDG toplevel icon | `xdg_toplevel_icon_manager_v1` | v1 |
| Viewporter, fractional scale | `wp_viewporter`, `wp_fractional_scale_manager_v1` | v1, v1 |
| Presentation time | `wp_presentation` | v2 |
| Data device (clipboard, DnD) | `wl_data_device_manager` | v3 |
| Primary selection | `zwp_primary_selection_device_manager_v1` | v1 |
| Text input | `zwp_text_input_manager_v3` | v1 |
| Cursor shape | `wp_cursor_shape_manager_v1` | v1 |
| Pointer constraints, relative pointer | `zwp_pointer_constraints_v1`, `zwp_relative_pointer_manager_v1` | v1, v1 |
| Foreign toplevel management | `zwlr_foreign_toplevel_manager_v1` | v3 (bound lazily on first `foreign_toplevel_manager()` call) |
| Session lock | `ext_session_lock_manager_v1` | v1 |
| Screencopy | `zwlr_screencopy_manager_v1` | v3 (shm buffers) |
| Idle inhibit | `zwp_idle_inhibit_manager_v1` | v1 |
| Idle notify | `ext_idle_notifier_v1` | v1 |
| Core | `wl_compositor`, `wl_subcompositor`, `wl_shm`, `wl_output`, `wl_seat` | v6, v1, v1, v4, v9 |

`protocols/` vendors 20 XML specs: the 19 extension protocols above plus `tablet-v2.xml` (referenced by `cursor-shape-v1.xml`). `wl_compositor` and `wl_seat` bind up to the lesser of the compositor's advertised version, the target version above, and the linked `libwayland` interface version.

## Header Reference

| Header | Contents |
| :--- | :--- |
| `display.h` | `Display`: connect, dispatch, capability queries, factories, outputs and seats |
| `layer_surface.h` | `LayerSurface`: layer, anchors, margins, exclusive zone, keyboard interactivity, configure/ack, popups |
| `popup.h` | `Positioner`, `Popup`: anchor rect, gravity, constraint adjustment, reposition, grab |
| `foreign_toplevel.h` | `ForeignToplevelManager`, `ForeignToplevel`: title, app id, states, outputs, parent; activate, close, (un)maximize, (un)minimize, (un)fullscreen |
| `session_lock.h` | `SessionLock`, `SessionLockSurface`: lock, per-output lock surfaces, `unlock_and_destroy()` |
| `screencopy.h` | `ScreenCopyManager`, `ScreenCopyFrame`: output or region capture into shm, flags, damage, timestamps |
| `idle_inhibit.h`, `idle_notify.h` | `IdleInhibitor`, `IdleNotification` (idled / resumed) |
| `shm_pool.h` | `ShmPool`, `ShmBuffer`: memfd-backed `wl_shm` pools that grow without invalidating existing buffers |
| `subsurface.h` | `Subsurface`: a surface that moves with a window (`wl_subsurface`), with input of its own: a client-drawn title bar |
| `window.h` | `Window`: xdg toplevel with title, app id, size limits, decorations, maximize/fullscreen, icon, scale (fractional or integer), viewport, map/unmap, configure acks |
| `keymap.h` | `Keymap`: the seat's xkb keymap, thread-safe keysym and modifier queries |
| `output.h`, `seat.h` | `Output`, `Seat`: compositor snapshots; seat input (pointer, keyboard, touch, text input), cursors, selections, drag and drop |
| `events.h`, `event_queue.h` | Snapshot types, `ShellEvent` variant, `EventQueue` |
| `types.h` | Shared geometry, anchor/layer/edge enums, and capability/result types |
| `api.h` | Bronze JavaScript API registration entry point (`browl_api`, Linux only) |
| `browl.h` | Master umbrella header |

## CMake Options & Dependency Resolution

- `BROWL_BUILD_TESTS`: Build tests (default `ON` when top-level, `OFF` when
  included via `add_subdirectory`).
- `BROWL_COVERAGE`: Instrument the build for `gcov` coverage (GCC/Clang).
- `BROWL_ENABLE_API`: Build the standalone Bronze JavaScript API (default `ON`
  when top-level on Linux; `bronze` with `brass` resolved from `../bronze` or
  GitHub `main` via `cmake/bro_deps.cmake`).

Ecosystem consumers declare `browl` via `bro_dependency()`: an existing target
wins, else `../browl`, else GitHub `main` fetched at configure time (override
with `-DFETCHCONTENT_SOURCE_DIR_BROWL=<path>`).

## Test Suite & Fixtures

`tests/check.h` holds test assertions (active in every configuration, no
`assert()`). Tests that cannot run in the current environment exit with code 77
and `ctest` reports them as skipped, never passed.

| Test | Platform | Target / Environment | Oracle |
| :--- | :--- | :--- | :--- |
| `test_event_queue` | Everywhere | None | Ordering, timed waits, wake hook, four producers against a draining consumer |
| `test_unavailable` | Windows, macOS | None | `connect()` fails with `unavailable_reason()` |
| `test_display`, `test_layer_surface`, `test_popup`, `test_foreign_toplevel`, `test_session_lock`, `test_idle`, `test_screencopy`, `test_shm_pool`, `test_window`, `test_input`, `test_selection` | Linux | `HeadlessCompositor` (test double) | Wire marshalling and conversion of scripted events into snapshots and queue entries; for `test_shm_pool`, the pool's own memory |
| `test_hardening` | Linux | `HeadlessCompositor` + raw Unix socketpair | Malformed wire bytes (EOF, truncated headers, bogus IDs/opcodes) and API edge-case hardening |
| `test_sway_shell` | Linux with sway | Headless sway | Sizes sway configures (output size; space left by an exclusive zone), popup placement and slide-back, and composited pixels read back with screencopy (whole output and region) |
| `test_sway_toplevel` | Linux with sway | Headless sway + second client | Window as sway reports it (title, app id, output, activation, retitle); fullscreen and close requested through `browl` arriving at the window |
| `test_keymap` | Linux | None | Keymap compiled from text: keysyms, modifiers, compose |
| `test_sway_window` | Linux with sway | Headless sway + virtual keyboard + second client | Configured size, decorations (server-side; client-side when floating), keyboard focus and keys through sway's keymap, clipboard and primary selection between clients, presentation feedback, activation tokens raising a window, unmap/map |
| `test_sway_lock_idle` | Linux with sway | Headless sway | Idled after timeout and not while a visible surface inhibits; lock surface shown on output; second lock refused while one holds and accepted after unlock; dropping a locked lock does not reveal the desktop |
| `browl_test_api`, `browl_test_api_gc_stress` | Linux (when API enabled) | `HeadlessCompositor` | Bronze JavaScript bindings (`browl_api`) and GC stress/poison pass (`BRONZE_GC_STRESS=1;BRONZE_GC_POISON=1`) |

`browl_drag_source` (`tests/tool_drag_source.cpp`) is also built on Linux when tests are enabled as a manual drag-and-drop test client (not registered with ctest).

### Fixtures & CI Environment

- **`HeadlessCompositor`** (`tests/headless_compositor*.cpp`): Hand-written
  in-process `wayland-server` advertising every global `browl` binds and
  sending scripted protocol events, including ones a real compositor cannot
  emit on demand (`closed`, `popup_done`, `finished`, `resumed`, failed
  capture).
- **Headless sway tests**: `tests/run-headless-sway.sh` launches an isolated
  headless `sway` per test (private `XDG_RUNTIME_DIR`, pixman software
  renderer, no physical input devices) passed via `BROWL_TEST_WAYLAND_DISPLAY`.
  Tests never touch the desktop's `$WAYLAND_DISPLAY`; when `sway` or
  `wayland-server` is absent they exit 77 (skipped).
- **Not exercised against a real compositor**: `resumed` idle event (no
  simulated input devices in this sway setup), popup grabs (require input),
  maximize/minimize through foreign toplevel (not implemented by sway), and
  keyboard interactivity.
- **CI**: Runs the Linux suite (including `sway`) on Ubuntu 24.04 (`sway` 1.9,
  wlroots 0.17) and verified on Arch Linux (`sway` 1.12). Logs end with skipped
  tests and exact reasons (`.github/ci/ctest.sh`).
