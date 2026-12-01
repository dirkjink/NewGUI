# ADR-039: No XOR drawing mode

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-026 (the Core profile and its one exception), ADR-051 (the ported looks), ADR-066
(BColumnListView), ADR-011 (the compatibility layer that receives `B_OP_INVERT`)

## Context

Haiku highlights in a few places by inverting pixels (`B_OP_INVERT`, `InvertRect`): `BeControlLook` once, for the
pressed state (`BeControlLook.cpp:2737` in Haiku), `BColumnListView` four times and `BTextView` once (specification
16). The Core profile has a single blend mode, SrcOver (specification 4.3); inverting is the only documented
exception to the rule that the three Haiku looks map onto the Core profile.

Alternatives for the selection highlight (open point 24.4): define a selection colour in the ControlLook (the
original proposal), or follow Haiku per class.

## Decision

There is **no invert drawing mode** in any profile. Each use gets its own substitute:

- **BeOS look, pressed state:** the inverted rectangle becomes a `FillRect` with `tint_color(base,
  B_DARKEN_2_TINT)` at alpha 0.5, "a deliberate and documented visual deviation" (specification 16). The port marks
  it with a `NewGUI:` comment.
- **`BTextView`:** as in Haiku, only the text view inverts. While the view is active, NewGUI fills the selection with
  the inverted background colour and draws its text in the inverted text colour (2026-11-24).
- **`BColumnListView`:** like Haiku's, it highlights with the system colours `ListSelectedBackground` and
  `ListSelectedItemText`, lightened without focus; each can be changed with `SetColor()` (2026-11-26).
- **No ControlLook entry** for a selection colour, unlike the original proposal of open point 24.4.
- The internal compatibility layer accepts `B_OP_INVERT` but draws SrcOver; debug builds warn on stderr
  (`CompatView::SetDrawingMode()`).

## Consequences

**Positive:**

- The Core profile keeps a single blend mode that every backend implements.
- The text selection keeps Haiku's inverted appearance.

**Negative:**

- The pressed button of the BeOS look differs visibly from Haiku and has its own reference image (specification
  21.3).
- Ported drawing code that sets `B_OP_INVERT` through the compatibility layer gets SrcOver instead.

**Neutral:**

- Overview 25.1 summarises the deviation as "NewGUI darkens semi-transparently instead"; that describes the BeOS
  pressed state, while text selection uses inverted colours.
- Recorded in specification sections 16, 21.3 and 24 (point 4), overview section 25.1 and PR #161.
