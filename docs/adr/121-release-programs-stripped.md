# ADR-121: Release programs are stripped

**Status:** Accepted  
**Date:** 2026-12-04  
**Deciders:** Maintainer  
**Related:** ADR-097 (the build settings every target gets), ADR-098 (reproducible builds, which compare libraries
with debug information), ADR-101 (the release artifacts: sources and SBOM, no binaries)

## Context

Nothing in NewGUI's build was stripped. NewGUI builds static libraries and a few programs: the tools `ngui-hey` and
`ngui-replay`, the demo `ngui-demo` and the benchmarks `ngui_bench`. The build types serve different
purposes:

- **Release:** presets `release` and `bench`.
- **RelWithDebInfo:** presets `ci`, `skia` and `fuzz`, for CI, sanitizers and stack traces.
- **Debug:** presets `debug` and `docs`, also used for coverage.

The maintainer was offered four scopes:

1. NewGUI's programs only.
2. The programs plus an option for applications' own programs.
3. The libraries as well (`strip -g`).
4. SDL's local symbol names in the merged `ngui::sdl3` object (ADR-120).

There were three choices of build types: Release only, Release and RelWithDebInfo, or an opt-in option.

## Decision

**NewGUI's programs are stripped in Release builds; nothing else is.**

- `ngui_hey`, `ngui_replay`, `ngui_demo` and `ngui_bench` each add the link option under `$<CONFIG:Release>`
  themselves (until 2026-12-19 through `ngui_strip_in_release()` in `libngui/cmake/NguiCompilerOptions.cmake`,
  see History).
- **Per toolchain:**
  - GCC and Clang on ELF: `-s`, which removes the whole symbol table.
  - Apple's linker: `-S -x`, which removes debug information and local symbols. Apple's `-s` is obsolete. A
    `strip` run afterwards would invalidate the signature that the linker gives every arm64 program.
  - MSVC: nothing. CMake's Release links without `/DEBUG`, so there is no PDB, and an `.exe` has no symbol table of
    its own.
- **Not stripped:**
  - The libraries, so that an application can still debug into NewGUI.
  - RelWithDebInfo and Debug builds, for CI, sanitizers, coverage and debuggers.

## Consequences

**Positive:**

- Release programs are small and carry no symbol names (`ngui-hey` locally: 0.47 MB stripped, against 11 MB with
  debug information in RelWithDebInfo).
- CI, sanitizer and coverage builds are unchanged, as is the reproducibility job (RelWithDebInfo, libraries only).

**Negative:**

- A crash of a Release program shows no function names; profiling a Release `ngui_bench` with `perf` shows
  addresses only. Use RelWithDebInfo for both.
- On macOS, global symbols stay in the programs, because the linker can only drop local ones.

**Neutral:**

- Checked on Linux with GCC 13 (preset `release`). No CI job builds Release on macOS or Windows, so the Apple
  options (`-S -x`) are not exercised there yet.
- Applications that include NewGUI with `add_subdirectory()` are not affected; they decide about stripping their own
  programs. The release ships no binaries (ADR-101).
- Recorded in the PR that added `ngui_strip_in_release()` (2026-12-04).

## History

- 2026-12-04: added with `ngui_strip_in_release()` in `libngui/cmake/NguiCompilerOptions.cmake`.
- 2026-12-19 (ADR-144): the programs add the link options themselves; `ngui_strip_in_release()` is gone, because a
  package uses no CMake code of another package (LAY-5 of the template).
