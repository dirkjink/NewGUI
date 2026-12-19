# ADR-011: Internal compatibility layer for 1:1 ports of Haiku code

**Status:** Accepted  
**Date:** 2026-11-22  
**Last updated:** 2026-12-19  
**Deciders:** Maintainer  
**Related:** ADR-009 (no compatibility in the public API), ADR-012 (how deviations in the ports are marked),
ADR-030 (the half-open rectangles the layer converts to), ADR-039 (the one drawing mode it does not support),
ADR-051 (the looks ported over it), ADR-053 (the window frames ported over it), ADR-135 (the project's names
and rules for the layer)

## Context

Haiku's control looks draw through a stateful `BView` API: high and low colours, pen size, `PushState()`, line
arrays, inclusive `BRect` with pixel-centred lines, `B_` constants. NewGUI draws through its own Canvas with
half-open rectangles and an explicit `Paint` (ADR-025). The public API carries none of Haiku's types
(`CONVENTIONS.md` section 3, rule 1).

Options:

1. **Rewrite the looks against the Canvas.** The specification allows this for new looks (18.3, L7).
2. **Port them line by line over a layer that offers Haiku's drawing API on top of the Canvas.**

The overview (25.2) states the trade-off: the layer "would only be dispensable if the looks were rewritten; then
improvements from Haiku could no longer be taken over easily".

## Decision

Since ADR-135 the layer has the project's names: `BRect` is `compat::Rect`, `BView` is `compat::CompatView`,
Haiku's `B_` constants are NewGUI's enums. This record keeps Haiku's names where it describes the decision of
2026-11-22.

NewGUI has an **internal compatibility layer** (option 2; specification section 17, K2 and K3):

- **K2, internal only:** `src/compat/`, namespace `ngui::compat`. Its headers never appear in public headers and
  are not installed. Applications and new looks use only the Canvas and `DrawContext`.
- **Contents:** Haiku's inclusive `BPoint`, `BSize`, `BRect` (ported from Haiku, `b1d497bb69`), `rgb_color`,
  `tint_color`, Haiku's `B_` constants, `BRegion` over `gfx::Region`, `BFont` over the `TextSystem`, gradients,
  lines-only `BShape`, and the stateful `CompatView`. Its scope was derived from what `BeControlLook.cpp` calls
  (PR #22) and grew with what the Haiku look needs, mainly linear gradients (PR #96).
- **Mapping (17.1, 17.2):** `FromBRect(r) = {l, t, r + 1, b + 1}` and `PixelCenter(p) = p + 0.5`; `StrokeLine` and
  line arrays become one `DrawLines(…, Cap::Square)`; `StrokeArc` negates Haiku's counter-clockwise angles;
  `PushState`/`PopState` become `Save`/`Restore` plus the layer's state; `ui_color()` reads the `DrawContext`'s
  palette, there is no global palette. `B_OP_INVERT` is not supported (warning in debug builds, ADR-039).
- **L7:** a ported look creates a `CompatView` over the `DrawContext` per call and converts rectangles at the
  interface; for the controls, a ported look and a new one look the same from outside.
- `CONVENTIONS.md` rule 1 names the layer as the explicit exception to "no `BRect`/`rgb_color`" (PR #22).
- **K3, temporary:** the layer stays as long as a look exists as a 1:1 port.

## Consequences

**Positive:**

- The be, haiku and flat looks and the window decorators are line-by-line ports; Haiku's fixes can be applied by
  diff.
- Haiku's inclusive geometry stays confined to one internal directory.

**Negative:**

- About 2,800 lines of layer plus about 12,500 lines of look ports and about 1,000 lines of decorators
  (overview 25.2) are carried for this purpose.
- Two implementation styles for looks exist side by side (L7).

**Neutral:**

- In the code, the layer is also used by the drawing parts of ported controls (`BBox`, `BScrollBar`,
  `BScrollView`, `BSlider`, `BStatusBar`, `BTabView`, `BMenuItem`, `BToolTip`), not only by looks and decorators
  as the documents first described; PR #271 (2026-12-02) brought K3 and overview 25.2 up to date.
- Recorded in the specification section 17 (K2, K3) and 18.3 (L7), overview 11.2 and 25.2, `CONVENTIONS.md`
  section 3 rule 1, PR #22, PR #23 and PR #96.
- State on 2026-12-19 (architecture review of that day, finding 3): the numbers above are those of the
  decision; the layer has about 1,950 production lines now. Since ADR-135 renamed the layer and the looks, a
  diff against Haiku no longer lines up name by name, and functions were split for the complexity limits, so
  "Haiku's fixes can be applied by diff" no longer holds; no later Haiku revision was taken over. What still
  rests on the layer are the three ported looks and their snapshots (its rounding and gradient rules). Outside
  `look/` and `compat/`, 17 files include its headers, so the exit condition K3 cannot occur while they do.
  Whether the layer becomes the permanent internal drawing API of the ported looks, confined to `look/`, or
  gets an exit condition that can occur, is not decided.
