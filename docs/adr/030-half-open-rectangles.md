# ADR-030: Half-open rectangles and sizes as pixel counts

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-009 (no source compatibility with Haiku), ADR-011 (the compatibility layer that converts),
ADR-012 (marking ported deviations), ADR-031 (rounding of edges to device pixels), ADR-032 (the integer clip
rectangles)

## Context

Haiku's `BRect` is inclusive: `BRect(0, 0, 9, 9)` covers 10 × 10 pixels, and `BSize` stores the width minus one.
Code that mixes both forms needs `+ 1` and `- 1` everywhere. Haiku itself computes in pixel counts internally and
converts only at the interface (PR #40).

Alternatives:

1. Keep Haiku's inclusive `BRect` in the public API.
2. Half-open rectangles, with the ±1 conversion at the interface as Haiku does.
3. Half-open rectangles and pixel counts throughout, conversion only where ported code needs it.

## Decision

Rectangles are **half-open** and sizes are **pixel counts** (option 3).

- `gfx::Rect{x0, y0, x1, y1}` covers `[x0, x1) × [y0, y1)` (specification 4.1). A rectangle with `x1 <= x0` or
  `y1 <= y0` is empty (NaN counts as empty), and operations on it have no effect. The centre of pixel `(i, j)` is
  `(i + 0.5, j + 0.5)`.
- Set semantics (PR #10): touching rectangles do not intersect, an empty rectangle is contained in every rectangle,
  and `|` ignores empty operands (`BRect::operator|` does not).
- `Size{1, 1}` is one pixel; `IntRect` is the integer, half-open rectangle of clips (PR #11).
- New names per K5 because the meaning differs: `gfx::Rect`, `gfx::Point`, `gfx::Size`, `gfx::Color`. Haiku's
  `BRect`, `BPoint`, `BSize` and `rgb_color` are not ported to the public API or to new code (CONVENTIONS.md
  section 3, rule 1). They exist only in the internal compatibility layer, which converts with
  `FromBRect(r) = {r.left, r.top, r.right + 1, r.bottom + 1}` (specification 17.1).
- In the layout engine and the controls, sizes are pixel counts, i.e. Haiku's value + 1; where Haiku positions with
  inclusive `Bounds()`, NewGUI uses `x1 - 1` and `y1 - 1` (PR #40, PR #44).

Reason recorded: the half-open form avoids the typical off-by-one errors (overview 2.5).

## Consequences

**Positive:**

- `Rect{0, 0, 10, 10}` is exactly 10 × 10 pixels; widths need no correction, and adjacent rectangles neither overlap
  nor leave gaps.
- The Canvas, the clip region and the backends share one convention (Skia is half-open as well, PR #19).

**Negative:**

- Every ported calculation with inclusive bounds (`right - left + 1`, `right--` …) must be checked explicitly
  (CONVENTIONS.md section 3, rule 1); many ported widgets list "sizes as pixel counts (Haiku + 1)" among their
  deviations.
- Some ported geometry keeps Haiku's inclusive arithmetic inside and converts at its edge, e.g. `BTabView`, whose
  `TabFrame()` returns half-open frames over the same pixels (PR #50).

**Neutral:**

- Recorded in specification sections 4.1 and 17.1, CONVENTIONS.md section 3 (rule 1) and section 4.2, overview
  section 2.5, PR #10, PR #40 and PR #44.
