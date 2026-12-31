# Toolset

Supported versions of the toolchain. *Supported* means: the workspace configures, builds, tests and passes every check with that version. The *Tested* column names the versions this workspace was run with on 2026-12-08: in CI (`.github/workflows/build.yml`, runner images below) and locally on Ubuntu 24.04.5 LTS. A lower bound is given with the reason a test or the code showed for it. The decisions on language and compilers are in `CONVENTION.md`, section N1, and the template's rules [CODE-1](https://dirkjink.github.io/cmake-canonical/spec/code/#code-1) and [TOOL-5](https://dirkjink.github.io/cmake-canonical/spec/toolset/#tool-5).

## Build tools

| Tool | Supported | Tested | Lower bound because |
| --- | --- | --- | --- |
| CMake | 3.28 or newer (policies up to 4.4) | 3.31.6 (CI: Ubuntu, Windows), 4.5.1 (CI: macOS; locally) | `cmake_minimum_required(VERSION 3.28...4.4)`, file sets (`FILE_SET`) and `COMPILE_ONLY` |
| CMake for the preset `tidy` | 3.30 or newer | 3.31.6 (CI), 4.5.1 (locally) | Before 3.30, `GenerateExportHeader` writes `#if 0` without `NOLINT`, which clang-tidy reports |
| CMake presets schema | 6 | 6 | Workflow presets (`cmake --workflow`) |
| Ninja | 1.11 or newer | 1.13.2 (CI), 1.11.1 (locally) | Generator of all presets; not determined below 1.11 |
| Git | not determined | 2.56.1 (CI), 2.43.0 (locally, Ubuntu package 1:2.43.0-1ubuntu7.5) | vcpkg fetches the registry and the ports' sources with it |
| vcpkg | the baseline's version | registry commit `277978a` (2026-11-23), tool 2026-10-29 (CI, from the baseline's `vcpkg-tool-metadata.txt`), 2026-11-30 (locally) | See [VCPKG.md](VCPKG.md) |
| Python | 3 (not determined further) | 3.12.3 (CI: Ubuntu; locally) | The scripts in `.github/scripts/` (SBOM, test evidence, benchmark page, doc pages, SDL boundary) |

The presets turn off CMake's scan for C++ modules (`CMAKE_CXX_SCAN_FOR_MODULES=OFF`): NewGUI uses no modules (`CONVENTION.md`, section N1), and Clang would otherwise need `clang-scan-deps` for it.

## Compilers

| Compiler | Supported | Tested | Notes |
| --- | --- | --- | --- |
| GCC | 13, 14 | 13.3.0 (CI: jobs `Linux (gcc-13)`, the presets `asan`, `tsan`, `multi`, `shared`, `tidy`, `docs`; locally), 14.2.0 (CI: `Linux (gcc-14)`) | |
| Clang | 19, 20 | 19.1.1 (CI: `Linux (clang-19)`, `Reproducible (clang-19)`), 20.1.2 (CI: `Linux (clang-20)`, fuzzing; locally) | 17 and 18 have no `std::expected` with the GNU standard library |
| MSVC | 2022 (17.14) | 19.44.35230 from Visual Studio 2022 17.14 (CI: `Windows (msvc-2022)`, `Windows (msvc-2022, DLLs)`, `Windows (skia, msvc-2022)`) | Own presets (`ci-msvc`, `shared-msvc`, `skia-msvc`) with `/W4` instead of the GCC/Clang flags; 19.37 (17.7) rejects a lambda with `mutable` but no parameter list (C++23), versions in between are not determined |
| Apple Clang | Xcode 16 or newer | AppleClang 17.0.0 from Xcode 16.4 (CI: `macOS (apple-clang)`, `macOS (skia, apple-clang)`) | Lower bound as set in `CONVENTION.md`, section N1 |

## Code quality tools

