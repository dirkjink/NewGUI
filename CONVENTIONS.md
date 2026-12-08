# Conventions for NewGUI

| | |
|---|---|
| **Status** | Draft 0.1 |
| **Date** | 2026-11-22 |
| **Reference** | [`canvas-core-profile-specification.md`](docs/canvas-core-profile-specification.md), principles K1, K4 and K5 |

The keywords **MUST**, **MUST NOT**, **SHOULD** and **MAY** are to be read as described in RFC 2119.

---

## 1. Basics

| Topic | Decision |
|---|---|
| Programming language | **C++23**, without modules |
| Compilers | GCC 13 or newer, Clang 19 or newer, MSVC 2022 (17.x), on macOS Xcode's Clang (16 or newer; libc++ has no `std::atomic<std::shared_ptr>` and, before LLVM 20, no `std::from_chars` for floating-point numbers). Clang 17 and 18 are ruled out because with the GNU standard library they get no `std::expected` (they report `__cpp_concepts` as `201907L`, the library requires `202002L`). |
| License | **MIT** |
| Namespace | **`ngui`**, submodules as nested namespaces (`ngui::gfx`, `ngui::test` …). The programs of the workspace have a namespace of their own, the package name with `_app` (`ngui_hey_app`, `ngui_demo_app` …), never that of the library: otherwise a function with the same name in program and library would, in a shared library, displace the library's function (template cmake-canonical). `main()` only calls `<package>_app::Main()`. |
| Header guard | `#pragma once` |
| Language | US English for names, comments and all project documents (ADR-133). Haiku's own spelling of names is kept. |
| Warnings | The build is warning-free: `-Wall -Wextra -Wpedantic` (GCC/Clang) or `/W4` (MSVC). Warnings are fixed, not suppressed. An unavoidable workaround is commented and removed as soon as it is no longer needed. |

## 2. Two phases

| Phase | Period | Goal |
|---|---|---|
| **Port phase** | until the first public release | Transfer code from Haiku with as **few unnecessary changes** as possible. This keeps diffs against Haiku readable, and fixes from Haiku can be taken over. |
| **Target phase** | from the first public release on | final names and conventions (section 6) |

The switch-over (section 7) MUST be completed **before the first public release**. From version 1.0 on, Semantic Versioning applies (specification, principle K1); after that, every rename would break the API.

## 3. Rules for both phases (semantics and API shape)

These rules concern meaning and signatures. They cannot be changed mechanically later and therefore apply **from the start**, also to ported code:

1. **Geometry and color** come from `ngui::gfx`: `Point`, `Size`, `Rect` (half-open, specification 4.1), `Color`. Haiku's `BPoint`, `BSize`, `BRect` and `rgb_color` are **not** ported for the public API or for new code. Ported code is converted at the places concerned, and every calculation with inclusive bounds (`right - left + 1`, `right--` …) must be checked explicitly in the process.

   **Exception: the internal compatibility layer** (`libngui/libngui/compat/` with the headers in `libngui/libngui/private/compat/`, specification 17, K2 and K3). For the 1:1 ports of the ControlLooks it contains `BPoint`, `BSize` and `BRect` with Haiku's semantics (inclusive), `rgb_color` and Haiku's `B_` constants, all in the namespace `ngui::compat`. The `CompatView` converts only when drawing, with `FromBRect` and `PixelCenter` (17.1). This keeps the look code close to the original. These types never appear in public headers, and their headers are not installed.
