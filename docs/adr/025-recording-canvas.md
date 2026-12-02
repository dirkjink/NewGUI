# ADR-025: Recording Canvas and immutable DisplayList

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-026 (the isolation rules around it), ADR-027 (the binary form of the list), ADR-035 (how windows
compose and present the lists), ADR-040 (BPicture as a list), ADR-034 (rendering the lists on CPU or GPU)

## Context

In Haiku, a `BView` draws immediately: it holds drawing state (high colour, pen, drawing mode) and sends its calls
to the app_server, which rasterises them. NewGUI has no app_server, and the renderer is meant to be exchangeable
while views and the ControlLook stay unchanged (specification section 1). The same drawing also has to reach other
targets: the screen, SVG and PDF export, printing and tests. Some platforms allow GPU drawing only on the main
thread, while every window runs on its own thread.

The overview (section 3.2, "why record instead of draw directly") contrasts recording with direct drawing; the
sources record no other alternative.

## Decision

Views and the ControlLook draw on a **`gfx::Canvas` that only records**. Its result is a **`DisplayList`**, which a
backend renders.

- **Canvas** (specification 6): `Save`/`Restore`/`Translate`, `ClipRect`/`ClipOutRect`, the fill and stroke
  operations of the Core profile, `DrawImage`, `DrawGlyphRun`, `DrawList` (nesting) and `Finish()`. Translations
  are applied to the coordinates in the frontend, so the list holds only absolute coordinates and no
  `Save`/`Restore`/`Translate`. The Canvas records ready-to-draw data: gradient points are translated and rounded
  rectangles normalised (`RRect::Normalized()`), "so that no backend has to implement the radius rule itself"
  (PR #14).
- **Errors:** invalid input (NaN, negative widths, empty spans …) discards the operation deterministically,
  independent of the backend; it is counted in `DiscardedOperations()` and warned about in debug builds. The Canvas
  throws no exceptions. Empty rectangles are valid calls without effect.
- **DisplayList** (specification 11.1): immutable after `Finish()`, reference-counted (`DisplayListRef`, a
  `std::shared_ptr<const DisplayList>`), **thread-neutral** (recorded on the window's looper thread, renderable on
  another) and **self-contained** (arrays inline; images, sub-lists and fonts only through counted handles).
- **Views** (PR #35): `BView::Draw(DrawContext&)` draws in view coordinates on `context.canvas`; BView's drawing
  state (high colour, pen …) does not exist. Each view keeps its last list; `Invalidate()` drops only that list.
  `RecordTree()` composes a frame from the view's list and those of its visible children, each clipped to its frame
  and offset by frame minus scroll origin via `DrawList`; only references are copied.

## Consequences

**Positive:**

- The renderer is exchangeable: no line outside a backend sees a render-library type (ADR-026).
- One list serves the screen, SVG/PDF export, printing and tests; as text (dump backend) it can be compared without
  pixels.
- Windows record on their own threads while the main thread can render on the GPU (ADR-034).
- Unchanged views cost nothing per frame: their lists are reused by reference.

**Negative:**

- Haiku's stateful drawing API is not on `BView`. Ported drawing code goes through the internal compatibility layer
  (ADR-011); new code calls the Canvas, e.g. `context.canvas.FillPath(shape.ToPath(), paint)` instead of
  `BView::FillShape()` (PR #80).
- The smallest invalid unit is a whole view, since a view's list is only re-recorded as a whole (ADR-034).
- `BBitmap` is not a drawing target for views (ADR-041).

**Neutral:**

- Recorded in specification sections 2, 3, 6 and 11, overview sections 3.1 and 3.2, PR #13, PR #14 and PR #35.
