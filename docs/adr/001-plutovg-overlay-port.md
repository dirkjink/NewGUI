# ADR-001: Overlay port for plutovg

**Status:** Accepted  
**Date:** 2026-12-01  
**Last updated:** 2026-12-07  
**Deciders:** Maintainer  
**Related:** ADR-008 (the same stance on input from outside: bounded, not trusted)

## Context

NewGUI draws SVG icons with lunasvg, which rasterizes through plutovg, a small C library derived from FreeType's
gray rasterizer. Icons come from files, MIME data and application resources, so their content is untrusted.

`LunaSvgRenderer::Render()` refuses an icon whose content reaches more than 65 536 pixels out of the bitmap,
because plutovg's fixed-point arithmetic computes with `long`, which has 32 bits on Windows, and hung there on a
line to x 23 333 330 (found by the fuzz target `VectorIcon`). The guard measures lunasvg's bounding box. The
defect analysis of 2026-11-30 (finding 18) showed that this box leaves out the content of clip paths and masks.
plutovg rasterizes their points all the same:

- a coordinate beyond `long` makes the conversion `FT_COORD(x) = (PVG_FT_Pos)roundf(x * 64)` undefined; on
  x86-64 the shape draws nothing;
- with a 32-bit `long`, the rasterizer's sub-pixel arithmetic overflows from about 8 · 10⁶ pixels on.

A second gap surfaced while answering open question Q5: plutovg locks a font face's glyph cache with a
`CRITICAL_SECTION` on Windows and C11's `mtx_t` where `<threads.h>` exists; otherwise its lock does nothing.
The macOS CI showed that Apple's SDK has no `<threads.h>`, although `LunaSvgRenderer::Render()` is documented as
thread-safe and every window renders icons on its own thread.

Options considered for finding 18:

1. Patch plutovg in an overlay port, clamping where it converts to fixed point.
2. Measure clip paths and masks through lunasvg's DOM API — a heuristic that misses transforms and references.
3. Refuse SVGs with clip paths or masks — impossible: 37 of Haiku's icons use `<mask>`.

## Decision

We build plutovg from an **overlay port** `ports/plutovg`, patterned on `ports/lunasvg`: the baseline's portfile
plus a `PATCHES` list, a port version above the baseline's, and a README per patch (problem, cause, fix,
measurement, regression tests, upstream status). `vcpkg-configuration.json` already lists `ports/` before the
baseline, so every preset, the CI and the fuzz workflow use it.

| Patch | What it does |
|---|---|
| `far-coordinates.patch` | Clamps coordinates and half the stroke width to ±2²⁰ pixels before the 26.6 conversion (NaN becomes 0); clamps the miter limit to 2¹⁴ (NaN becomes 4, SVG's default). |
| `font-cache-lock.patch` | Uses a recursive `pthread_mutex_t` on POSIX systems without `<threads.h>` (macOS). |
| `bounded-dashes.patch` | Dashes only where the stroke can be seen, in `double`, and strokes a path solid that would still need more than 100 000 dashes (added 2026-12-07, sammycage/plutovg#98). |

The bound 2²⁰ was measured, not guessed: plutovg built with its `long` types as `int` (Windows' LLP64) under
UBSan reports nothing with the patch up to 1e30, infinity and NaN, and overflows from 1e6–8e6 pixels without it.
Values inside the bounds convert to the same bits as before, so the icon snapshots stay unchanged.

The overlay is dropped once plutovg releases fixes for all patches and the baseline has that release.

## Consequences

**Positive:**

- Clip and mask content can no longer hang a window thread on Windows or reach undefined behaviour elsewhere.
- SVG text is safe to draw from several windows at once on macOS.
- The fix sits where the problem is, independent of how lunasvg reports bounding boxes.

**Negative:**

- Three patches to carry across plutovg updates; Dependabot does not update an overlay port.
- Content beyond 2²⁰ pixels is drawn with clamped geometry (only clip and mask content can get there; everything
  else is refused before rendering).

**Neutral:**

- The font-cache lock has no regression test: a race between two threads cannot be checked deterministically.
  Both branches of the patch are compiled and the macOS CI confirmed the missing header.
- Implemented in PR #251 (finding 18) and PR #258 (Q5). `bounded-dashes.patch` (2026-12-07) replaced the
  stylesheet that had drawn every dashed stroke solid (ADR-068); its measurements are in the port's README.
