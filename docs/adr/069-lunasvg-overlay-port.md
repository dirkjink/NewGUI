# ADR-069: Overlay port for lunasvg

**Status:** Accepted  
**Date:** 2026-11-28  
**Deciders:** Maintainer  
**Related:** ADR-001 (the plutovg overlay port, patterned on this one), ADR-068 (icons drawn with lunasvg),
ADR-091 (the fuzz target that found the defect), ADR-095 (dependencies through the vcpkg manifest)

## Context

The fuzz target `VectorIcon`, seeded with Haiku's icons, found a hang in lunasvg 3.5.0: `Document::loadFromData()`
never returns for an SVG with an unclosed CSS comment at the second character of a style, in a `<style>` element
or a `style` attribute:

```xml
<svg xmlns="http://www.w3.org/2000/svg"><style>x/*</style></svg>
```

"An icon file of 30 bytes hangs the application's thread that draws it." The cause is in `removeStyleComments()`
(`source/svgparser.cpp`): for an unclosed comment `find("*/", start + 2)` returns `npos`, and
`erase(start, end - start + 2)` computes a length of 0 for `start == 1`, so the loop finds the same `/*` forever.
The defect is in lunasvg 3.5.0 and in `master` as of 2026-11-28. Icons are untrusted input.

The sources record no alternatives.

## Decision

lunasvg is built from an **overlay port** `ports/lunasvg`: the baseline's port (lunasvg 3.5.0) with
`unclosed-style-comment.patch` in the `PATCHES` list of `vcpkg_from_github()` and port version 1, so the build
can tell it apart from the baseline's. `vcpkg-configuration.json` puts `ports/` before the baseline, so every
preset, the CI and the fuzz workflow use it.

- **Fix:** an unclosed comment runs to the end of the text, as CSS reads it: `value.erase(start)`, and the loop
  ends.
- **Regression:** both SVGs (`unclosed-style-comment.bin`, `unclosed-inline-comment.bin`) are in the fuzz corpus;
  `FuzzRegressionTest.VectorIcon` draws them in every test run and runs into its timeout without the patch.
- **Exit:** "As soon as upstream fixes the bug, the overlay goes away" — once lunasvg releases fixes for all
  patches and the baseline has that release, the directory is deleted.

## Consequences

**Positive:**

- A malformed icon can no longer hang a window thread.
- The fix is where the defect is, and the README documents problem, cause, fix and tests per patch.

**Negative:**

- A patch to carry across lunasvg updates.

**Neutral:**

- Upstream status per `ports/lunasvg/README.md`: not fixed in 3.5.0 nor in `master` as of 2026-11-28; not
  reported yet.
- Recorded in PR #151 and `ports/lunasvg/README.md`.
