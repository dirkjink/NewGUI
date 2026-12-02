# ADR-038: Paths in the Extended profile instead of general transforms

**Status:** Accepted  
**Date:** 2026-11-24  
**Last updated:** 2026-11-29  
**Deciders:** Maintainer  
**Related:** ADR-026 (Core and Extended profiles), ADR-027 (opcodes 14/15 and the glyph-run flags), ADR-046 (false
bold in the glyph-run flags), ADR-012 (marked deviations from Haiku)

## Context

The Core profile has no scaling and no rotation (specification 6.1). Some Haiku code needs more:

- `BShape` stores contours of lines, cubic Béziers and arcs, which app_server draws through
  `Painter::_IterateShapeData()`; `BPolygon` may be concave.
- `BTabView` rotates the labels of left and right tabs with `RotateBy`, an affine transform.
- `HaikuControlLook` thickens labels with false bold.

Specification section 16 lists, for each Extended capability, what Haiku needs it for and a substitute while it is
missing: for the affine transform, a 90° rotation as a special case through a rotated glyph run. The sources record
no other alternative for paths ("as decided", PR #79).

## Decision

**Bézier paths in the Extended profile** (PR #79, PR #80):

- `gfx::Path`: contours of lines and cubic Béziers (exactly what `BShape` stores), fill rule nonzero or even-odd,
  construction rules like Skia's. `Bounds()` includes control points; `Flatten(tolerance)` returns polylines (Wang's
  formula, at most 1024 lines per curve) as the frontend fallback for backends without `Caps::bezierPaths`.
- `Canvas::FillPath()`/`StrokePath()`, recorded as opcodes `FillPath` (14) and `StrokePath` (15). Skia and Blend2D
  draw paths natively and report `bezierPaths` and `concavePolygons`.
- `BShape::ToPath()` replaces `Painter::_IterateShapeData()`; arcs become cubic Béziers after the SVG implementation
  notes F.6, at most a quarter turn per curve. `BShapeIterator` keeps Haiku's grouping of steps, because code such as
  Icon-O-Matic relies on it. `BPolygon::ToPath()` closes or leaves open. Views draw shapes through the Canvas:

  ```cpp
  context.canvas.FillPath(shape.ToPath(), gfx::Paint{.color = blue});
  ```

**No general transform:** `Caps::affineTransform` is reported by no backend. Text turns only in **quarter turns**
(PR #177): `Canvas::SetTextTurn(turn, pivot)` rotates the following glyph runs by 0°, 90°, 180° or 270° clockwise
around a pivot; the turn is stored in bits 0–1 of the `DrawGlyphRun` flags, `Save()`/`Restore()` keep it, other
operations and the clip never rotate, and a run whose rotated origin would overflow `float` is dropped.
`BTab::DrawLabel()` turns around the centre of the tab like Haiku, so left labels read bottom to top and right labels
top to bottom. False bold travels in bits 2–15 of the same flags (ADR-046). Reason recorded: Haiku's controls need
no more (overview 25.1).

## Consequences

**Positive:**

- `BShape`, `BPolygon` and side-tab labels work as in Haiku on Skia, Blend2D, dump and SVG export; the look interface
  and existing dumps are unchanged.
- The port fixes Haiku bugs: `Bounds()` counted arc radii and angles as points, the step count could overflow into
  the flags after 16 million points, and `BPolygon::MapTo()` divided by zero (PR #80).

**Negative:**

- Applications get no arbitrary rotation, scaling or shear; `BFont` omits rotation and shear (PR #67).
- There is no `BView::FillShape()` or `StrokeShape()`; shapes are drawn through the Canvas.

**Neutral:**

- `BSeparatorView` still draws the label of a vertical separator upright (Haiku rotates it by 90 degrees); its
  comment no longer blames a Canvas without rotation since PR #270 (2026-12-02).
- Recorded in specification sections 6.1, 11.2 and 16, overview sections 10.3 and 25.1, PR #50, PR #67, PR #79,
  PR #80, PR #170 and PR #177.

## History

- PR #50 (2026-11-23) drew the labels of side tabs unrotated, because the Canvas knew no rotation; PR #170 drew the
  labels of vertical separators upright for the same reason. PR #177 (2026-11-29) added quarter-turn glyph runs, the
  substitute specification section 16 proposed, and rotated the side-tab labels.
