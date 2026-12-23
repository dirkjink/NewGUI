# ADR-051: Haiku's looks ported 1:1, BeOS look first

**Status:** Accepted  
**Date:** 2026-11-22  
**Last updated:** 2026-12-23  
**Deciders:** Maintainer  
**Related:** ADR-050 (the interface the ports implement), ADR-011 (the compatibility layer they run on),
ADR-012 (how deviations are marked), ADR-039 (the pressed button without invert), ADR-055 (no Haiku pixel
references)

## Context

Haiku has three control looks: `HaikuControlLook` (the default), `FlatControlLook` (an add-on deriving from it) and
`BeControlLook` (an add-on, standalone). NewGUI needed looks for its controls and a way to prove that its backends
are exchangeable. The order and the method of the port had to be chosen.

Alternative recorded: porting the Haiku look first. The sources record no alternative to porting line by line.

## Decision

**All three looks were ported line by line** (until 2026-12-13, see *Consequences*) from Haiku commit `b1d497bb69`
over the internal compatibility layer (`CompatView`, `BGradientLinear`, lines-only `BShape`, …). Only header, includes, namespace and spots marked
`NewGUI:` change. A shared adapter template `PortedLook<Look>` (`src/looks/PortedLook.h`) turns each port into an
`ngui::ControlLook`, so the Haiku and Flat looks need no second adapter. Vertical gradients reproduce Haiku's
`Painter::FillRectVerticalGradient()` sampling.

| Look | Port | Level | Notes |
|---|---|---|---|
| `be` | `BeControlLook` (PR #23) | C1 | no gradients; pressed button tinted instead of inverted |
| `haiku` | `HaikuControlLook` (PR #98) | C2 | linear gradients belong to the Core profile |
| `flat` | `FlatControlLook` (PR #116) | C2 | derives from the ported Haiku look, built in instead of an add-on |

**BeOS look first, default `be`.** Reasons from specification section 1: `BeControlLook` derives directly from
`BControlLook` and is standalone (Flat needs the Haiku look); it uses no gradients and mostly axis-aligned lines and
rectangles, for which section 21 demands pixel identity, so it proves backend exchangeability best; its AA geometry
is limited to radio buttons and arrow triangles. The start setting `ngui.controlLook` defaults to `be`, and `be` is
the fallback for an unknown or incompatible look (L9). Until settings exist, `NGUI_CONTROL_LOOK` selects the look.

## Consequences

**Positive:**

- The looks stay close enough to Haiku's code that improvements there can be taken over.
- Conformance stage C1 rests on the BeOS corpus, which isolates differences between backends.

**Negative:**

- About 12,500 lines of ported looks plus 2,800 lines of compatibility layer (overview 25.2).
- Since ADR-135 (2026-12-13) the ports carry the project's names and were split where the complexity limits
  asked for it: they are ports of Haiku's algorithms, no longer line-by-line copies, and a diff against Haiku
  does not line up name by name (see the state note in ADR-011).
- Each port carries marked deviations: no desktop-label caches (L4), `be_plain_font` and `ui_color()` from text
  system and palette, the flat button's base colour instead of the parent's low colour; Haiku frames grow with the
  font, so `FrameInsets()` takes the text system.
- Haiku's bugs are fixed with a marker rather than copied: PR #116 first took over Flat's swapped slider fill
  colours, PR #117 corrected them.

**Neutral:**

- Recorded in PR #23, PR #96, PR #98, PR #116, PR #117, specification sections 1 and 18.4, and the overview
  section 11.2.
- Since 2026-12-22 the looks draw on the canvas and implement `ControlLook` directly; the compatibility layer and
  `PortedLook` are gone (ADR-153). The drawing is the same.
