# ADR-031: Pixel-snapped axis-aligned primitives and fractional scaling

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-029 (Blend2D, checked pixel-identical against Skia), ADR-030 (half-open rectangles), ADR-032 (clip
rectangles rounded by the same rule), ADR-089 (the conformance tolerances)

## Context

The bevel frames of the Haiku looks are made of 1-pixel lines in alternating colours; with antialiasing they would
blur (specification 4.4). Coordinates are logical pixels, and a surface has a scale factor such as 1, 1.5 or 2
(specification 4.2), so edges of axis-aligned primitives and clips have to land on device pixels by a fixed rule.

For fractional scales, open point 24.2 named two rules:

1. Round in logical pixels, then scale.
2. Scale first, then round to device pixels.

## Decision

**Rasterisation rules** (specification 4.4):

- **A1:** axis-aligned rectangles, rectangle frames and axis-aligned lines are rasterised **without antialiasing**;
  their edges are rounded to whole device pixels after scaling (`floor(v + 0.5)`).
- **A2:** all other geometry (ellipses, arcs, rounded corners, diagonal lines, polygons) is antialiased when
  `Paint::antialias` is set (default `true`).
- **A3:** an axis-aligned line of width `w` covers the rectangle obtained by widening the segment by `w/2` on both
  sides; the cap decides the extent along it (`Butt`: none, `Square`: `w/2`).

**Scaling:** the scale factor is not part of the DisplayList; the backend applies it when rendering, so one list can
be rendered at any scale. Rule 2 applies, **scale first, then round to device pixels**: Skia and Blend2D map every
edge of an A1 primitive and of a clip rectangle with `floor((v + offset) · scale + 0.5)`; at scale 1.5, `[1, 3)`
becomes `[2, 5)` (open point 24.2, implemented 2026-11-23, specification 13.2).

The Skia backend draws A1 operations itself in device pixels, and `StrokeRect` (inside the rectangle, 6.1) as four
rectangles, "so that it is exact at every scale" (PR #20); A2 geometry and text go through Skia under the scale
matrix. Blend2D fills A1 operations as integer device rectangles, which its analytic antialiasing covers fully
(PR #101).

## Consequences

**Positive:**

- The 1-pixel bevels of the Haiku looks stay sharp at every scale.
- Axis-aligned primitives are pixel-identical across backends at scales 1, 1.5 and 2, which `CrossBackendTest`
  checks for every draw call of the BeOS and Haiku looks (conformance stage C1×).

**Negative:**

- Antialiased geometry is not pixel-identical across rasterizers and needs tolerances (ADR-089).
- Blend2D cannot honour `Paint::antialias = false` for A2 geometry (ADR-029).

**Neutral:**

- The sources record no reason for choosing "scale, then round" beyond the worked example.
- Recorded in specification sections 4.2, 4.4, 13.2 and 24 (point 2), overview sections 3.3 and 3.7, PR #20,
  PR #101 and PR #161.
