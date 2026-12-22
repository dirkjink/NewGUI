# ADR-142: Versions in 0.x break compatibility with the minor version

**Status:** Accepted  
**Date:** 2026-12-17  
**Deciders:** Maintainer  
**Related:** ADR-101 (release artifacts), ADR-131 (export macros: the ABI that the soname stands for)

## Context

The API consistency analysis of 2026-12-16 (section 7) found that the installed package configuration declares
`COMPATIBILITY SameMajorVersion` and the shared libraries `SOVERSION ${PROJECT_VERSION_MAJOR}`. With major version
0, `find_package(libngui 0.1)` accepts 0.2, 0.3 and so on, and every 0.x build has the soname `libngui.so.0`. A
source or ABI break inside 0.x, such as the unifications decided in ADR-137 to ADR-141, is detected neither by
CMake nor by the dynamic loader. `docs/RELEASE.md` asked to raise the package version when its API changes, which
under `SameMajorVersion` expresses nothing.

## Decision

- **While the major version is 0, the minor version is the compatibility level**: the package configuration
  declares `SameMinorVersion`, and the shared libraries have `SOVERSION 0.<minor>` (`libngui.so.0.1`).
- **From 1.0**, `SameMajorVersion` and `SOVERSION <major>` again: a source or ABI change needs a new major version,
  a behavior change a release note, a new warning (ADR-137) a note for callers that build with `-Werror`.
- Test support is outside this promise: the inspection and simulation calls of the headless platform and what
  `private/` headers export for the test kit (ADR-087, 2026-12-22).
- The switch is one CMake expression on `PROJECT_VERSION_MAJOR`, so 1.0 needs no edit.

## Consequences

**Positive:**

- An application built against 0.1 is not loaded with a 0.2 library and does not find it through
  `find_package(libngui 0.1)`.

**Negative:**

- Every 0.x minor release needs a rebuild of its users, even without a break.
