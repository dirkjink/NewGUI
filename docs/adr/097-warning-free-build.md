# ADR-097: Warning-free build and the required Build check

**Status:** Accepted  
**Date:** 2026-11-22  
**Last updated:** 2027-01-02  
**Deciders:** Maintainer  
**Related:** ADR-014 (the supported compilers), ADR-098 (the reproducibility job in the check), ADR-092 (the
rationale job in the check), ADR-099 (the dependency scan kept outside it), ADR-100 (the rest of the CI hardening)

## Context

NewGUI targets GCC, Clang, MSVC and Apple's Clang on Linux, Windows and macOS. Warnings that are tolerated on one
compiler accumulate and hide real problems; a build that is clean on one compiler can break on another. The branch
protection of `main` needs one status check whose name does not change when the compiler matrix changes. Later,
GitHub's hosted macOS arm64 runners turned out to be short of capacity, so macOS jobs were cancelled unstarted and
blocked merges (PRs #219 to #221). The sources record no alternatives for the warning policy.

## Decision

**The build is warning-free on every supported compiler, CI treats warnings as errors, and one aggregate job
"Build" is the required check for `main`, next to "Build site" of the docs workflow.**

- **Warnings** (`CONVENTIONS.md` 1, `libngui/cmake/NguiCompilerOptions.cmake`): `-Wall -Wextra -Wpedantic
  -Wdate-time` on GCC and Clang, `/W4 /permissive- /utf-8 /Zc:__cplusplus` on MSVC. Warnings are fixed, not suppressed; "An
  unavoidable workaround is commented and removed as soon as it is no longer needed." The preset `ci` sets
  `NGUI_WARNINGS_AS_ERRORS` (`-Werror` / `/WX`); `cmake --workflow --preset ci` is the check before every commit.
- **Matrix** (`.github/workflows/build.yml`): Linux with GCC 13 and 14 and Clang 19 and 20; Windows with MSVC 2022;
  macOS 15 on Apple Silicon with Xcode's Clang; Skia builds on Linux (GCC 13) and macOS; the reproducibility job
  (GCC 13, Clang 19); the test-rationale check.
- **Job "Build"** (`if: always()`) waits for all of these and fails unless each succeeded. It has a stable name
  independent of the matrix and is the required status check in the ruleset `protect-main`, bound to GitHub
  Actions as its source, together with no deletion, no force push and required resolution of review threads.
- **"Build site" required too, with no bypass** (since 2026-12-18, as in the template cmake-canonical): the docs
  workflow runs on every pull request, without a path filter, so its job "Build site" always reports; it fails on
  a broken site, a Doxygen warning and a test without a rationale. The ruleset has no bypass actors and the branch
  protection enforces it for administrators as well: a change reaches `main` only through a pull request whose
  checks passed. Applied by `.github/scripts/configure-repository.sh`.
- **Outside the required check:** the dependency scan (ADR-099) and Skia with MSVC, "until its build time and
  stability are known".
- **Pull requests that change only documentation** (since 2026-12-07): the first job, "Changes", compares the
  pull request with its base. If every changed file is a Markdown file outside `vcpkg-ports/`, `mkdocs.yml`, an
  issue form, or a file that only the always-running checks read (the docs workflow with its scripts, hook and
  Python requirements; codespell's configuration and requirements), the jobs that build, test or scan the code are
  skipped, and "Build" counts them as passed. Spelling and the rationale check must still pass, and the docs
  workflow still builds the site. The run on Mondays and a manual run
  always run every job. A failing comparison stops "Changes", and "Build" then fails.
- **`main` is checked at night** (since 2027-01-02): `build.yml` and `tidy.yml` no longer run on every push to
  `main`, because their jobs took the runners from open pull requests, which were already checked before the merge.
  A night without a new commit skips the jobs that build, test or scan; on Mondays everything runs. GitHub starts
  scheduled runs hours late, so they are planned for the evening. CodeQL, Scorecard and the docs still run on every
  push.
- **macOS only warns, as a dated workaround** (2026-11-30): "Build" still waits for both macOS jobs, but a result
  other than `success` becomes `::warning title=macOS not required::…`. The comment says to remove it "once they run
  reliably", so that macOS fails the check again.

## Consequences

**Positive:**

- Code that compiles cleanly on one compiler but warns on another cannot be merged.
- Adding or removing a compiler changes the matrix, not the branch protection.
- A pull request that changes only documentation waits minutes, not the half hour of the code jobs, and needs no
  macOS runner.

**Negative:**

- Every pull request waits for the slowest required job (the macOS Skia job took about 25 minutes with a warm cache
  when it became required, PR #130).
- A conflict between two pull requests that pass on their own is found up to a day after the merge.
- While the workaround is in place, a real macOS failure only warns and can be merged unnoticed.
- A Markdown file that a build or test reads would pass a documentation-only pull request unchecked; the
  classification in "Changes" must grow with such a file. `vcpkg-ports/` is excluded for that reason: its files are
  part of a port's vcpkg hash.
- libc++ gaps found by the macOS jobs constrain all code: no `std::atomic<std::shared_ptr>` (LookRegistry and the
  recorder use a mutex), no `std::from_chars` for floats before LLVM 20 (PR #125).

**Neutral:**

- The decision for Apple Silicon only is stated in PR #125 ("as decided"); the sources give no reason for it.
- Recorded in PR #2, PR #3, PR #125, PR #127, PR #130, PR #222, `CONVENTIONS.md` 1 and 8.2, the header and the
  "Check results" comment of `.github/workflows/build.yml`, and the README.

## History

- PR #3 (2026-11-22) built Linux with GCC 13/14 and Clang 17/18 and Windows with MSVC; Clang moved to 19/20 the same
  day because Clang 17 and 18 get no `std::expected` with the GNU library (ADR-014).
- PR #125 (2026-11-27) added the two macOS jobs outside the required check; PR #130 made them required the same day,
  after both had run green twice on `main` and in #128/#129. PR #222 (2026-11-30) turned their failures into
  warnings.
- 2026-12-07: the job "Changes" skips the code jobs for pull requests that change only documentation; CodeQL ignores
  such pull requests by path.
- 2026-12-08: the docs tooling and codespell's files count as documentation too; a pull request that changed them
  along with documents had built, tested and scanned everything. The rationale check reads one of those scripts
  and runs for every change since.
- 2026-12-18: "Build site" became a required check, the docs workflow lost its path filter (a required check that
  never starts would block the merge), and the administrator bypass was removed, taken over from the template.
