# NewGUI

<!-- main is checked at night, so a new commit has no result until then.
     The build badge shows the required check "Build" on main, not the
     workflow: a macOS job that gets no runner fails the workflow while
     "Build" only warns about it (build.yml, job "build"). Back to the
     workflow badge once the macOS jobs fail the check again. -->
[![Build](https://img.shields.io/github/check-runs/dirkjink/NewGUI/main?nameFilter=Build&label=Build)](https://github.com/dirkjink/NewGUI/actions/workflows/build.yml?query=branch%3Amain)
[![CodeQL](https://github.com/dirkjink/NewGUI/actions/workflows/codeql.yml/badge.svg?branch=main)](https://github.com/dirkjink/NewGUI/actions/workflows/codeql.yml)
[![Docs](https://github.com/dirkjink/NewGUI/actions/workflows/docs.yml/badge.svg?branch=main)](https://dirkjink.github.io/NewGUI/)
[![Coverage](https://dirkjink.github.io/NewGUI/coverage/badge.svg)](https://dirkjink.github.io/NewGUI/coverage/)
[![OpenSSF Scorecard](https://api.scorecard.dev/projects/github.com/dirkjink/NewGUI/badge)](https://scorecard.dev/viewer/?uri=github.com/dirkjink/NewGUI)
[![License](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![C++](https://img.shields.io/badge/C%2B%2B-23-00599C?logo=cplusplus&logoColor=white)](https://en.cppreference.com/w/cpp/23)
[![Last commit](https://img.shields.io/github/last-commit/dirkjink/NewGUI)](https://github.com/dirkjink/NewGUI/commits/main)
[![Issues](https://img.shields.io/github/issues/dirkjink/NewGUI)](https://github.com/dirkjink/NewGUI/issues)

A cross-platform UI toolkit in C++23. Its architecture is modeled on the Interface Kit of [Haiku](https://www.haiku-os.org/): one looper per window, messages, a persistent view tree, constraint layout and interchangeable looks. Drawing goes through an interchangeable canvas layer; the target renderer is Skia.

<!-- The pictures are drawn by ngui-gallery (ngui_gallery/) in the Docs
     workflow from the commit it deploys, and published on the docs site;
     nothing here is a screenshot taken by hand. -->
<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="https://dirkjink.github.io/NewGUI/gallery/gallery-haiku-dark.png">
    <img alt="A file browser made of NewGUI's controls in the look Haiku: a menu bar, a toolbar, a sidebar of places, a table of files and an inspector with tabs, check boxes, radio buttons, a switch, a slider, a spinner and a color well" src="https://dirkjink.github.io/NewGUI/gallery/gallery-haiku-light.png" width="900">
  </picture>
</p>
<p align="center"><sub>Every control is NewGUI's own, drawn by the look Haiku; the same window in the looks <a href="https://dirkjink.github.io/NewGUI/gallery/gallery-be-light.png">BeOS</a> and <a href="https://dirkjink.github.io/NewGUI/gallery/gallery-flat-light.png">Flat</a>, light and dark, is on the <a href="https://dirkjink.github.io/NewGUI/#the-looks">docs site</a>. The window is <a href="ngui_gallery/README.md"><code>ngui-gallery</code></a>.</sub></p>

**Status:** version 0.x. There is no stable API yet: a minor version may break it ([ADR-142](docs/adr/142-versions-in-0x.md)).

## Documents

The docs site **<https://dirkjink.github.io/NewGUI/>** contains these documents, the test evidence (every test of the last run on `main` with its rationale), the coverage report and the API reference. Everything except the documents themselves is regenerated on every run.

| Document | Contents |
|---|---|
| [`docs/feature-overview.md`](docs/feature-overview.md) | What the library can do, explained for readers without prior knowledge, with dependencies, settings and glossary |
| [`docs/canvas-core-profile-specification.md`](docs/canvas-core-profile-specification.md) | Specification of the canvas layer, the backends, looks, export, screenshots and the test kit |
| [`docs/project-structure.md`](docs/project-structure.md) | Layout of the packages and their rules on one page |
| [`CONVENTION.md`](CONVENTION.md) | The conventions on one page: the template's rules in short, linked to its specification, then NewGUI's deviations, API rules, directories and build (section "NewGUI") |
| [`docs/TOOLSET.md`](docs/TOOLSET.md) | Supported versions of compilers and tools |
| [`docs/VCPKG.md`](docs/VCPKG.md) | Dependencies via vcpkg: rules, SBOM, recipes |

## Building

### Prerequisites

The supported versions are in [`docs/TOOLSET.md`](docs/TOOLSET.md).

- CMake 3.28 or newer and Ninja
- a C++23 compiler: GCC 13+, Clang 19+, MSVC 2022 or Xcode's Clang
- [vcpkg](https://github.com/microsoft/vcpkg), with the environment variable `VCPKG_ROOT` pointing to the vcpkg directory ([`docs/VCPKG.md`](docs/VCPKG.md))

The dependencies are listed in `vcpkg.json`, the registry baseline in `vcpkg-configuration.json`. vcpkg installs them automatically at configure time.

### Repository layout

The repository is a workspace of packages in the canonical layout [P1204R0](https://wg21.link/P1204R0) (`CONVENTION.md`, section N5.1): `libngui/` is the library package (headers and sources in `libngui/libngui/`, included as `<libngui/…>`, unit tests `*.test.cpp` and fuzz targets `*.fuzz.cpp` next to them, functional tests in `libngui/tests/`), `ngui_hey/` and `ngui_replay/` are the program packages of the tools, `ngui_demo/` that of the demo (`build/skia/ngui_demo/ngui-demo`, with the presets `skia` and `skia-msvc`), `ngui_gallery/` that of the gallery, one window that shows how NewGUI looks, and its screenshots (`build/skia/ngui_gallery/ngui-gallery`, the same presets and `docs`), `ngui_showcase/` that of the showcase, a window per topic with a monitor of its messages (`build/skia/ngui_showcase/ngui-showcase`, the presets `skia` and `skia-msvc`), `ngui_bench/` that of the benchmarks (preset `bench`). Each package also builds on its own, against an installation of the library. Each program package has a README on building and using it: [`ngui_demo`](ngui_demo/README.md), [`ngui_gallery`](ngui_gallery/README.md), [`ngui_showcase`](ngui_showcase/README.md), [`ngui_hey`](ngui_hey/README.md), [`ngui_replay`](ngui_replay/README.md), [`ngui_bench`](ngui_bench/README.md).

### Build and test

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

Everything in one step, with warnings as errors, as in CI (on Windows `ci-msvc`):

```sh
cmake --workflow --preset ci
```

### Presets

| Preset | Build type | Notes |
|---|---|---|
| `dev` | Debug | for development, static, unit and functional tests |
| `shared` | Debug | `libngui` as a shared library, functional tests |
| `shared-msvc` | Release | `libngui` as DLLs on Windows, functional tests, warnings as errors |
| `ci`, `ci-msvc` | Release | warnings as errors, without absolute paths in the objects (`ci`) |
| `multi` | Debug and Release | Ninja Multi-Config in one build directory |
| `tidy` | Debug | clang-tidy on every compiled file, with all backends of Linux, the demo and the benchmarks (CMake 3.30+) |
| `asan` | Debug | AddressSanitizer and UndefinedBehaviorSanitizer |
| `tsan` | Debug | ThreadSanitizer; in CI only in the nightly runs on `main` |
| `docs` | Debug | coverage with all backends, SDL3 and AccessKit, JUnit output of the tests, API reference (needs GCC or Clang, Doxygen 1.9.8+, on Linux the headers for X11 and Wayland) |
| `fuzz`, `fuzz-skia` | RelWithDebInfo | libFuzzer programs with ASan and UBSan (needs Clang: `CC=clang CXX=clang++`), `fuzz-skia` for the targets that draw with Skia |
| `skia`, `skia-msvc` | RelWithDebInfo | with Skia, Blend2D, SDL3 and AccessKit from the vcpkg ports: Skia backend (`ngui::skia`), SDL3 platform (`ngui::sdl3`), the demo `ngui-demo` (package `ngui_demo/`), the gallery `ngui-gallery` (package `ngui_gallery/`) and the showcase `ngui-showcase` (package `ngui_showcase/`); the first build of Skia takes a long time, after that it comes from vcpkg's binary cache. On Linux SDL3 needs the development headers of the window system: `sudo apt install libx11-dev libxext-dev libwayland-dev wayland-protocols libxkbcommon-dev libegl-dev` |
| `bench` | Release | benchmarks of the CPU path and the gallery, which draws the site's screenshots |

All presets build the text subsystem (`ngui::text`, feature `text`: HarfBuzz, libunibreak and the bundled fonts) and the vector icons (`ngui::svg`, feature `svg`: lunasvg).

### Using NewGUI in an application

After installation, another application includes NewGUI with `find_package(libngui CONFIG)` and links `ngui::ngui` and the libraries it needs. An application registers the text system and the icon renderer, with `TextSystem::set_default()` and `VectorIconRenderer::set_default()`; without an icon renderer `Alert` shows no type icon. For remote control and recording it links `ngui::remote` and calls `ngui::remote::install()` before it makes its `Application`; that turns neither of them on.

## Features

### Icons

The icons are Haiku's own, converted to SVG (`libngui/data/icons/haiku/svg/`, 708 icons, MIT): the icons NewGUI itself shows are built into the library; `IconUtils::get_system_icon()` fetches the rest by name (such as `"Folder_generic"`) from the icon directory an application specifies with `IconUtils::set_system_icon_directory()` or `NGUI_ICON_DIR`. An installation brings them as the component `libngui_icons` (`share/libngui/icons/haiku`), and `find_package(libngui)` names that directory in `LIBNGUI_ICON_DIR`.

NewGUI evaluates Haiku's levels of detail, which the SVGs carry as CSS media queries, for the drawn size, so small icons are drawn simpler, as in Haiku; and like Haiku's icon renderer it blends icons in linear light (gamma 2.2), so semi-transparent shadows and edges are as light as in Haiku.

### File types

As in Haiku, file types come via `MimeType` (`<libngui/mime_type.hpp>`) from Haiku's own MIME database (177 types with description and extensions, built into the library, generated by `libngui/tools/mime/generate-mime-table.py`); `MimeType::guess_mime_type()` detects the type from the file name. `IconUtils::get_file_icon()` returns the icon of a file as Haiku's Tracker shows it (folder, volume, program, link or the icon of its type, otherwise that of its supertype), for example for custom file lists; `get_type_icon()` returns that of a type.

### Cursors

Mouse cursors can be drawn from SVG too: `Cursor::from_svg(svg, scale)` draws them at the size of the SVG (times the screen's scale), and the SVG itself sets the hotspot, with a circle without radius in the units of its `viewBox`: `<circle id="ngui.hotspot" cx="2" cy="2" r="0"/>`, or with a radius that draws nothing (`fill="none"`), which an SVG editor can pick and move.

### System fonts

`FontTextSystem::create(text::system_font_source())` uses the system's fonts for characters the bundled fonts lack and offers them via `Font`. On Windows they come from DirectWrite, on Linux from the system's fontconfig, which is loaded only at run time and is therefore not needed for building; `create_bundled()` stays with the bundled fonts.

### Drawing backends

Drawing uses Skia, on the CPU or via OpenGL on the GPU (phase G: `SurfaceKind::gpu` via a window's GL context, `NativeWindow::gl_proc_address`). On request the SDL platform draws windows on the GPU (`NGUI_RENDERER=gpu` or `SdlPlatform::set_gpu_rendering(true)`): the windows record their DisplayLists, and the main thread renders them via the window's OpenGL context, because SDL3 allows OpenGL only there; without OpenGL they draw on the CPU, and popups always do.

Blend2D is a second, independent backend (vcpkg feature `blend2d`, `LIBNGUI_WITH_BLEND2D`), with which `NGUI_BACKEND=blend2d` starts any application. Both draw axis-aligned primitives identically, pixel for pixel (conformance level C1×); anti-aliased edges differ only within the limits of their rasterizers.

### Scripting and remote control

As in Haiku, applications can be controlled with scripting messages (`msg_get_property`, `msg_set_property`, `msg_count_properties`, `msg_execute_property` with specifiers, e.g. “`Value` of View `check` of Window `Settings`”): the application, windows, views, controls, text fields and lists have Haiku's standard properties; custom classes add theirs with `PropertyInfo` and `resolve_specifier()`.

From another process of the same user this works over a local socket (`<libngui/remote/remote_control.hpp>`) if the application contains the library `ngui::remote` ([ADR-154](docs/adr/154-remote-control-as-a-library.md)) and allows it: `Application::enable_remote_control()` or `NGUI_REMOTE_CONTROL=1`; otherwise remote control is off. Every connection identifies itself with a random token that the application, when remote control starts, writes to a file next to the socket that only the user can read (`remote::token_path()`); `remote::Client::connect()`, and with it `ngui-hey`, sends it along by itself. The tool `ngui-hey` speaks the language of Haiku's `hey`, for example `ngui-hey ngui-demo set Value of View slider of Window NewGUI to 30` for the demo's slider; `ngui-hey -l` lists the applications that allow it.

### Recording and replay

Input can be recorded and replayed in a test (`<libngui/remote/recording.hpp>`). This too is in `ngui::remote`. Recording happens only on explicit request: `Application::start_recording(file)` after the user has consented, or a start with `NGUI_RECORD=file`. Typing into password fields and into views marked private with `View::set_input_private()` appears in the file only masked. `ngui-replay --dump file` shows what was recorded. `test::Driver::replay()` plays the recording back headless with a virtual clock; this turns a bug from the field into a regression test.

### Accessibility

For screen readers every view says what it is (`<libngui/accessibility/accessibility.hpp>`): role, name, value, states and actions. A window builds a tree from that (`Window::get_accessible_tree()`); passwords never appear in it. The items of lists, trees, tabs and menus are nodes of their own; open menus belong to the tree of their window. A `ColumnListView` is a table: one row with the column headers, then, per visible row, one row with its cells, with row and column index; the focus is on the focus row. Texts come as lines with characters and words, with caret and selection, which a screen reader can also set. `Window::announce()` has a screen reader announce a text; a view with `set_live_region()` (such as a status line) is announced on every change. Views without a label of their own get their name with `View::set_accessible_name()`.

In the test kit `LIBNGUI_EXPECT_ACCESSIBILITY_SNAPSHOT` checks the tree, `Driver::perform_accessible_action()` triggers actions as a screen reader does, and the layout lint warns about controls without a name.

With the vcpkg feature `accessibility` (option `LIBNGUI_WITH_ACCESSKIT`, on in the presets `skia` and `docs`) the SDL platform passes the tree on to screen readers via [AccessKit](https://github.com/AccessKit/accesskit-c): on Linux via AT-SPI, on Windows via UI Automation, on macOS via NSAccessibility (with SDL's Cocoa windows). Screen readers can also operate controls. AccessKit comes as an overlay port of the prebuilt libraries of release 0.23.2 (`vcpkg-ports/accesskit-c`); Dependabot does not update it.

### macOS menu bar

On macOS (SDL's Cocoa driver) the menu bar at the top of the screen shows the `MenuBar` of the window in front, with submenus, check marks, disabled items and keyboard shortcuts (Cmd), plus an application menu (About, Services, Hide, Quit); the bar then hides itself in the window, and `menu_bar::set_uses_system_menu_bar(false)` keeps it there. `menus_beginning()` and `menus_ended()` run for these menus too.

### Tables

`ColumnListView` shows tables (`<libngui/widgets/column_list_view.hpp>`, field types in `<libngui/widgets/column_types.hpp>`): rows in columns with titles, subrows that expand and collapse, sorting by clicking a title (again for the other direction, with Shift by a further column), selection with mouse and keyboard, scroll bars and room for a status display. Columns can be moved with the mouse, resized (a double click on the edge fits them), dragged out of the title row, and shown and hidden via a menu (right-click); `save_state()` and `load_state()` preserve the arrangement. There are field types for text, date, size, integer, progress bar and bitmap. The demo shows them on the page “Files”. The API follows Haiku's `BColumnListView`; the code is an implementation of its own: Haiku's version is under the Open Tracker License, NewGUI stays pure MIT.

### SVG and PDF export

`gfx::export_svg()` writes a DisplayList as SVG (`SvgExportBackend`): deterministic, with gradients, clipping and embedded images, text as glyph outlines or as selectable `<text>`; `LIBNGUI_EXPECT_SVG_SNAPSHOT` compares the result with a reference file. With Skia, `gfx::export_pdf()` writes a DisplayList as a PDF page, and `gfx::PdfDocument` writes multi-page documents with pages in points (specification 19.4): vectors, text in embedded fonts (searchable), lossless images, without a date and therefore byte-identical for identical content. `Window::record()` and `View::record()` re-record windows and views for such an export, as `snapshot()` does for bitmaps.

### Printing

Printing works as in Haiku with `PrintJob` (`config_page()`/`config_job()` with dialogs of their own, asynchronous, `begin_job()`, `draw_view()`, `spool_page()`, `commit_job()`, pages in points); the pages go to the installed `PrintService`. `SkiaPrintService` (in `ngui::skia`, `SkiaPrintService::install()`) prints to a PDF file (printer `"PDF"`), on Linux, BSD and macOS via CUPS (via `dlopen`, without a build dependency) and on Windows via GDI (pages rasterized by Skia).

### Looks

Three looks are built in, all ported 1:1 from Haiku: `be` (BeOS, the default), `haiku` (Haiku's standard look with gradients) and `flat` (Haiku's flat look, derived from the Haiku look and with its measurements). A look also names its fonts (`LookInfo::fonts`): `be` draws in Liberation Sans and Mono, which come close to BeOS R5's Swis721 BT and Courier10 BT, `haiku` and `flat` in Noto Sans as Haiku does; both families are built in (`libngui/data/fonts/`), and what Liberation lacks comes from Noto first. `NGUI_CONTROL_LOOK=haiku` starts an application in the Haiku look; a look the backend cannot draw falls back to `be`.

At run time `LookRegistry::get_default().set_current("haiku")` switches the look of all windows (in the demo the menu “Look”); `Window::set_control_look()` gives a single window a look of its own, for example for a preview.

### Look plugins

More looks come as plugins (`<libngui/look/extension/look_plugin.hpp>`): a shared library that links `libngui` statically and exports its factory with `LIBNGUI_LOOK_PLUGIN()`. `LookRegistry::load_plugin()` or `load_plugins(directory)` load them, and at startup so do the directories from `NGUI_LOOK_PATH` (separated like `PATH`), so that `NGUI_CONTROL_LOOK` can choose a plugin look. A plugin must be built with the same compiler, the same standard library and the same version of the toolkit (`look_plugin_build_key()`) and draws only via its `DrawContext`. [`ngui-showcase`](ngui_showcase/README.md) loads a plugin from a file and shows why the loader refuses one.

### Colors

As in Haiku, the colors follow the UI colors: `Palette::current()` is what the application shows, a view remembers with `set_view_color()` the role of its color instead of the color, and a change reaches every window and every view as `msg_colors_updated` (Haiku's `B_COLORS_UPDATED`). By default NewGUI follows the system's choice between light and dark and shows Haiku's light or dark standard colors; `Application::set_color_scheme()` or `NGUI_COLOR_SCHEME=light|dark|system` fixes it. `Application::set_dark_colors(DarkColors::inverted)` or `NGUI_DARK_COLORS=inverted` computes the dark colors from the light ones, in every look. With SDL3 the choice comes via `SDL_GetSystemTheme()` (on Linux from the desktop's portal) and is applied at once when it switches.

In addition there is the system's accent color (on Linux from the portal, on Windows from the window manager's registry, on macOS `controlAccentColor`): as in Haiku's Appearance settings it becomes the color of progress bars, highlight and focus (`Palette::with_accent()`), also live; `Application::set_accent_color(AccentColor::look)` or `NGUI_ACCENT_COLOR=look` keeps the look's accent color instead, and `Application::set_accent_color(color)` or `NGUI_ACCENT_COLOR=#rrggbb` sets a custom one that applies in every color scheme. The headless platform emulates the color scheme and the accent color for tests; through `TestEnvironment` tests always show the light colors.

As in Haiku's app_server, drawing is gamma-naive, that is, in the sRGB-encoded values; with `Application::set_blending(gfx::extension::Blending::linear)` or `NGUI_BLENDING=linear` all windows blend in linear light (Skia, on the CPU as on the GPU; a backend without `gfx::Caps::linear_blending` stays gamma-naive); the icons always do, as in Haiku.

### Size of the interface

Windows follow the scaling the user set for the display. `Application::set_ui_scale(1.25F)` or `NGUI_UI_SCALE=1.25` enlarges or shrinks the whole interface on top of that, from 0.5 to 4: text, icons, borders and distances alike, drawn at the final resolution. It applies at once to all windows ([ADR-165](docs/adr/165-interface-scale.md)).

### Command key

As in Haiku, shortcuts use the Command key; on PC keyboards that is Alt (Alt+C copies). `Application::set_command_key(CommandKey::control)` or `NGUI_COMMAND_KEY=ctrl` makes Ctrl the Command key on Windows and Linux, as is usual there; Alt then takes over the role of Control, as with the corresponding option of Haiku's keyboard settings. Menus show the symbol of the chosen key next to their shortcuts. On macOS the Cmd key is the Command key (⌘ in menus) and Option is the Option key; the setting changes nothing there.

### Window frames

On request NewGUI draws the window frames itself, in the style of the look: `Application::set_window_frames(WindowFrames::look)` or the environment variable `NGUI_WINDOW_FRAMES=look`. Each of the three looks brings Haiku's decorator for this, ported line by line: `be` the BeDecorator (the yellow tab of BeOS R5), `haiku` the DefaultDecorator of Haiku's app_server, `flat` the FlatDecorator; the frame changes with the look, and the window is see-through next to the tab. With `set_window_frames(WindowFrames::look, id)` or `NGUI_WINDOW_FRAMES=look:id` the frame instead comes fixed from the look `id`, as Haiku chooses decorator and control look separately. The tab moves the window, with Shift it slides along the top edge; the bottom-right corner and, with the right mouse button, every edge change the size; `zoom()` follows Haiku. `frame()` and the coordinates of the views remain those of the content.

With SDL3 this works on Wayland, Windows and macOS, and on X11 with a compositor, Xwayland included (without one, black would remain next to the tab, so there the window system's frame stays); there the window system itself moves and resizes the window via SDL's hit test, and on Wayland there is no other way. Looks without a decorator (plugins) keep the window system's frame.

### Drag and drop

As in Haiku, `View::drag_message()` drags a message, usually from within `mouse_down()`: with an image (a `gfx::Bitmap` or the dragged part of the view) under the mouse pointer, across the views of all windows of the application, which receive `mouse_moved()` with the message as it passes; on release the view underneath receives the message with `was_dropped()`, `drop_point()` and the offset in the image, and its reply goes to the given handler.

With other programs it works via the MIME fields of the message (`TypeCode::mime`, name = MIME type; `"paths"` as `text/uri-list`): on Windows (OLE), macOS (NSPasteboard) and X11 (XDND) such a drag leaves the application's windows and goes to the program it lands on, with text, files and images also in the system's own formats; conversely a view receives everything another program drops, by MIME type (files still as `msg_simple_data` with `"paths"`).

On Wayland only files and text arrive (via SDL), and drags do not leave the application: SDL holds the only `wl_data_device` there and knows only these two formats; a second device alongside it would disable SDL's clipboard under GNOME. That stays so until SDL can do more; under XWayland (SDL's x11 driver, for example `SDL_VIDEO_DRIVER=x11`) XDND applies as on X11.

On X11 the mouse pointer shows during an outgoing drag whether the program underneath accepts it (copy or no drop, from the desktop's cursor theme), and data over 256 KiB goes in pieces in both directions (INCR).

A `TextView` drags its selection as in Haiku: moved within the same field, otherwise copied, also to other programs. A `ListView` (also `OutlineListView`) calls `InitiateDrag()` as in Haiku as soon as a pressed item is dragged five pixels; if the list starts a drag there, the selection stays as it was.

### Notifications

As in Haiku, system notifications go through `Notification` (`<libngui/notification.hpp>`): type (information, important, error, progress), group, title, text, icon and progress; with the same `message_id()` a notification replaces the previous one, for example for progress. Instead of launching a program as in Haiku, a click sends the message given to `set_on_click_message()` to the application.

On Linux the desktop shows them via D-Bus (`org.freedesktop.Notifications`), on Windows they appear as the balloon of an icon in the notification area (`Shell_NotifyIcon()`, from Windows 10 on as a toast; a new one replaces the one shown), on macOS they go through `UNUserNotificationCenter`, which macOS allows only for programs in an app bundle (otherwise `send()` returns `not_supported`). Without an icon of its own a notification shows Haiku's icon for its kind (`Notify_Notice`, `Notify_Achtung`, `Notify_Danger`). The headless platform keeps them and clicks them for tests (`notifications()`, `click_notification()`).

### Platforms

An application chooses its window system with `Application::use_platform()`: by name or, without a name, the preferred one of the `PlatformRegistry` (SDL3, after `SdlPlatform::add_to_registry()` has registered it). An application does not call SDL itself: the main thread, events and windows belong to the platform layer, and `ngui::sdl3` does not pass SDL's headers on. On Linux SDL's functions are hidden inside it (not yet on macOS): a call from the application does not link (option `LIBNGUI_HIDE_SDL`, ADR-120). `NGUI_PLATFORM=headless` or `use_platform("headless")` runs it without a window system (`HeadlessPlatform`): windows draw into CPU buffers on a virtual screen, with a virtual clipboard, and a placeholder answers file dialogs; this is how tests run in CI without a screen.

### Test kit

The test kit (`ngui::testkit`, `<libngui/test/driver.hpp>`) drives an application on the headless platform (an application that includes NewGUI with `add_subdirectory()` builds it with the option `LIBNGUI_BUILD_TESTKIT`, without NewGUI's own tests; it needs the vcpkg feature `tests`, with `LIBNGUI_BUILD_TESTKIT_MAIN=OFF` only libpng and no GoogleTest).

`TestEnvironment` sets up a controllable clock and English, `Driver` runs the application in a thread of its own, finds windows and views (`window("Title").find<Button>("ok")`, `find_by_label`, `find_by_path`), clicks, types and presses keys along the same path as real input, and waits with `wait_for_idle()` until there is nothing left to do; if the time runs out, the report says which looper is working on what.

### Snapshots and layout lint

`Window::snapshot()` and `View::snapshot()` redraw a window or a view into a `gfx::Bitmap` (from any thread, optionally with a crop rectangle, scaling and open menus), bit-identical to what the window shows; `capture_frame()` returns the image shown last, `encode_png()` turns it into a PNG, and `LIBNGUI_EXPECT_IMAGE_SNAPSHOT(window, …)` compares a window with its reference image. `LIBNGUI_EXPECT_LAYOUT_SNAPSHOT(window, …)` compares the view tree as text.

The layout lint (`<libngui/test/lint.hpp>`) checks windows for overlapping views, truncated texts (reported by the text system), views that are too small or stick out, and a tab order against the reading order; `lint_matrix()` repeats that for scales, pseudo-localization, a larger font and looks.

### Translations and formats

As in Haiku, translations go through `LIBNGUI_TRANSLATE()` (`<libngui/locale/catalog.hpp>`), in the context each file names in its constant `translation_context`, from gettext catalogs (`.mo`) that NewGUI reads itself: `LocaleRoster::get_default().load_catalog("domain")` looks for `locale/<language>/LC_MESSAGES/domain.mo` next to the program, for the user's languages (`LANGUAGE`, `LANG` …, on Windows the display languages). `xgettext --keyword=LIBNGUI_TRANSLATE --keyword=LIBNGUI_TRANSLATE_CONTEXT:1,2c --keyword=LIBNGUI_TRANSLATE_PLURAL:1,2` collects the texts; `NGUI_LANGUAGE=x-pseudo` shows a pseudo-localization (longer, accented texts) that makes layouts that are too tight and untranslated texts visible. The demo comes with a German translation (`ngui_demo/data/po/de.po`).

`NumberFormat`, `DateFormat` and `TimeFormat` write numbers, dates and times the way the system prescribes for the user's locale (on Linux the locale data of the C library, on Windows the system's format functions); `"C"` writes the same everywhere.

### Benchmarks

The benchmarks in the package `ngui_bench/` measure what a frame costs on the CPU (Google Benchmark, preset `bench`: `cmake --workflow --preset bench`, then `build/bench/ngui_bench/ngui-bench`): recording, rasterizing with Skia and Blend2D, presenting, per window size and scale. The docs workflow runs them and shows the values on the page “CPU path performance” of the docs site. A window rasterizes only the changed areas on the CPU (`gfx::Backend::begin_partial_frame()`); its surface keeps the rest, so a small change costs only a fraction of a full frame.

## CI and releases

### Build workflow

CI (`.github/workflows/build.yml`) runs the workflow `ci` with GCC 13 and 14 and Clang 19 and 20 on Linux, MSVC 2022 on Windows and Xcode's Clang on macOS (Apple Silicon), and the workflow `skia` on Linux, Windows and macOS. vcpkg is checked out there at exactly the commit of the registry baseline. In addition there are the presets `multi`, `shared`, `shared-msvc`, `asan` and `tidy`, in the nightly runs on `main` also `tsan`, the builds against an installation (library, tests and tools; demo and benchmarks with Skia) and spelling (codespell) and the copyright and license of every file (`reuse lint`). The job `Build` sums up the results and is the required check for `main`. After a merge, `main` itself is checked in the next night, not at once; a night without a new commit skips the jobs that build, test or check code, and on Mondays everything runs (ADR-097).

If a pull request changes only documentation (Markdown files outside `vcpkg-ports/`, `mkdocs.yml`, issue forms, the docs tooling, codespell's configuration, the license statements), it skips the jobs that build, test or check code; spelling, the rationale check and the docs site still run. In a pull request, `tidy` analyzes only the files the change can affect: the changed sources, those that include a changed header, and a program package whose build files changed (`.github/scripts/tidy-changed.py`, the template's rule [QA-4](https://dirkjink.github.io/cmake-canonical/spec/quality/#qa-4)). The nightly runs on `main` analyze every file, in a workflow of their own (`.github/workflows/tidy.yml`). Six jobs share the files in both. Temporarily (since 2026-11-30) the macOS jobs there only warn, because GitHub has too few macOS runners; they still run.

### Reproducibility and SBOM

The build workflow also checks that the build is reproducible (the workspace is built in two locations, and the checksums of libraries and programs must match). Besides that, it generates an SBOM (SPDX 2.3) of the shipped vcpkg dependencies and checks it against the [OSV database](https://osv.dev/), also weekly without a new commit. Details are in [`CONVENTION.md`](CONVENTION.md), section N5.2, and in [`docs/VCPKG.md`](docs/VCPKG.md).

### Releases

Releases (`release.yml`) carry a reproducible source archive, the SBOM and a signed SLSA provenance. The procedure and the verification are described in [`docs/RELEASE.md`](docs/RELEASE.md).

### Other workflows

More workflows: `docs.yml` (docs site to GitHub Pages, only built for PRs), `codeql.yml` (static analysis of C++ and the workflows), `scorecard.yml` (OpenSSF Scorecard), `release.yml` (release assets with provenance), `fuzz.yml` (nightly fuzzing with libFuzzer). Dependabot keeps the vcpkg baseline and the pinned actions up to date.

## License

MIT, see [`LICENSE`](LICENSE). Code taken over from Haiku is also under the MIT license and keeps its original copyright notices. Every file states its holders and its license in SPDX lines, or [`REUSE.toml`](REUSE.toml) does; the texts of the licenses are in `LICENSES/` (see [`CONVENTION.md`](CONVENTION.md), section N4). How to contribute: [`CONTRIBUTING.md`](CONTRIBUTING.md).
