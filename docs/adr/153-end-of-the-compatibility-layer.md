# ADR-153: The compatibility layer is dissolved

**Status:** Accepted  
**Date:** 2026-12-22  
**Deciders:** Maintainer  
**Supersedes:** ADR-011  
**Related:** ADR-030 (half-open rectangles), ADR-051 and ADR-053 (the ported looks and window frames),
ADR-135 (the rules for the layer's files while they exist), ADR-152 (the order of the areas)

## Context

ADR-011 introduced `ngui::compat`, Haiku's drawing rules on top of the canvas: rectangles that include their last
pixel, colors with 8 bits per component, a view with a pen. It was meant to be internal to the ported looks, to last as
long as they are 1:1 ports, and to let Haiku's fixes be applied by diff.

None of the three holds any more. Since ADR-135 the ports no longer line up with Haiku's text, no later Haiku revision
was taken over, and 17 files outside `look/` and `compat/` use the layer. What it costs is a second kind of rectangle, a
common source of errors of one pixel, and two adapters between a control and the canvas.

Options:

1. **Keep it for the looks**, and remove it from the widgets.
2. **Dissolve it completely.**

## Decision

**The layer is dissolved completely** (option 2). The three looks, the window frames and the widgets draw with
`gfx::Canvas` and `look::DrawContext`, with half-open rectangles and `gfx::Color`. The looks implement
`look::ControlLook` directly; the adapter `PortedLook` and `compat::ControlLook` go as well. At the end `compat/` does
not exist.

- **The looks keep their appearance.** Each step leaves the snapshots unchanged. Where that is not possible, the
  difference is shown to the maintainer, who decides.
- **No new use.** New code does not use the layer, and no file starts to.
- The origin notes and Haiku's copyright stay in the files (ADR-013).

## Consequences

**Positive:**

- One kind of rectangle and one kind of color in the whole library.
- About 2,150 lines of layer and 665 lines of adapter go, and with them two conversions per drawing call.

**Negative:**

- About 12,900 lines of looks and frames are converted. Each inclusive rectangle has to be translated with care;
  the snapshots of the three looks in light and dark are the safety net.
- Comparing a look with Haiku's source becomes harder than it is since ADR-135.

**Neutral:**

- Looks outside the repository are not affected: the layer was never installed.
- Until the work is done, ADR-135 applies to the files that are left, and section 17 of the canvas specification
  describes the layer.
- State on 2026-12-22: 16 of 46 files still use the layer, those of the looks Haiku and Flat. No widget, no window frame
  and not the look Be does. Lines that are named by their pixels are drawn with `gfx/private/pixel_line.hpp`, the looks
  draw with `look/private/pixel_drawing.hpp` and `look/private/shared_parts.hpp`, Haiku's color for disabled controls
  comes from `look/private/brightness.hpp`.