2. **Error handling** with `std::expected<T, ngui::Error>` instead of `status_t`. No exceptions are thrown across the API boundary.
3. **Ownership** is explicit: `std::unique_ptr` for exclusive ownership, `std::shared_ptr` only for truly shared ownership (e.g. look objects, specification L4/L10). If a function transfers ownership, this is visible in the signature.
4. **Concurrency:** Across window boundaries, communication happens exclusively through messages. No access to views of other windows, no locking from outside.

   **Loopers belong to their thread** (G3, applies equally to `BWindow` and `BApplication`): `BLooper::Run(std::unique_ptr<BLooper>)` hands the looper over to its thread and returns a `BMessenger`. The thread destroys the looper when its loop ends. Other threads end it with `kQuitRequested` through the messenger; `Quit()`, `Lock()`, `AddHandler()` and `PostMessage()` belong to the looper's own thread or to the time before `Run()`. Haiku's `new BLooper`, `delete this` in `Quit()` and `LockLooper()` from other threads do not exist. When porting, this changes the places where loopers and windows are created and ended.

   **The application belongs to `main`** (G4): `MyApp app(signature, argc, argv); return app.Run();`. `Run()` blocks the main thread with the application's loop. There is no global pointer like Haiku's `be_app`; other threads reach the application through `AppMessenger()`, the counterpart of `be_app_messenger`.
5. **Enumerations** are `enum class` with values in UpperCamelCase. Bit sets are provided by a `Flags<E>` template (specification L5). Haiku's `B_` constants are mapped accordingly, e.g. `B_CONTROL_ON` → `BControlValue::On` in the port phase or `ngui::ControlValue::On` in the target phase.
6. **Types in signatures** come from the standard library: `std::string`/`std::string_view` instead of `BString`, `std::vector`/`std::span` instead of `BList`/`BObjectList`, `std::function` for callbacks.
7. **Dropped completely:** archiving (`Archive`, `Instantiate`, constructors from archive messages), replicants, `_Reserved*` slots, `Perform()` hooks and other means of binary compatibility with BeOS.
8. **K5: Same name only with the same meaning.** A Haiku name may only be used for a class, function or constant whose behavior matches the Haiku original. If the semantics change, the element gets a new name (see the table in 4.2).

## 4. Port phase

### 4.1 Principle K4

In the port phase the **Haiku coding guidelines** (<https://www.haiku-os.org/development/coding-guidelines/>) apply in full, with the deviations from sections 3 and 4.3. All code lives in the namespace `ngui`. As in Haiku, code inside namespaces is not indented:

```cpp
namespace ngui {


BButton::BButton(const char* name, const char* label, BMessage* message)
	:
	BControl(name, label, message, B_WILL_DRAW | B_NAVIGABLE),
	fDrawAsDefault(false)
{
}


} // namespace ngui
```

### 4.2 Names in the port phase

| Element | Convention |
|---|---|
| Ported classes with the same meaning | Haiku name with `B` prefix, in the namespace `ngui` (`ngui::BWindow`, `ngui::BView`, `ngui::BButton`, `ngui::BLooper`, `ngui::BMessage` …) |
| New classes without a Haiku model or with a changed meaning | **without** `B` prefix, already in the port phase (`ngui::gfx::Canvas`, `ngui::gfx::Rect`, `ngui::ControlLook`, `ngui::DrawContext`) |
| Member variables, static variables, global variables, constants | prefixes `f`, `s`, `g`, `k` |
| private methods | `_PrivateMethod()` |
| output parameters | prefix `_` (`_width`, `_height`) |
| local variables, parameters | lowerCamelCase, names written out in full |

**No platform macro names** (ADR-129): A name in a public header is not a macro of `<windows.h>` (without `WIN32_LEAN_AND_MEAN` and `NOMINMAX`) or of Xlib, such as `None`, `Bool`, `Success`, `CursorShape`, `CreateWindow`. `std::min`, `std::max` and `max()` members are put in parentheses there: `(std::max)(a, b)`. Exempt are Haiku's methods `SendMessage`, `PostMessage`, `DispatchMessage` and `DrawText`; the API reference describes how to deal with them on Windows (page “NewGUI and the platform's headers”). The target `ngui_platform_macro_check` (`libngui/tests/platform_macros/`) compiles every public header after these headers.

Examples of **new names because of a changed meaning** (rule K5):

