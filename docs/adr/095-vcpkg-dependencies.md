# ADR-095: Dependencies through the vcpkg manifest

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-094 (the features the manifest defines), ADR-099 (the SBOM built from what vcpkg installs),
ADR-102 (how CI caches vcpkg), ADR-028 (Skia from the vcpkg port), ADR-001 and ADR-069 (overlay ports), ADR-091
(FuzzTest rejected under this rule)

## Context

NewGUI builds on Linux, Windows and macOS with several compilers and needs a dozen third-party libraries, each with
transitive dependencies. Their versions must be the same everywhere ("in genau festgelegten Versionen", feature
overview 24.1), and their exact set must be known to produce an SBOM and scan it. Libraries can also come through
CMake's FetchContent, as Google FuzzTest does (PR #8). A package manager that tracks a moving upstream then raises
the question who moves the pinned versions forward, and how.

## Decision

**All dependencies come through the vcpkg manifest `vcpkg.json` with a fixed `builtin-baseline`** (`CONVENTIONS.md`
8.2), built with CMake presets and Ninja.

- **Pinned:** the baseline is a commit of vcpkg (`277978ad`, vcpkg `master` of 2026-11-22, since PR #18). CI checks
  vcpkg out at exactly that commit (`.github/actions/setup-vcpkg`). Moving the baseline is its own, traceable
  change, with the advisories it fixes listed (PR #18: zlib, brotli and three expat CVEs).
- **Optional parts are features**; test-only libraries sit in the feature `tests`.
- **Transitive default features are switched off explicitly:** vcpkg honours `"default-features": false` of a
  transitive dependency "nur, wenn das Manifest es ebenfalls sagt", so FreeType (without brotli and bzip2, PR #19)
  and dbus (without systemd, PR #84) are listed directly.
- **Own ports** live as overlay ports in `ports/` (`vcpkg-configuration.json`): plutovg, lunasvg, accesskit-c.
- **No FetchContent:** a tool that fetches its own dependencies, like FuzzTest, "verstößt gegen „Abhängigkeiten nur
  über vcpkg“" (PR #8).
- **Dependabot moves the baseline forward, never back.** Because the baseline is a `master` commit, Dependabot takes
  it for older than any release tag and proposed older tags (#181, #188), which would have reverted expat, harfbuzz
  and zlib to vulnerable versions. `.github/dependabot.yml` ignores all vcpkg tags `"<= 2026.10.16"`; the bound is
  raised when the baseline is moved past a newer tag by hand.

## Consequences

**Positive:**

- Every machine and CI job builds the same versions; the SBOM lists exactly what is shipped.
- Updates are visible as single pull requests with their security effect.
- Defaults that would drag in further libraries (brotli, bzip2, systemd) stay out.

**Negative:**

- A first build compiles all dependencies from source (Skia alone about 3 minutes on 24 cores, 15–20 minutes
  estimated for a 4-core runner, PR #19); CI depends on caches (ADR-102).
- A library without a vcpkg port cannot be used without writing an overlay port.
- The Dependabot ignore bound has to be maintained by hand, and whether Dependabot compares the range correctly
  could not be verified locally (PR #189).

**Neutral:**

- Plan B, if Dependabot still proposes older tags: ignore vcpkg updates in `dependabot.yml` altogether and maintain
  the baseline by hand (PR #189).
- Recorded in PR #2, PR #3, PR #18, PR #19, PR #84, PR #187, PR #189, `CONVENTIONS.md` 8.2 and the comments in
  `.github/dependabot.yml`.

## History

- PR #2 (2026-11-22) started with the baseline `2026.10.16`; PR #18 (2026-11-23) moved it to `277978ad`.
- PR #187 (2026-11-29) ignored only the tag `2026.10.16`; Dependabot then proposed the next older tag in #188, so
  PR #189 (the same day) ignored the whole range up to it.
