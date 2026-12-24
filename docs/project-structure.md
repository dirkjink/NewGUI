# Project structure at a glance

A CMake workspace of independent packages in the layout of [P1204R0](https://wg21.link/P1204R0) (Canonical Project Structure), taken from the template [cmake-canonical](https://github.com/dirkjink/cmake-canonical). This page is the short version. The binding rules are the template's [specification](https://dirkjink.github.io/cmake-canonical/spec/) with NewGUI's deviations, summed up in the [conventions](https://github.com/dirkjink/NewGUI/blob/main/CONVENTION.md); the reasons behind the layout and the CMake rules are in the template's [CMake structure guide](https://github.com/dirkjink/cmake-canonical/blob/main/docs/cmake-project-structure-p1204r0-guide.md).

## Layout

```
NewGUI/
├── CMakeLists.txt             # assembles the packages; carries the release version
├── CMakePresets.json          # build policy: warnings, -Werror, static/shared, sanitizers
├── vcpkg.json                 # the dependencies of all packages, one feature per library
├── vcpkg-configuration.json   # registry baseline, overlay ports
├── vcpkg-ports/               # overlay ports (plutovg, lunasvg, libunibreak, accesskit-c)
├── libngui/                   # library package: core and all libraries
│   ├── CMakeLists.txt         # the core: names its sources and headers; includes cmake/libngui-*.cmake
│   ├── libngui/               # sources and headers side by side = include prefix
│   │   ├── window.hpp         # the core: #include <libngui/window.hpp>
│   │   ├── message.fuzz.cpp   # fuzz target next to the code
│   │   ├── window/ view/      # further sources of Window and View, no namespace, no public header
│   │   ├── private/           # the core's internal headers and their sources, never installed
│   │   │   └── foundation/    # helpers that know no other area
│   │   ├── widgets/           # an area: namespace ngui::widgets
│   │   │   ├── button.hpp     # #include <libngui/widgets/button.hpp>
│   │   │   ├── button.cpp
│   │   │   ├── menu.test.cpp  # unit test next to the code
│   │   │   ├── text_view/     # further sources of TextView, no namespace, no public header
│   │   │   └── private/       # the area's internal headers and their sources
│   │   ├── gfx/extension/     # API for implementers: ngui::gfx::extension
│   │   ├── platform/sdl3/     # a platform: its own directory, no namespace; linux/, macos/, windows/, null/ below
│   │   ├── details/           # installed, the platform configuration header
│   │   └── remote/details/    # installed, only for the workspace's tools
│   ├── tests/<group>/         # functional tests, a project of their own (libngui-tests)
│   ├── fuzz/                  # fuzz target scaffolding, corpora in fuzz/corpus/<target>/
│   ├── cmake/                 # libngui-*.cmake: SDL3, the optional libraries, unit tests, fuzz targets, installation; Ngui*.cmake
│   └── data/ docs/
├── ngui_hey/                  # program package: ngui_hey/ngui_hey/ngui_hey.cpp, README.md
├── ngui_replay/               # program package, README.md
├── ngui_demo/                 # program package: the demo, with po/, locale/ and README.md
├── ngui_gallery/              # program package: the gallery, one window and its screenshots, README.md
├── ngui_showcase/             # program package: the showcase, a window per topic, README.md
├── ngui_bench/                # program package: the benchmarks of the CPU path, README.md
├── docs/                      # project documents, concepts, ADRs, sources of the docs site
└── build/<preset>/            # everything a build produces; ignored
```

## Rules in brief

- **The package is the unit.** It contains one library or one program, has its own `project()` and configures, builds, tests and installs on its own. CI also builds every package on its own against an installation of `libngui` (jobs `standalone` and `standalone-programs`). The libraries `skia`, `blend2d`, `text`, `svg`, `sdl3` and `testkit` are targets in the package `libngui`, not packages of their own; options `LIBNGUI_WITH_*` enable them.
- **Includes always use the package prefix**, even inside the package itself: `#include <libngui/gfx/region.hpp>`.
- **File sets decide visibility:** public headers in `FILE_SET HEADERS`, generated ones (`libngui/version.hpp`, `libngui/export.hpp`) in `generated`, internal ones in `private`, which is never installed. What is not installed is not API. No public header includes an internal one.
- **Names:** target `libngui`, file `libngui.a`, export and alias `ngui::ngui`; the other libraries `libngui_skia` → `ngui::skia` and so on. Options and macros `LIBNGUI_*`, namespace `ngui`, a module as `ngui::<module>`; a program has its own namespace `<package>_app` (`ngui_hey_app`). File names in `lower_case` after the most important class, in the directory of its namespace (`widgets/button.hpp` for `widgets::Button`; directories such as `window/` and `widgets/text_view/` only sort sources, ADR-157); names in the code as the [conventions](https://github.com/dirkjink/NewGUI/blob/main/CONVENTION.md) ask, section 5, the compatibility layer included (section N3).
- **Exports:** Every library is compiled with hidden visibility and has its own export macro (`LIBNGUI_EXPORT` from `<libngui/export.hpp>`, `LIBNGUI_SKIA_EXPORT` and so on). A shared library exports only what is marked: classes with members in a source file or virtual functions, and free functions defined in source files (ADR-131).
- **Packages know each other only by the export name:** `if(NOT TARGET ngui::ngui) find_package(libngui ...)`. The same code then works in the workspace and against an installation.
- **Build policy lives in the presets, not in the packages' CMake files:** no warning flags, no `-Werror`, no `CMAKE_CXX_STANDARD`. Every target calls `ngui_configure_target()`: C++23 via `target_compile_features`, without compiler extensions, with MSVC `/utf-8 /Zc:__cplusplus /permissive-`. **Deviation from the template:** The function also sets `-ffile-prefix-map`, so that the build stays reproducible when an application includes NewGUI via `add_subdirectory()` (ADR-098); presets do not reach such an application.
- **Tests:**
  - Unit tests are `*.test.cpp` next to the code, one test program per file (`libngui.<path>.<name>.test`); they run in static builds and may include internal headers;
  - functional tests in `tests/<group>/` use only the public API, one test program per group (`libngui-tests.<group>`); they also run against the shared library (preset `shared`) and against an installation (job `standalone`);
  - code that processes data from outside or computes bounds gets a target `*.fuzz.cpp`; it runs in every test run as a regression over its corpus and nightly with libFuzzer;
  - snapshots (DisplayList, image) live in `libngui/tests/snapshots/`, one directory per look (`be/`, `haiku/`, `flat/`, `none/` for snapshots without a look);
  - every test starts with a rationale block (*What is tested*, *Success criteria*, *Why it matters*), from which the [test evidence](tests/test-evidence.md) page is generated.
- **Dependencies** come from vcpkg (manifest in the root directory, one feature per optional library, test dependencies in the feature `tests`) and reach a package only via `find_package` ([vcpkg](VCPKG.md)).
- **No submodules** (ADR-095): third-party code comes via vcpkg; if a port has to be adapted, it lives as an overlay port in `vcpkg-ports/` ([`vcpkg-ports/README.md`](https://github.com/dirkjink/NewGUI/blob/main/vcpkg-ports/README.md)).

## Presets

| Preset | For |
| --- | --- |
| `dev` | daily work: Debug, static, unit and functional tests |
| `ci` | Release, warnings as errors, as a workflow: `cmake --workflow --preset ci` |
| `ci-msvc` | the same with MSVC |
| `shared` | shared libraries: exports, functional tests |
| `shared-msvc` | the same as DLLs with MSVC |
| `multi` | Debug and Release in one tree |
| `tidy` | clang-tidy on every file, all backends of Linux, demo and benchmarks (CMake ≥ 3.30); in a pull request only on the files the change can affect ([QA-4](https://dirkjink.github.io/cmake-canonical/spec/quality/#qa-4)) |
| `asan` | AddressSanitizer + UndefinedBehaviorSanitizer |
| `tsan` | ThreadSanitizer (in CI on `main` and weekly) |
| `skia`, `skia-msvc` | all backends, SDL3, AccessKit and the demo, warnings as errors |
| `docs` | coverage with all backends, test evidence and API reference for the docs site |
| `fuzz`, `fuzz-skia` | libFuzzer targets (Clang), `fuzz-skia` for the targets that draw with Skia |
| `bench` | benchmarks of the CPU path, and the gallery for the docs site's screenshots |

```sh
export VCPKG_ROOT=~/vcpkg
cmake --workflow --preset ci
cmake --preset tidy && cmake --build --preset tidy
# only what the branch changes, as in a pull request:
python3 .github/scripts/tidy-changed.py --build-dir build/tidy --base origin/main --head HEAD
```

Versions of CMake, compilers and tools: [Tools](TOOLSET.md).

## Adding code

- **A source or a header:** add it to `libngui/CMakeLists.txt`, or to the part that builds its library: `libngui/cmake/libngui-sdl3.cmake` or `libngui/cmake/libngui-optional-libraries.cmake` (Skia, Blend2D, text, SVG); no `file(GLOB)`. An internal header goes to the `private/` of the area that uses it, `libngui/libngui/private/` if several areas do. A new public class or function gets the export macro of its library; only the presets `shared` and `shared-msvc` reveal a missing one.
- **A unit test:** put `<Name>.test.cpp` next to the code and add it with `libngui_add_unit_test()` in `libngui/cmake/libngui-unit-tests.cmake`.
- **A fuzz target:** put `<Name>.fuzz.cpp` next to the code, with `LIBNGUI_FUZZ_TARGET(Name)` from `libngui/fuzz/fuzz_target.hpp`, and create a corpus in `libngui/fuzz/corpus/libngui.<path>.<Name>.fuzz/`. The targets are found by file name; there is no list.
- **A functional test:** put it as `<Name>Test.cpp` into the matching group under `libngui/tests/`. In the groups `api`, `gfx`, `layout`, `look`, `platform`, `test` and `text`, `libngui/tests/CMakeLists.txt` collects the files itself; in the others the file is added there.
- **A module:** a subdirectory of `libngui/libngui/` with the namespace `ngui::<module>`; the sources are still listed in `libngui/CMakeLists.txt`.
- **A library with its own dependency:** a feature in `vcpkg.json`, an option `LIBNGUI_WITH_*` and a call of `libngui_add_library()` with `EXPORT_HEADER` in `libngui/cmake/libngui-optional-libraries.cmake`; the core stays free of third-party dependencies (ADR-094).
- **A package:** follow the checklist at the end of the [CMake structure guide](https://github.com/dirkjink/cmake-canonical/blob/main/docs/cmake-project-structure-p1204r0-guide.md#checklist-for-a-new-package).