| Haiku | NewGUI | Reason |
|---|---|---|
| `BRect` | `ngui::gfx::Rect` | half-open instead of inclusive |
| `BPoint`, `BSize`, `rgb_color` | `ngui::gfx::Point`, `Size`, `Color` | one uniform set of geometry and color types (section 3, rule 1) |
| `BControlLook` | `ngui::ControlLook` | different interface (`DrawContext`, canvas), specification 18.3 |
| `status_t` | `std::expected<T, ngui::Error>` | different error model |
| anonymous `B_` constants | `enum class` with `B` prefix in the type name, e.g. `BControlValue` | type-safe (section 3, rule 5) |

### 4.3 Deviations from the Haiku guidelines

| Haiku guideline | Port phase | Reason |
|---|---|---|
| `#ifndef CLASS_H` … `#endif` | `#pragma once` | project decision |
| prefer `BString`, `BObjectList`, `status_t`, `AutoLock` | standard library, `std::expected`, `std::scoped_lock` | section 3 |
| prefer C headers (`string.h`) | in ported files as in the original, in new files C++ headers (`<cstring>`) | small diffs or target convention |
| `NULL` instead of `0` | in ported files `NULL` as in the original, in new files `nullptr` | small diffs or target convention |
| `int32`, `uint32` … from `SupportDefs.h` | as aliases in `libngui/SupportDefs.hpp` (`using int32 = std::int32_t;` …) for ported code, in new files `<cstdint>` types | small diffs or target convention |
| header with “Haiku, Inc.” | header according to 4.4 | own project |

**Rule of thumb:** In ported files, as in Haiku, “consistent with the surrounding code” applies. New files already follow the target conventions in the points from section 4.3. This means less work later during the switch-over.

### 4.4 File headers

**New file:**

```cpp
/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
```

**File ported from Haiku.** The Haiku notice and the list of authors MUST be kept. Provenance and the starting commit are stated:

```cpp
/*
 * Copyright 2001-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/Button.cpp (commit b1d497bb69)
 *
 * Authors (Haiku):
 *		Marc Flerackers (mflerackers@androme.be)
 *		...
 */
```

**Code that Haiku itself took over** (so far only `RegionSupport` from X11, `libngui/libngui/gfx/RegionSupport.cpp` and `libngui/libngui/private/gfx/RegionSupport.hpp`): The original notices are kept verbatim. They are preceded by a short NewGUI header with the provenance and the SPDX line for these notices, not `MIT`:

```cpp
/*
 * Copyright 2026, The NewGUI Authors.
 * SPDX-License-Identifier: MIT-open-group AND HPND
 *
 * Ported from Haiku: src/kits/interface/RegionSupport.cpp (commit b1d497bb69),
 * which takes it from X11. The original notices follow and also cover
 * NewGUI's changes: ...
 */
```

As in Haiku, two blank lines follow before the first `#include`.

### 4.5 Formatting (summary of the Haiku guidelines)

- Indentation with tabs, tab width 4, at most 100 columns
- Continuation lines: at least one additional tab, one more per parenthesis level. `&&` and `||` go at the start of the continuation line.
- The return type goes on a line of its own, below it `Class::Method(...)`, then `{` on a line of its own.
- Initializer list: a line with only `:`, then one initialization per line, each indented by one tab
- With `if`, `for`, `while` and `switch`, `{` goes on the same line, as does `} else {`. Single-line bodies go without braces on the next line.
- `case` is indented by one tab. If a `case` declares variables, it gets braces of its own.
- Exactly two blank lines between functions and between the blocks of includes, definitions and functions
- `*` and `&` go with the type: `BView* view`
- Class declarations aligned like a table, `public:`/`private:` in column 0, a separate `private:` before the fields
- Include order: own header, then system headers, standard library, dependencies (Skia, SDL3 …), headers from `ngui`, local headers. Each group has a comment line and is sorted alphabetically.
- Comments with `//`, API documentation as Doxygen `/*! */`. No commented-out code, no `#if 0`, no names or value judgments in comments.
- C++-style casts, no assignment in conditions, no `else` after `return`, no parentheses around return values, explicit comparisons (`pointer != NULL` or `!= nullptr`)

## 5. Tools

