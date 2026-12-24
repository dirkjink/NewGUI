# ADR-091: Fuzzing in the test tree

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-095 (dependencies only through vcpkg, which ruled out FuzzTest), ADR-027 (the DisplayList trust
boundary, an early fuzz target), ADR-092 (the rationale block fuzz targets carry too), ADR-100 (the other CI
security checks)

## Context

NewGUI processes data it did not create: serialized DisplayLists, images, fonts, translation catalogues, messages,
recordings, remote-control frames. Such code and code that computes bounds needs fuzzing. The tool has to fit the
project's rules: dependencies only through vcpkg, and a test suite that runs with GCC, Clang and MSVC. The
alternatives were:

1. **Google FuzzTest.**
2. **libFuzzer**, which ships with Clang.
3. OSS-Fuzz containers (named as not used in the header of `fuzz.yml`).

## Decision

NewGUI fuzzes with **libFuzzer on its own toolchain**, with the targets in the normal test tree (option 2).

- **Targets:** one file `tests/fuzz/<Name>Fuzz.cpp` per target with `NGUI_FUZZ_TARGET(Name) { … }` from
  `tests/fuzz/FuzzTarget.h`; invariants are checked with `NGUI_FUZZ_CHECK`, and the body carries the same rationale
  block as a test. Targets are found by file name; there is no list of targets.
- **Regression in every test run**, with every compiler including GCC and MSVC: the test
  `FuzzRegressionTest.<Name>` replays the empty input and every file in `tests/fuzz/corpus/<Name>/`.
- **Exploration at night:** the preset `fuzz` (Clang only) builds each target with libFuzzer, AddressSanitizer and
  UndefinedBehaviorSanitizer; the library is instrumented with `-fsanitize=fuzzer-no-link`. `fuzz.yml` runs nightly
  and on demand (time per target as input, default 600 s), one job per target. Targets that draw with Skia are
  built with the preset `fuzz-skia`.
- **Findings** (artifact `fuzz-finding-<Name>`) go into the target's corpus first, so they stay a regression input
  for ever, and then the code is fixed.
- **Scope rule** (`CONVENTIONS.md` 8.3): code that processes data from outside or computes bounds gets a target.

FuzzTest was rejected because it has "No vcpkg port (violates 'dependencies only through vcpkg')", fetches
Abseil, RE2 and GoogleTest itself by FetchContent, and fuzzes only with Clang, not at all with MSVC. libFuzzer needs
no dependency, and Scorecard recognises C++ targets by `LLVMFuzzerTestOneInput`.

## Consequences

**Positive:**

- Every compiler job replays all findings cheaply; a fixed bug cannot return unnoticed.
- No new dependency and no separate fuzzing infrastructure.
- Adding a target is adding a file.

**Negative:**

- Exploration runs only with Clang and only nightly, so a new bug may be found a day after the merge.
- One job per target: the nightly workflow grows with the number of targets (38 files `tests/fuzz/*Fuzz.cpp` on
  2026-12-01).

**Neutral:**

- Scorecard's "Fuzzing" check looks for libFuzzer targets only when C++ has a large share of the repository, so its
  score follows the language share, not the actual fuzzing (`SECURITY.md`).
- The feature overview (section 23) counted 39 fuzz targets where the code has 38, and `SECURITY.md` named only
  the first six as if complete; PR #271 (2026-12-02) corrected the count and marked the list as examples.
- Recorded in PR #8, `CONVENTIONS.md` 8.3, the header of `.github/workflows/fuzz.yml` and `SECURITY.md`.

## Addendum: one build for all targets of a preset (2026-12-24)

Every nightly job built the library for its one target, about a third of the night's machine time. Now one job per
preset (`fuzz`, `fuzz-skia`) builds all of its targets and hands the programs to the jobs that fuzz, as an artifact
kept for one day. One job per target stays, so that a finding stays with its target. If a preset does not build, all
of its targets fail; the other preset's still run.
