# ADR-144: The template's layout check

**Status:** Accepted  
**Date:** 2026-12-19  
**Deciders:** Maintainer  
**Related:** ADR-097 (the required check "Build" and the build settings), ADR-098 (reproducible builds), ADR-121
(release programs are stripped), ADR-134 (what NewGUI takes over from the template)

## Context

The template checks its layout rules with `.github/scripts/check-layout.cmake`. NewGUI did not run it. A trial run
on 2026-12-18 found 10 findings in NewGUI, apart from those that ADR-143 (CODE-38) and the move of the demo's
translations (PR #453, LAY-3) settled:

- **LAY-6, `..` paths:** the four programs and `libngui/tests` included `../libngui/cmake/NguiCompilerOptions.cmake`.
  That also broke LAY-5: a package uses no CMake code of another package. `libngui/tests` and the platform macro
  check reached `libngui/data/` and libngui's headers through `..`, and the demo reached Haiku's icons in
  `libngui/data/icons/haiku/svg` the same way.
- **LAY-6, `CMAKE_SOURCE_DIR` and `CMAKE_BINARY_DIR`:** libngui asked whether it was the top project with
  `CMAKE_SOURCE_DIR`, and the snapshot reports, libngui's prefix map for the build directory and the hidden-SDL test
  used `CMAKE_BINARY_DIR`.

## Decision

**NewGUI runs the template's layout check, and the programs and tests reach nothing outside their package.**

- **The check:** `check-layout.cmake` and `layout.cmake` are the template's. Only the copyright line, a note on
  their origin and, in the checker, the link to the rules differ. The job "Layout" runs the check for every change
  and is part of the required check "Build".
- **The checker's own tests** (`check-layout-fixtures.cmake` and the trees in `.github/layout-fixtures/`) stay in the
  template since 2026-12-30, as the template decided: the checker changes only there. Until then NewGUI ran a copy
  of them. Who changes the checker changes it in the template.
- **Compiler settings from the presets:** the programs and libngui's tests no longer call `ngui_configure_target()`.
  - **C++23** comes with `ngui::ngui`, which requires it `PUBLIC`.
  - **The presets** set `CMAKE_CXX_EXTENSIONS` off. `ci-msvc`, `shared-msvc` and `skia-msvc` add
    `/utf-8 /Zc:__cplusplus /permissive-`. `ci` sets the source map `-ffile-prefix-map=${sourceDir}/=`.
  - **libngui** keeps `ngui_configure_target()` for its own targets. Its prefix maps must also hold when an
    application adds it with `add_subdirectory()` and its own flags (`CONVENTION.md`, section N5.2).
- **Stripping (ADR-121):** each program adds its own link options under `$<CONFIG:Release>`. The presets cannot do
  this: `ci` runs on Linux and on macOS, whose linkers take different options, and a preset's
  `CMAKE_EXE_LINKER_FLAGS_RELEASE` would strip the tests as well.
- **Data from outside a package:**
  - **The demo's icons:** `NGUI_DEMO_ICON_DIR` has no default any more. The presets that build the demo (`skia`,
    `skia-msvc`, `tidy`) set it to `${sourceDir}/libngui/data/icons/haiku/svg`. The job that builds the demo against
    an installation passes it with `-D` (since 2026-12-19 the installed icons, the component `libngui_icons`).
    Without it, the demo is not given Haiku's icons, and its pages show only
    the icons NewGUI builds in.
  - **libngui's tests:** in-tree they take libngui's data and headers from `libngui_SOURCE_DIR`. Built on their own
    against an installation, they need `-DLIBNGUI_DATA_DIR=<libngui>/data`.
- **The build tree's root:** two uses mean the root of the build tree itself, which only `CMAKE_BINARY_DIR` names.
  Each is marked `# LAY-6: build tree root`, which LAY-6 allows since cmake-canonical#67.
  - **libngui's prefix map for the compilation directory:** Ninja compiles at the root, and GCC has no
    `-fdebug-compilation-dir`.
  - **The hidden-SDL test:** it runs `cmake --build` on the tree.

  `CMAKE_CACHEFILE_DIR` is no alternative. It is empty at the first configuration, and the map
  `-ffile-prefix-map==build` it gave matched every path (tested).
- **Smaller fixes:**
  - **Top project:** before `project()`, libngui tells that it is the top project by `PROJECT_NAME` being undefined.
  - **Snapshot reports:** they go to `LIBNGUI_SNAPSHOT_REPORT_DIR`. The presets set it to
    `build/<preset>/snapshot-report`, where the CI jobs collect them, as before.
- **The job "Reproducible"** compares the libraries as before, built beside the sources and without the preset's
  map. It then builds the tools with the preset `ci` below each copy and compares them too: their prefix map now
  comes from the preset.

## Consequences

**Positive:**

- The layout rules hold by a check, not by review, and NewGUI's copy can be compared with the template's.
- A package can be built from its own directory with nothing but its CMake files, its presets' settings and the
  installation it finds.

**Negative:**

- **Without the presets**, a program gets no prefix map, no MSVC options and C++ extensions on. Its own stripping
  still applies. The jobs that build programs against an installation configure without presets; they build on
  Linux, where neither is needed to compile.
- **Two variables to pass** when building on one's own: `NGUI_DEMO_ICON_DIR` for the demo and `LIBNGUI_DATA_DIR`
  for libngui's tests.
- **The job "Reproducible" builds the tools a second time**, with the preset, below each copy.

**Neutral:**

- The bytes of the tools change: libngui's headers now map to `libngui/libngui/…` instead of `libngui/…`. Each
  build is still reproducible.