| Tool | Supported | Tested | Lower bound because |
| --- | --- | --- | --- |
| clang-tidy | 23 | 23.1.8 (pinned in `.github/tidy-requirements.txt`; CI: preset `tidy`; locally) | In 20, `misc-const-correctness` does not look at pointers and parameters; the version with which the workspace is free of findings |
| codespell | 2.3 or newer | 2.4.3 (pinned in `.github/requirements.txt`; CI and locally) | 2.2.6 does not know the comment `codespell:ignore` |
| reuse | 6.3 or newer | 6.3.0 (pinned in `.github/requirements.txt`; CI and locally) | The version the statements were checked with (REUSE specification 3.3, ADR-158) |
| libFuzzer (preset `fuzz`) | Clang 20 | 20.1.2 (Ubuntu: `libclang-rt-20-dev`) | The version of the fuzz workflow; GCC has no libFuzzer, its test runs replay the corpora instead |
| tokei | 14.0.0 | 14.0.0 (CI: job "File size", built with `cargo install --locked`; locally) | The version the counts of `.github/file-size-allowlist.txt` and [the table of the largest files](project-size.md) were taken with; another version may count some files differently (ADR-149) |
| clang-format | 19 or newer | 19.1.7, 20.1.2 (CI: job "Format and spelling"), 21.1.8, 22.1.0; identical output on all sources | 18 does not know `MainIncludeChar`, which finds a file's own header among the `<…>` includes (ADR-143), and stops on every file |

## Documentation tools

The docs site (preset `docs`, `.github/workflows/docs.yml`). The Python tools are pinned by hash in `.github/docs-requirements.txt` and `.github/mkdocs-requirements.txt`; CI uses exactly these versions.

| Tool | Supported | Tested | Lower bound because |
| --- | --- | --- | --- |
| Doxygen | 1.9.8 or newer | 1.9.8 (CI: Ubuntu package 1.9.8+ds-2ubuntu0.1; locally) | The Ubuntu 24.04 package that CI uses; `libngui/cmake/libngui-api-docs.cmake` requires it |
| gcovr | pinned version | 8.9 | Reads the coverage data with the `gcov` of the compiler that wrote it (`gcov-13`) |
| Zensical | pinned version | 0.1.7 | Builds the site from `mkdocs.yml` ([ADR-156](adr/156-zensical-builds-the-site.md)) |
| MkDocs | pinned version | 1.6.1 | Builds the same `mkdocs.yml` as a check |
| MkDocs Material | pinned version, until its end of life (2027-05-05) | 9.8.3 | Theme of the check |

## Platforms

| Platform | Runner image (CI) | Status |
| --- | --- | --- |
| Linux (Ubuntu 24.04) | `ubuntu-24.04`, version 20261129.29.1 | tested in CI, all backends; locally Ubuntu 24.04.5 LTS |
| Windows (Windows Server 2022) | `windows-2022`, version 20261129.381.1 | tested in CI, Skia job outside the required check |
| macOS (macOS 15, Apple Silicon) | `macos-15-arm64`, version 20261130.0572.1 (macOS 15.8.2) | tested in CI, temporarily only as a warning in the required check |

The runner images change weekly; their software lists are linked from the start of every job log (*Runner Image*, *Included Software*). GCC 13 and 14 come with the Ubuntu image; Clang 19 and 20 are installed by the jobs from the Ubuntu archive, clang-tidy 23 from PyPI: `pip install --require-hashes -r .github/tidy-requirements.txt`, best in a virtual environment.

## Building on Windows

Visual Studio 2022 needs the workload "Desktop development with C++". Set up vcpkg as in [VCPKG.md](VCPKG.md), then build in the "x64 Native Tools Command Prompt for VS 2022", here with the demo programs and vcpkg in `C:\DEV\vcpkg`:

```bat
set VCPKG_ROOT=C:\DEV\vcpkg
cmake --preset skia-msvc
cmake --build --preset skia-msvc
build\skia-msvc\ngui_demo\ngui-demo.exe
```

- **Set `VCPKG_ROOT` in every new prompt:** the prompt replaces a value from the user's environment with the vcpkg that comes with Visual Studio.
- **Known test failures:** where Windows is set to a decimal comma (such as German), `DecimalSpinnerTest.RangeStepEnablingAndAccessibleInfo` and `DecimalSpinnerTest.ValuesFollowPrecisionAndStep` fail, because they expect a decimal point (`2.50`, not `2,50`). `cmake --workflow` then ends with an error, although the programs are built.

## Changing a version

Run all checks of the build workflow (presets `ci`, `multi`, `shared`, `shared-msvc`, `asan`, `tsan`, `tidy`, `docs`, `fuzz`, `skia`, `codespell` and the build against an installation), then update this file. For vcpkg, also follow the recipes in [VCPKG.md](VCPKG.md).