| Tool | Purpose | Status |
|---|---|---|
| `.editorconfig` | tabs, tab width, line endings, trailing whitespace | in place |
| **haiku-format** (<https://github.com/owenca/haiku-format>, a variant of clang-format) | formatting in Haiku style, including tabular class declarations | **to be set up**; check first whether it copes with C++23 code |
| `checkstyle.py` from Haiku (`src/tools/checkstyle/`) | checking the Haiku rules in the port phase | optional |
| clang-tidy (`.clang-tidy`, preset `tidy`) | in the port phase, checks without style rules (`bugprone-*`, `performance-*`); for the switch-over in section 7, the `modernize-*` checks and the naming rules that `.clang-tidy` already describes in Haiku style. Excluded are checks that contradict the port phase (the reasons are in `.clang-tidy`). A discarded `std::expected` is allowed, as a discarded `status_t` is in Haiku. An exception in the code is written as `NOLINT(<check>)` with a reason | set up for the port phase |

## 6. Target conventions (from release on)

- Formatting, the prefixes `f`/`s`/`g`/`k`, `_PrivateMethod` and the rules from 4.5 **stay**.
- Classes in the namespace `ngui` **without** `B` prefix: `ngui::Window`, `ngui::View`, `ngui::Button`, `ngui::Looper`, `ngui::Message`.
- `enum class` types without `B` prefix: `ngui::ControlValue`.
- `nullptr`, `<cstdint>` types and C++ headers everywhere. The aliases from `libngui/SupportDefs.hpp` are dropped.
- Any `B_` prefix still left on constants is dropped.

## 7. Switch-over before release

| Step | Tool |
|---|---|
| 1. Rename classes without `B` prefix, following a maintained mapping table | clang-rename or clang-tidy based on the syntax tree, **not** `sed` |
| 2. `NULL` → `nullptr` | `clang-tidy modernize-use-nullptr` |
| 3. `int32` … → `std::int32_t` …, then remove the aliases | clang-tidy or script-driven, followed by compiling |
| 4. C headers → C++ headers | `clang-tidy modernize-deprecated-headers` |
| 5. Adapt header comments and documentation to the new names | script and review |
| 6. Evidence | full test run with all kinds of snapshots (specification 20.5). Layout, DisplayList and SVG snapshots MUST stay unchanged, apart from names in the layout snapshot. |

Rough order of magnitude: days to two weeks, as long as the rules from section 3 have been followed from the start.

## 8. Directory structure and build

### 8.1 Directories

The repository is a workspace of packages following the canonical project layout [P1204R0](https://wg21.link/P1204R0). The root directory (`CMakeLists.txt`) only puts them together; each package also builds on its own. A summary of the layout and the rules is in [`docs/project-structure.md`](docs/project-structure.md).

| Directory | Contents |
|---|---|
| `libngui/` | the library package with all libraries (core, `text`, `svg`, `skia`, `blend2d`, `sdl3`, `testkit`) |
| `libngui/libngui/` | headers and implementation side by side, one subdirectory per module (`libngui/libngui/gfx/` …). Always included as `<libngui/…>`. |
| `libngui/libngui/private/` | internal headers with the same substructure; they are not installed, and no public header includes them |
| `libngui/libngui/details/` | public headers that only the tools of the workspace need (`details/Hey.hpp`) |
| `libngui/libngui/**/<Name>.test.cpp` | unit tests next to the code, one test program per file (`libngui.<path>.<Name>.test`); they may include internal headers |
| `libngui/libngui/**/<Name>.fuzz.cpp` | fuzz targets next to the code (section 8.3) |
| `libngui/tests/<group>/` | functional tests through the public API, one test program per group (`libngui-tests.<group>`), plus `snapshots/`, `data/` and shared helpers; they also build against an installation |
| `libngui/fuzz/` | the scaffolding of the fuzz targets and their corpora (`fuzz/corpus/<target>/`) |
| `libngui/cmake/` | CMake modules (`Ngui*.cmake`), the package configuration (`libngui-config.cmake.in`) and the API reference (`libngui-api-docs.cmake`) |
| `libngui/data/`, `libngui/docs/` | fonts and icons, Doxygen pages |
| `ngui_hey/`, `ngui_replay/`, `ngui_demo/`, `ngui_bench/` | the program packages `ngui-hey`, `ngui-replay`, the demo `ngui-demo` and the benchmarks `ngui-bench`, sources in `<package>/<package>/`; the demo brings its translations along in `po/` and `locale/` |
| `vcpkg-ports/` | vcpkg overlay ports (`vcpkg-ports/README.md`) |
| `docs/` | project documents (specification, feature overview, tools, vcpkg, releases) and the sources of the docs site. Only `README.md`, `LICENSE`, `CONVENTIONS.md` and `SECURITY.md` stay in the root directory. |

**File names** follow, as in Haiku, the most important class of the file, in UpperCamelCase and without `B` prefix: `Rect.hpp`/`Rect.cpp`, `Button.hpp`/`Button.cpp` for `BButton`. This way the file names stay unchanged during the switch-over in section 7. Generated headers (`libngui/Version.hpp` from `libngui/libngui/Version.hpp.in`) are created in the build directory and are not checked in.

### 8.2 Build

- **CMake** 3.28 or newer with **presets** (`CMakePresets.json`), generator **Ninja**; the preset `tidy` needs 3.30 (`docs/TOOLSET.md`). Local deviations belong in `CMakeUserPresets.json`, which is not checked in.
- **Dependencies** exclusively through the **vcpkg manifest** (`vcpkg.json`) with a pinned registry baseline in `vcpkg-configuration.json` (`docs/VCPKG.md`). An update of the baseline is a separate, traceable change. Dependencies that are needed only for tests are in the feature `tests`.
- **Every target** gets its settings through `ngui_configure_target()` (`libngui/cmake/NguiCompilerOptions.cmake`): C++23 without compiler extensions, with MSVC `/utf-8 /Zc:__cplusplus /permissive-`, with GCC and Clang `-ffile-prefix-map` (see *Reproducible builds*). **Warnings, sanitizers and coverage are set by the presets** (`CMAKE_CXX_FLAGS`), not by the CMake files: `-Wall -Wextra -Wpedantic -Wdate-time` or `/W4`, warnings as errors (`CMAKE_COMPILE_WARNING_AS_ERROR`) in `ci`, `ci-msvc`, `shared-msvc`, `skia`, `docs` and `fuzz`. The options of the packages are called `LIBNGUI_*` (`LIBNGUI_WITH_SKIA`, `LIBNGUI_BUILD_TESTS` …); macros in the code are still called `NGUI_*`.
- **Programs** (tools, examples, benchmarks) also call `ngui_strip_in_release()`: in the Release build type they link without a symbol table and debug information (ADR-121). Libraries as well as RelWithDebInfo and Debug builds stay unchanged.
- **SDL only in the platform layer** (ADR-072): SDL headers are included only by `libngui/libngui/platform/sdl3/`, the internal headers in `libngui/libngui/private/platform/sdl3/` and `libngui/tests/sdl3/`, never by a public header. Only `libngui_sdl3_exposed` links SDL, and it does so `PRIVATE`, so that nobody inherits SDL's include paths. On Linux `ngui::sdl3` also makes SDL's symbols local (`libngui/cmake/NguiHideSdl.cmake`, ADR-120); NewGUI's own platform tests use `libngui_sdl3_exposed`. The job `sdl-boundary` checks both (`.github/scripts/check-sdl-boundary.py`, part of the required check).
- **Export macros** (ADR-131): Every library is compiled with hidden visibility (`CXX_VISIBILITY_PRESET hidden`); a shared library exports only what is marked, on Linux and macOS as on Windows. A class in a public header that has members in a source file or virtual functions carries the macro of its library (`class NGUI_EXPORT BButton`; `NGUI_SKIA_EXPORT`, `NGUI_TEXT_EXPORT` … from `<libngui/Export*.hpp>`, generated by CMake), and so does a free function defined in a source file, there with the macro on a line of its own above the declaration (section 4.5). Templates, inline functions and classes that are entirely in the header stay without a macro. Internal functions that another library of the package needs carry the macro in their private header, with a comment saying who needs them. Only the shared builds show a missing macro: `shared` and, on Windows, `shared-msvc`.
- **Tests** with GoogleTest. They are registered with CTest through `gtest_discover_tests`. The preset `ci` fails if no tests are found. Unit tests exist only with the static library (they see internal symbols); the functional tests also run against the shared library (preset `shared`) and against an installation (job `standalone`).
- **Check before every commit:** `cmake --workflow --preset ci` (configure, build, test with warnings as errors); on Windows `ci-msvc`.
- **Reproducible builds:** The same commit and the same compiler produce byte-identical artifacts, independent of the location, also with debug information. This also holds when an application includes NewGUI through `add_subdirectory()` and the build directory therefore lies outside the sources (ADR-098). For this, `ngui_configure_target()` sets `-ffile-prefix-map` for the source, build and vcpkg directories, except in the coverage build; this differs from the template cmake-canonical, which sets such flags only in presets, because presets do not reach an including application. In addition there is `-Wdate-time` (no `__DATE__`/`__TIME__`) in the presets. The build workflow builds the workspace in two locations with debug information and compares the checksums of the libraries and programs (job `reproducible`, part of the required check).
- **SBOM and vulnerability scan:** The SBOM (SPDX 2.3) merges the SPDX documents that vcpkg generates per port, without the feature `tests` and without vcpkg's helper ports (`.github/scripts/vcpkg-sbom.py`). `.github/scripts/osv-scan.py` checks the upstream sources against OSV, on every PR, on `main` and weekly. An exception is added only with a reason and an expiry date in `osv-scanner.toml`; the gate is not removed.
- **Preset `docs`** (`cmake --workflow --preset docs`, GCC or Clang): instrumented build (`--coverage`) with all backends, SDL3 and AccessKit, so that the Skia backend, the SDL3 platform, the icon renderer and the reference image tests count too, a test run with JUnit output (`build/docs/test-results.xml`) and the API reference with Doxygen (`LIBNGUI_BUILD_API_DOCS`, target `libngui_api_docs`). The docs workflow generates the docs site from these (section 8.3).

### 8.3 Tests, evidence and API documentation

- **Rationale block:** A test begins with three comments in exactly this order: `What is tested:`, `Success criteria:`, `Why it matters:`. A label may span several lines; there is no fourth label. If Given/When/Then comments follow, they are preceded by a line that contains only `//`. For a test without separate phases, `// Given / When / Then` or `// When / Then` is enough; the phase comments are optional.

  ```cpp
  TEST(RectTest, IntersectionIsHalfOpen)
  {
  	// What is tested: ...
  	// Success criteria: ...
  	// Why it matters: ...
  	//
  	// Given
  	...
  }
  ```

- **Snapshots** (specification 20.5) with the library `ngui::testkit` and the macros from `<libngui/test/GTest.hpp>`: `EXPECT_LIST_SNAPSHOT` compares the dump of a DisplayList, `EXPECT_IMAGE_SNAPSHOT` a rendered image with the tolerances from 21.2 (`Tolerance::Exact()` for axis-aligned primitives, `AntiAliased()`, `Gradient()`, `Text()`). The references are in `libngui/tests/snapshots/` as `<TestSuite>_<Name>.<Look>.<Backend>.<scale>x.<extension>`. If a comparison fails, the HTML report with reference, result and difference image or line diff is in `build/<Preset>/snapshot-report/`, in CI as the artifact `snapshot-report-<Job>`.
  - **New or changed references** are created with `NGUI_UPDATE_SNAPSHOTS=1 ctest --preset <Preset>` (or `--update-snapshots` when running the test program). A reference within the tolerance is not rewritten in the process. Every changed reference is reviewed in the PR like code: the report or the diff shows what changes.
  - NewGUI generates the references itself for the 1:1 ports too; screenshots from Haiku do not serve as references (specification 21.3, decided in 24.11).
- From the blocks and the test run, `.github/scripts/generate-test-catalog.py` generates the page **Test evidence** of the docs site. The build workflow checks the form of the blocks on every PR (`--check`). The generated pages (`docs/tests/`, `docs/project/`) are **not** checked in and not edited by hand.
- **Fuzzing:** Code that processes data from outside or computes bounds (region, images, fonts, serialized DisplayLists …) gets a fuzz target `<Name>.fuzz.cpp` next to the code, e.g. `libngui/libngui/gfx/Region.fuzz.cpp`, with `NGUI_FUZZ_TARGET(Name) { … }` from `libngui/fuzz/FuzzTarget.hpp`. The body checks the invariants with `NGUI_FUZZ_CHECK` and carries the same rationale block as a test. The target is named like the file with its path, `libngui.gfx.Region.fuzz`. It runs in two ways:
  - **Regression, in every test run** and with every compiler as the test `libngui.<path>.<Name>.fuzz`: linked with `libngui/fuzz/regression_main.cpp`, it replays the empty input and all files in `libngui/fuzz/corpus/<target>/`.
  - **Fuzzing, nightly** in the workflow `fuzz.yml`: libFuzzer with AddressSanitizer and UndefinedBehaviorSanitizer (preset `fuzz`, Clang only, `CC=clang CXX=clang++`), one job per target. Locally: `cmake --preset fuzz && cmake --build --preset fuzz`, then `build/fuzz/libngui/<target> <work-directory> libngui/fuzz/corpus/<target>`. Targets that draw with Skia (they include `libngui/gfx/PdfDocument.hpp` or `SkiaBackend.hpp`, e.g. `libngui.gfx.skia.PdfExport.fuzz`) are built by the workflow with the preset `fuzz-skia`.

  A finding (artifact `fuzz-finding-<target>`) goes into `libngui/fuzz/corpus/<target>/` and thereby becomes a permanent regression input. Then the code is fixed. The targets are found by their file names; there is no list of targets.
- **API documentation:** Every element of the public headers gets a Doxygen comment `/*! */`. For fields, enumerators and methods with a short description it is a trailing `/*!< */`: for fields on the same line, for methods on the line below, indented to the name column plus one tab. This keeps the tabular class declaration (section 4.5) readable. Doxygen fails on an undocumented element. Namespaces and the main page of the reference are documented in `libngui/docs/*.dox`.

### 8.4 Release

1. **Version commit** (through a PR): set the version in `CMakeLists.txt` (`project(... VERSION x.y.z)`) and in `vcpkg.json` (`version-semver`). The release workflow fails if either does not match the version of the tag. A pre-release tag `vX.Y.Z-rc.N` accepts the version `X.Y.Z`.
2. **Publish the release** on GitHub with the tag `vX.Y.Z` on the merged commit in `main`. From the tag, the workflow `release.yml` builds the source archive `newgui-X.Y.Z.tar.gz` and the SBOM `newgui-X.Y.Z.spdx.json`, attaches both to the release and adds a signed SLSA provenance (`newgui-X.Y.Z.intoto.jsonl`). The names carry the full version of the tag without `v`, so for a pre-release e.g. `newgui-0.1.0-rc.1.tar.gz`; this also applies to the prefix inside the archive (step 3).
3. **Reproducibility:** All timestamps come from the tagged commit (`SOURCE_DATE_EPOCH`); a manually maintained timestamp is not needed. Every copy of the source archive can be rebuilt and checked against the release asset:

   ```sh
   git archive --format=tar --prefix=newgui-X.Y.Z/ vX.Y.Z | gzip -9n | sha256sum
   gh release download vX.Y.Z --pattern '*.tar.gz' --output - | sha256sum
   ```

4. **Verify the provenance** with [slsa-verifier](https://github.com/slsa-framework/slsa-verifier):

   ```sh
   slsa-verifier verify-artifact newgui-X.Y.Z.tar.gz \
   	--provenance-path newgui-X.Y.Z.intoto.jsonl \
   	--source-uri github.com/dirkjink/NewGUI --source-tag vX.Y.Z
   ```
