# Feature toggles: build options and environment variables

As of 2026-12-16 (commit `306ee7f`). This page collects every switch that turns a part of NewGUI on or off, or chooses between alternatives, and says where each one is implemented.

NewGUI has no central feature-flag mechanism. The switches sit on four levels:

| Level | Decides | Set by | Implemented in |
|---|---|---|---|
| [1. vcpkg features](#1-vcpkg-features) | which dependencies vcpkg builds | the CMake options of level 2 | [`vcpkg.json`](https://github.com/dirkjink/NewGUI/blob/main/vcpkg.json), [`libngui/cmake/NguiVcpkgFeatures.cmake`](https://github.com/dirkjink/NewGUI/blob/main/libngui/cmake/NguiVcpkgFeatures.cmake) |
| [2. CMake options](#2-cmake-options) | which libraries and programs are built | `-D…` or the presets | [`CMakeLists.txt`](https://github.com/dirkjink/NewGUI/blob/main/CMakeLists.txt), [`libngui/CMakeLists.txt`](https://github.com/dirkjink/NewGUI/blob/main/libngui/CMakeLists.txt) |
| [3. Detected macros](#3-macros-cmake-sets-by-itself) | which platform integrations are compiled into the SDL3 platform | CMake, from the headers it finds | [`libngui/cmake/libngui-sdl3.cmake`](https://github.com/dirkjink/NewGUI/blob/main/libngui/cmake/libngui-sdl3.cmake) |
| [4. Run time](#4-run-time) | which backend, platform, look and settings a program uses | the application's code, then environment variables | the registries and `Application` |

Level 1 follows level 2: the CMake options choose the vcpkg features (since finding 75, see [section 5](#5-known-weaknesses)).

## 1. vcpkg features

The manifest [`vcpkg.json`](https://github.com/dirkjink/NewGUI/blob/main/vcpkg.json) has no default features. Before the first `project()`, where the vcpkg toolchain reads `VCPKG_MANIFEST_FEATURES`, `ngui_vcpkg_features_from_options()` adds the feature of each CMake option that is on, and `tests` when the tests, the test kit or the fuzz targets are built (`BUILD_TESTING` and `LIBNGUI_BUILD_TESTS` default to ON). It runs in the workspace's `CMakeLists.txt` and in `libngui/CMakeLists.txt` when libngui is built on its own; the configuration prints the result (`vcpkg features from the options: …`). The presets set only the options.

Features named in `VCPKG_MANIFEST_FEATURES` directly stay: a consumer of an installed libngui, such as the standalone tests, names the features that installation needs. A feature named directly whose option is off gives a CMake warning, since vcpkg would build it for nothing.

| Feature | Dependencies | Needed for |
|---|---|---|
| `tests` | GoogleTest, libpng | the tests and the test kit |
| `text` | HarfBuzz, libunibreak, SheenBidi | the text subsystem `ngui::text` |
| `svg` | lunasvg (with plutovg) | the vector icons `ngui::svg` |
| `skia` | Skia (png, freetype, gl, pdf), FreeType | the Skia backend `ngui::skia` |
| `blend2d` | Blend2D | the second backend `ngui::blend2d` |
| `sdl3` | SDL3 (x11, wayland, dbus on Linux), D-Bus | the SDL3 platform `ngui::sdl3` |
| `accessibility` | accesskit-c (overlay port `vcpkg-ports/accesskit-c`) | screen readers, inside `ngui::sdl3` |
| `bench` | Google Benchmark, libpng | the benchmarks `ngui_bench` |

## 2. CMake options

### Components

Each option builds one library of its own. The core library `ngui::ngui` contains no `#ifdef` for any of them. The options are defined in [`libngui/CMakeLists.txt`](https://github.com/dirkjink/NewGUI/blob/main/libngui/CMakeLists.txt). The libraries but SDL3 are made by its function `libngui_add_library()`: target `libngui_<name>`, alias `ngui::<name>`.

| Option | Default | Builds | Needs the vcpkg feature | Built in (under `libngui/`) |
|---|---|---|---|---|
| `LIBNGUI_WITH_TEXT` | OFF | `ngui::text` | `text` | `cmake/libngui-optional-libraries.cmake` |
| `LIBNGUI_WITH_SVG` | OFF | `ngui::svg` | `svg` | `cmake/libngui-optional-libraries.cmake` |
| `LIBNGUI_WITH_SKIA` | OFF | `ngui::skia` | `skia` | `cmake/libngui-optional-libraries.cmake` |
| `LIBNGUI_WITH_BLEND2D` | OFF | `ngui::blend2d` | `blend2d` | `cmake/libngui-optional-libraries.cmake` |
| `LIBNGUI_WITH_SDL3` | OFF | `ngui::sdl3` | `sdl3` | `cmake/libngui-sdl3.cmake` |
| `LIBNGUI_WITH_ACCESSKIT` | OFF | the AccessKit bridge inside `ngui::sdl3` | `accessibility` | `cmake/libngui-sdl3.cmake`; needs `LIBNGUI_WITH_SDL3` |

An option that is ON turns its vcpkg feature on (section 1). `ngui::remote` (remote control and recording, ADR-154) needs none: it has no third-party code and is always built. A program gets it by linking it and calling `remote::install()`.

### Other options

| Option | Default | Effect | Defined at |
|---|---|---|---|
| `LIBNGUI_HIDE_SDL` | ON, OFF on macOS | hides SDL's symbols from applications that use `ngui::sdl3` (ADR-120) | `libngui/CMakeLists.txt` |
| `LIBNGUI_WITH_SOUND` | ON | interface sounds in `ngui::ngui` (ADR-163); OFF compiles `sound/null_sound.cpp` in place of `sound/sound.cpp`: the API stays and does nothing (`sound::is_available()`); with it `platform/sdl3/null/null_sound_player.cpp` in place of the player of `ngui::sdl3` and its sounds; off in the CI job "Default options" | `libngui/CMakeLists.txt` |
| `LIBNGUI_BUILD_TESTS` | ON when NewGUI is the top-level project | unit, fuzz-regression and functional tests | `libngui/CMakeLists.txt` |
| `LIBNGUI_BUILD_TESTKIT` | OFF | the test kit `ngui::testkit` for applications | `libngui/CMakeLists.txt` |
| `LIBNGUI_BUILD_TESTKIT_MAIN` | ON | with the test kit, also `ngui::testkit_main` (needs GoogleTest) | `libngui/CMakeLists.txt` |
| `LIBNGUI_BUILD_API_DOCS` | OFF | the target `libngui_api_docs` (Doxygen) | `libngui/CMakeLists.txt` |
| `LIBNGUI_CHECK_EACH_HEADER` | OFF | compiles each public header in a source of its own in the check of ADR-129; on in the CI job "Default options" | `libngui/tests/platform_macros/CMakeLists.txt` |
| `LIBNGUI_FUZZING` | OFF | the fuzz targets as libFuzzer executables (Clang) | `libngui/CMakeLists.txt` |
| `NEWGUI_BUILD_DEMO` | OFF | `ngui-demo`, `ngui-gallery` and `ngui-showcase`; the demo needs text, SVG, Skia and SDL3, the gallery and the showcase text, SVG and Skia or Blend2D, and each names a missing one (`ngui_demo/CMakeLists.txt:21-26`, `ngui_gallery/CMakeLists.txt:24-33`, `ngui_showcase/CMakeLists.txt:24-33`) | `CMakeLists.txt:34` |
| `NEWGUI_BUILD_GALLERY` | OFF | `ngui-gallery` alone, for its screenshots without a screen (preset `bench`) | `CMakeLists.txt:37` |
| `NEWGUI_BUILD_BENCHMARKS` | OFF | `ngui-bench`; turns on the test kit without its main | `CMakeLists.txt:40` |

### Presets

[`CMakePresets.json`](https://github.com/dirkjink/NewGUI/blob/main/CMakePresets.json) sets both lists, the vcpkg features and the options, for each preset:

| Preset | vcpkg features | Options ON |
|---|---|---|
| `base` (and `dev`, `ci`, `shared`, `multi`, `asan`, `tsan`, `ci-msvc`, `shared-msvc`) | `tests;text;svg` | `TEXT`, `SVG` |
| `skia`, `skia-msvc` | `tests;text;svg;skia;sdl3;blend2d;accessibility` | `TEXT`, `SVG`, `SKIA`, `BLEND2D`, `SDL3`, `ACCESSKIT`, `NEWGUI_BUILD_DEMO` |
| `tidy` | as `skia`, plus `bench` | as `skia`, plus `NEWGUI_BUILD_BENCHMARKS` |
| `docs` | as `skia` | as `skia` without the demo, plus `LIBNGUI_BUILD_API_DOCS` |
| `fuzz` | as `base` | `LIBNGUI_FUZZING` |
| `fuzz-skia` | `tests;text;svg;skia` | `LIBNGUI_FUZZING`, `SKIA` |
| `bench` | `text;svg;skia;blend2d;bench` | `TEXT`, `SVG`, `SKIA`, `BLEND2D`, `NEWGUI_BUILD_BENCHMARKS`, `NEWGUI_BUILD_GALLERY` |

### Installed package

`find_package(libngui)` finds the dependencies of the libraries that were actually installed ([`libngui/cmake/libngui-config.cmake.in`](https://github.com/dirkjink/NewGUI/blob/main/libngui/cmake/libngui-config.cmake.in)). An application links the components it wants, for example `ngui::skia`, and an absent component is an absent target.

The system icons that are not built into the library are the install component `libngui_icons` (`share/libngui/icons/haiku`). It is installed by default; `cmake --install <dir> --component libngui_icons` installs it alone. When it is present, the package sets `LIBNGUI_ICON_DIR` to the directory, for `IconUtils::set_system_icon_directory()`, `NGUI_ICON_DIR` or a copy beside the application.

## 3. Macros CMake sets by itself

Nobody sets these by hand. CMake defines them when it finds the system headers a feature needs; the libraries themselves come with `dlopen()` at run time, as SDL loads them. All of them are `PRIVATE` to `libngui_sdl3_exposed` ([`libngui/cmake/libngui-sdl3.cmake`](https://github.com/dirkjink/NewGUI/blob/main/libngui/cmake/libngui-sdl3.cmake)):

| Macro | Condition (Linux) | Enables |
|---|---|---|
| `LIBNGUI_WITH_XLIB` | `X11/Xlib.h` found | the question whether a compositing manager runs under X11 (`has_transparent_windows()`), with the Xlib loader `linux/private/xlib.hpp` |
| `LIBNGUI_WITH_WAYLAND_INPUT_SHAPE` | `wayland-client-core.h` found | where transparent windows take the mouse, under Wayland |
| `LIBNGUI_WITH_X11_INPUT_SHAPE` | `X11/extensions/shape.h` and Xlib found | the same under X11 |

The Windows and macOS parts need no macros: `if(WIN32)` and `if(APPLE)` add their source files. Nor do the desktop's notifications and accent color on Linux: when the CMake target `dbus-1` exists, `dbus_notifications.cpp` and `dbus_accent.cpp` are compiled, else `null_notifications.cpp` and `null_accent.cpp`, which offer none. Drag and drop with other programs under X11 (XDND) and the windows' order there (`Window::send_behind()`) come with the same loader (`x11_drag_drop.cpp`, `x11_windows.cpp`); without Xlib's headers `null_drag_drop.cpp` and `null_stacking.cpp` offer neither.

Programs outside the library:

| Macro | Set when | Defined at |
|---|---|---|
| `NGUI_DEMO_WITH_BLEND2D` | the target `ngui::blend2d` exists | `ngui_demo/CMakeLists.txt:43-46` |
| `NGUI_GALLERY_WITH_SKIA`, `NGUI_GALLERY_WITH_BLEND2D`, `NGUI_GALLERY_WITH_SDL3` | the target `ngui::skia`, `ngui::blend2d` or `ngui::sdl3` exists | `ngui_gallery/CMakeLists.txt:47-53` |
| `NGUI_SHOWCASE_WITH_SKIA`, `NGUI_SHOWCASE_WITH_BLEND2D`, `NGUI_SHOWCASE_WITH_SDL3` | the target `ngui::skia`, `ngui::blend2d` or `ngui::sdl3` exists | `ngui_showcase/CMakeLists.txt:57-63` |
| `NGUI_BENCH_WITH_BLEND2D` | the target `ngui::blend2d` exists | `ngui_bench/CMakeLists.txt:52` |
| `LIBNGUI_TEST_HEY`, `LIBNGUI_TEST_REPLAY`, `LIBNGUI_HAIKU_ICONS_DIR` | tests only: paths of tools and data | `libngui/cmake/libngui-unit-tests.cmake` |

## 4. Run time

### Components are turned on by the application's code

A component that was built does nothing until the program installs it. The demo shows the full set (`ngui_demo/ngui_demo/ngui_demo.cpp`, function `run`):

| Component | How a program turns it on |
|---|---|
| Skia, Blend2D | `gfx::SkiaBackend::add_to_registry(gfx::BackendRegistry::get_default())`, `gfx::Blend2DBackend::add_to_registry(…)` (priorities 100 and 50) |
| SDL3 platform | `platform::SdlPlatform::add_to_registry(platform::PlatformRegistry::get_default())`, then `app.use_platform({})` |
| Text | `text::TextSystem::set_default(…)` with a `text::FontTextSystem` |
| Vector icons | `gfx::VectorIconRenderer::set_default(…)` with a `svg::LunaSvgRenderer` |
| AccessKit | built into `ngui::sdl3`, active with the SDL3 platform |

Each registry starts with one entry of its own:
- the backend registry has `dump` with priority 0 (`libngui/libngui/gfx/backend_registry.cpp:32`);
- the platform registry has `headless` with priority -1, which is chosen only by name, so that "a program without a display must not run unseen" (`libngui/libngui/platform/platform_registry.cpp:31-35`).

An application that never calls `use_platform()` runs without a platform: its loop works, but it has no windows on screen.

### Environment variables

All of them are read through `ngui::details::environment_variable()` ([`libngui/libngui/private/foundation/environment.cpp`](https://github.com/dirkjink/NewGUI/blob/main/libngui/libngui/private/foundation/environment.cpp)), the test kit's too. Under MSVC it uses `_dupenv_s`, because `std::getenv` raises warning C4996.

One rule for the values (since finding 76), in `environment.cpp`:
- **Words** (`light`, `gpu`, …) are compared without regard to case (`environment_choice()`).
- **Switches** are on for `1`, `true`, `yes` and `on`, off for `0`, `false`, `no`, `off` and the empty value (`environment_switch()`).
- **An unknown value** is warned about once per variable, by default on stderr (`set_diagnostic_handler()`), as `ngui: NGUI_COLOR_SCHEME = "purple": unknown, not light, dark or system; ignored`, and changes nothing.
- Names (of a look, a backend, a platform) are compared exactly.

Except where noted, the code is in `libngui/libngui/application.cpp`.

| Variable | Values | Read | Code instead | Unknown value | Implemented at |
|---|---|---|---|---|---|
| `NGUI_PLATFORM` | name of a registered platform (`sdl3`, `headless`) | at `use_platform()` without a name | `app.use_platform("sdl3")` | `use_platform()` fails with `not_found` | `platform/platform_registry.cpp:86-90` |
| `NGUI_BACKEND` | name of a registered backend (`skia`, `blend2d`, `dump`) | each time a window, bitmap or platform creates a backend | `BackendRegistry::create_preferred(name)` | creating the backend fails with `not_found`, as for `NGUI_PLATFORM` (since finding 39) | `gfx/backend_registry.cpp` (`create_preferred`) |
| `NGUI_RENDERER` | `cpu`, `gpu` | when the SDL3 platform is created | `SdlPlatform::set_gpu_rendering(true)` | a warning, CPU | `platform/sdl3/sdl_platform.cpp` (`SdlPlatform::create`) |
| `NGUI_LOOK_PATH` | directories of look plugins, separated as `PATH` is (`:`, `;` on Windows) | `Application` constructor | `LookRegistry::load_plugins(directory)` | a warning per plugin on stderr | `:188-217` |
| `NGUI_CONTROL_LOOK` | id of a look (`be`, `haiku`, `flat`, a plugin's) | `Application` constructor | `LookRegistry::set_current(id)` | a warning on stderr, then `be` | `:220-232`, `look/look_registry.cpp:187` |
| `NGUI_WINDOW_FRAMES` | `look`, `look:<id>`, `system` | `Application` constructor | `Application::set_window_frames()` | a warning, ignored | `window_frames_from_environment()` |
| `NGUI_COLOR_SCHEME` | `light`, `dark`, `system` | `Application` constructor | `Application::set_color_scheme()` | a warning, ignored | `color_scheme_from_environment()` |
| `NGUI_DARK_COLORS` | `designed`, `inverted` | `Application` constructor | `Application::set_dark_colors()` | a warning, ignored | `dark_colors_from_environment()` |
| `NGUI_ACCENT_COLOR` | `system`, `look`, `#rrggbb` | `Application` constructor | `Application::set_accent_color()` | a warning, ignored | `accent_color_from_environment()` |
| `NGUI_SYSTEM_FONTS` | `look`, `on`, `off` | `Application` constructor | `Application::set_system_fonts()` | a warning, ignored | `system_fonts_from_environment()` |
| `NGUI_BLENDING` | `linear`, `encoded` | `Application` constructor | `Application::set_blending()` | a warning, ignored | `blending_from_environment()` |
| `NGUI_COMMAND_KEY` | `ctrl`, `alt` | `Application` constructor | `Application::set_command_key()` | a warning, ignored | `command_key_from_environment()` |
| `NGUI_REMOTE_CONTROL` | a switch | `Application` constructor | `Application::enable_remote_control()` | a warning, off; without `remote::install()` a message on stderr | `Application` constructor |
| `NGUI_RECORD` | file name | `Application` constructor | `Application::start_recording(file)` | an error on stderr, also without `remote::install()` | `:369-378` |
| `NGUI_SOUND` | a switch, on if unset | once, at the first use of `ngui::sound` | `sound::set_enabled()`; `NGUI_SOUND=0` takes precedence | a warning, ignored | `sound/sound.cpp` |
| `NGUI_TRACE_FRAME` | a switch | once, at first use | none | a warning, off | `frame_trace.cpp` |
| `NGUI_ICON_DIR` | directory of the system icons | at each icon lookup without a directory set in code | `IconUtils::set_system_icon_directory()`, which takes precedence | an icon is not found | `gfx/icon_utils.cpp:318-326` |
| `NGUI_LANGUAGE` | list of languages, before `LANGUAGE`, `LC_ALL`, `LC_MESSAGES`, `LANG`; `x-pseudo` for pseudo-localization | when the preferred languages are first needed | `LocaleRoster::set_preferred_languages()` | the next variable in the list | `locale/languages.cpp:131` |
| `NGUI_UPDATE_SNAPSHOTS` | a switch | test kit, once | `--update-snapshots` (read afterwards, wins) | a warning, off | `test/snapshot.cpp` (`SnapshotSettings::from_environment`) |
| `NGUI_SNAPSHOT_DIR` | directory of the reference images | test kit, once | `--snapshot-dir=` | – | `test/snapshot.cpp:127` |
| `NGUI_SNAPSHOT_REPORT_DIR` | directory of the failure reports | test kit, once | `--snapshot-report-dir=` | – | `test/snapshot.cpp:131` |

Remote control and recording are off unless they are asked for (rules T4 and T5). The environment variable counts as that request: whoever sets it agrees.

### Precedence

- **Settings of the application** (frames, colors, blending, Command key, look): the `Application` constructor reads the environment once. A setter that the program calls afterwards overrides it.
- **Backend and platform:** a name passed in code takes precedence over `NGUI_BACKEND` or `NGUI_PLATFORM`. Without a name, the variable decides, and without the variable the priority decides: the candidates are tried, highest priority first, until one can be made. A name, given or set, must exist.
- **Icon directory:** `IconUtils::set_system_icon_directory()` takes precedence over `NGUI_ICON_DIR`.
- **Snapshots:** the command-line flags of `ngui::testkit_main` take precedence over the variables.

## 5. Known weaknesses

The [API consistency analysis of 2026-12-16](assessment/API_CONSISTENCY-2026-12-16T15-02-14.md) records three findings about the toggles; all three are fixed:

- **Finding 75: two switches per component** (fixed in PR #442).
  - The vcpkg feature and the CMake option had to be kept in step by hand in every preset; now the options choose the features (section 1).
  - Two pairs still differ in name (`accessibility`/`LIBNGUI_WITH_ACCESSKIT`, `bench`/`NEWGUI_BUILD_BENCHMARKS`); only `NguiVcpkgFeatures.cmake` pairs them.
  - A feature named directly without its option gives a warning.
- **Finding 76: unknown values** (fixed in PR #442).
  - An unknown value was ignored, warned about, reported as an error, or replaced by a fallback, depending on the variable; now every variable with words or a switch warns once and changes nothing.
  - Switches accepted only `1`, so `NGUI_REMOTE_CONTROL=true` did nothing and `NGUI_UPDATE_SNAPSHOTS=true` turned updating *off*.
- **Finding 39: backend and platform registries** (fixed in PR #439). `NGUI_BACKEND` and `NGUI_PLATFORM` treated an unknown name and a failing factory differently; both now follow the precedence above.
