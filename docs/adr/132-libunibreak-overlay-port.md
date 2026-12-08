# ADR-132: Overlay port for libunibreak

**Status:** Accepted  
**Date:** 2026-12-08  
**Deciders:** Maintainer  
**Related:** ADR-069 (the lunasvg overlay port, patterned the same way), ADR-095 (dependencies through the vcpkg
manifest), ADR-097 (warning-free build)

## Context

The job "Standalone against an installation" printed three CMake developer warnings per configure, twelve per run:

```
CMake Warning (dev) at .../share/libunibreak/libunibreak-config.cmake:28 (set):
  Cannot set "LIBUNIBREAK_LIBRARY": current scope has no parent.
```

The cause is the configuration file that the registry's port writes (`libunibreak-config.cmake.in`). It sets
`LIBUNIBREAK_LIBRARY`, `LIBUNIBREAK_LIBRARIES` and `LIBUNIBREAK_INCLUDE_DIR` with `PARENT_SCOPE`. A package
configuration file runs in the scope of the `find_package()` call, so `PARENT_SCOPE` reaches one scope too far.
At the top level of a project there is no parent scope, and CMake warns. The workspace never shows it, because
`libngui` is a subdirectory there; the standalone builds of `libngui`, its tests and the tools call
`find_package(libunibreak)` at the top level, directly or through `find_dependency()` in `libngui-config.cmake`.

The defect is in the baseline's port (libunibreak 7.0) and in vcpkg's `master` (8.0.1) as of 2026-12-08. The
warning-free build (ADR-097) asks for fixing warnings, not suppressing them.

Two ways were offered:

1. An overlay port that fixes the three lines.
2. Calling `find_package(libunibreak)` inside a function in NewGUI's CMake. In `libngui-config.cmake.in` this fits
   badly: `find_dependency()` is a macro that ends with `return()` on failure, which inside a function only leaves
   the function.

## Decision

libunibreak is built from an **overlay port** `vcpkg-ports/libunibreak`: the baseline's port (libunibreak 7.0)
with port version 1, so the build can tell it apart from the baseline's.

- **Fix:** the three `set()` calls lose `PARENT_SCOPE`. The variables then land in the scope of the caller of
  `find_package()`, which is where a configuration file's results belong. NewGUI uses only the target
  `libunibreak::libunibreak`.
- **Everything else unchanged:** sources, `fix_export.patch`, the port's `CMakeLists.txt` and `portfile.cmake`
  are the baseline's.
- **Exit:** once the registry's port is fixed and the baseline has that fix, the directory is deleted.

## Consequences

**Positive:**

- The standalone builds configure without warnings.
- Callers of `find_package(libunibreak)` see the variables, which they did not before.

**Negative:**

- A port to carry across baseline updates; an update of libunibreak in the registry reaches NewGUI only through
  this directory.

**Neutral:**

- libunibreak is built once more; it is a small C library.
- Upstream status in `vcpkg-ports/README.md`: reported as microsoft/vcpkg#55564 (2026-12-08, open).
- Recorded in PR #364 and `vcpkg-ports/README.md`.
