# ADR-098: Reproducible builds

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-101 (the reproducible release archive), ADR-097 (the required check the job belongs to), ADR-099
(the SBOM, also deterministic)

## Context

Whoever builds NewGUI from its sources should get bit for bit what the project gets; only then can anyone check
that a published file really comes from the published source (feature overview 23). Compilers embed absolute paths
(in `__FILE__` and in debug information) and, through `__DATE__`/`__TIME__`, the build time. Generated sources
(embedded fonts and icons) can carry paths or timestamps too. A check that builds only one way can miss a case:
the first version of the check built `Release` with the build directory below the sources, and so could not see
34 absolute paths that an application using NewGUI through `add_subdirectory()` found in its objects (PR #248).
The sources record no alternatives to the approach.

## Decision

**Same commit and same compiler give byte-identical artifacts, independent of location, also with debug
information and with the build directory outside the sources** (`CONVENTIONS.md` 8.2). The required check proves
it.

- **No paths** (`libngui/cmake/NguiCompilerOptions.cmake`, GCC and Clang):

  ```cmake
  "-ffile-prefix-map=${PROJECT_SOURCE_DIR}/="
  "-ffile-prefix-map=${CMAKE_BINARY_DIR}=build"
  "-ffile-prefix-map=${VCPKG_INSTALLED_DIR}=vcpkg_installed"   # when set
  ```

  The build directory is recorded as the compilation directory and through the generated sources; vcpkg's headers
  appear in the debug information.
- **No time:** `-Wdate-time` makes `__DATE__` and `__TIME__` a warning, and with warnings as errors a build failure.
- **Generated sources** (`libngui/cmake/NguiEmbedFile.cmake`) contain only the file name, no path and no timestamp.
- **Job `reproducible`** (GCC 13 and Clang 19, part of the required check "Build"): extracts `git archive HEAD` to
  two different paths, configures `RelWithDebInfo` with the build directory beside the sources, builds without
  tests and compares the SHA-256 of `libngui.a`, `libngui_text.a` (embedded fonts) and `libngui_svg.a`. "A build
  that embeds its path or time fails here."
- Coverage builds (`NGUI_COVERAGE`) leave the prefix map out: they never ship, and gcovr could not find the sources
  otherwise.

## Consequences

**Positive:**

- Every pull request is checked for reproducibility; a new path or timestamp leak fails the required check.
- Applications that add NewGUI with `add_subdirectory()` can verify their own builds (the CapitalBe case of
  PR #248: `libngui.a` had 325 paths of the tree with debug information before the fix, none after).

**Negative:**

- The check covers only GCC and Clang on Linux; MSVC gets no prefix map and its artifacts are not compared.
- The check compares the static libraries without Skia, SDL3 and Blend2D.

**Neutral:**

- Reproducibility of the published artifact, the source archive, is checked in the release workflow (ADR-101).
- Recorded in PR #2, PR #6, PR #38, PR #248, `CONVENTIONS.md` 8.2, the comments in
  `libngui/cmake/NguiCompilerOptions.cmake` and on the job `reproducible` in `.github/workflows/build.yml`, and
  `SECURITY.md`.

## History

- PR #2 (2026-11-22) mapped the source directory; PR #6 (the same day) added `-Wdate-time` and the job, then with
  GCC 13 and Clang 18, building `Release` below the sources. PR #38 (2026-11-23) added `libngui_text.a` to the
  comparison.
- PR #248 (2026-12-01) added the maps for the build and vcpkg directories and switched the job to
  `RelWithDebInfo` with the build directory beside the sources.
- 2026-12-19 (ADR-144): the tools take their prefix map from the preset `ci`, no longer from
  `ngui_configure_target()`; the job compares them in a second build with that preset.

## Addendum: the tools in the same build (2026-12-24)

The job built the workspace a second time at both places to compare `ngui-hey` and `ngui-replay`, because the first
build leaves the presets' source map out on purpose. Now the first build gives these two packages a source map of
their own (`CMAKE_PROJECT_<name>_INCLUDE`), and the second one is gone. What is compared is the same.
