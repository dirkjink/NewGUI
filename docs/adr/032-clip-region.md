# ADR-032: Clipping as an integer region in the frontend

**Status:** Accepted  
**Date:** 2026-11-22  
**Last updated:** 2026-12-23  
**Deciders:** Maintainer  
**Related:** ADR-013 (the licence of the X11 region code), ADR-025 (the Canvas that computes the clip), ADR-027
(the clip table in the DisplayList), ADR-029 (Blend2D's fan-out), ADR-031 (rounding of clip edges)

## Context

Haiku clips with `BRegion`, a banded list of rectangles. Render libraries differ in what they can clip to: Skia
takes regions, Blend2D only a single rectangle. If backends had to combine regions themselves, each would need set
operations and could differ in the result.

For the region's storage, the port considered `std::vector` against Haiku's own `malloc`/`realloc` management
(PR #11).

## Decision

The clip state is a **region of axis-aligned rectangles in whole logical coordinates**, kept as a sorted, disjoint
rectangle list after the model of Haiku's `BRegion` (banding), and **computed in the Canvas frontend**
(specification 7):

- `ClipRect(r)`: `clip := clip ∩ round(r)`; `ClipOutRect(r)`: `clip := clip \ round(r)`; `round()` rounds each edge
  with `floor(v + 0.5)` **after** the current translation. The initial clip is the Canvas bounds.
- Every operation refers to an entry of the DisplayList's clip table; backends receive ready rectangle lists and need
  no set operations.
- While the clip is empty, the frontend discards all operations until the matching `Restore`.
- Clipping to paths or rounded rectangles is not in the Core profile (Extended `pathClip`, reported by no backend).

The region is **ported from Haiku** as `gfx::Region` (PR #11):

- A new name per K5, because the API takes half-open `IntRect`s; internally Haiku already stored exclusive bounds,
  so `_ConvertToInternal` is dropped and the banding algorithm is untouched. `IntRect::RoundedFrom()` applies the clip
  rounding, limited to ±2^30.
- The rectangles are in a `std::vector`; the only rectangle of a region is kept in the object, so that the most
  common clip allocates nothing (amended 2026-12-23). Until then the port kept Haiku's `malloc`/`realloc`, because a
  vector throws when memory runs out and to keep the diff to Haiku small, and a failed allocation left the region
  empty. Running out of memory ends the program since ADR-151, and the diff had grown anyway.
- `RegionSupport.*` (X11 code) keeps its algorithm; `Contains(Point)` rounds with `floor()` instead of toward zero,
  which had put `(-0.5, 0)` into pixel 0.

Backends: Skia sets one rectangle with `clipRect` and several with `SkRegion::setRects` and `clipRegion` in device
pixels; Blend2D fans out per rectangle (ADR-029).

## Consequences

**Positive:**

- Clipping is identical on every backend; no backend implements region algebra.
- Fuzzing the port against a bitmap model found two Haiku bugs, also present in Haiku's current `master`: a leak in
  `MoveFrom()` (hit by every `Canvas::Restore()`) and undefined behaviour in `operator==`/`operator=` with the null
  buffer of a moved-from region. Both are fixed and commented.

**Negative:**

- No rounded or path clipping for applications.
- Clip edges are whole logical pixels; at fractional scales they are rounded once more to device pixels (ADR-031).

**Neutral:**

- Recorded in specification sections 7, 11.2 and 13.2 and PR #11.

**Amended (2026-12-02):** ADR-113 adds rounded rectangles to a clip (`Canvas::ClipRRect()`), kept with the
region in the clip table; the region itself stays an integer region.
