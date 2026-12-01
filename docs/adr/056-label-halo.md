# ADR-056: The label halo stays

**Status:** Accepted  
**Date:** 2026-11-29  
**Deciders:** Maintainer  
**Related:** ADR-018 (the rename from `Desktop` to `LabelHalo`), ADR-050 (L4: no mutable state in a look),
ADR-046 (the false bold the halo is drawn with), ADR-055 (no Haiku pixel fidelity)

## Context

Haiku's `HaikuControlLook::DrawLabel()` (and `BeControlLook`) draw a glow or outline around labels, but only for
labels on the Tracker desktop: windows with the desktop feel, when the background option to outline text is set.
They query the current workspace's background setting and cache it in mutable members (`fCachedOutline`,
`fCachedWorkspace`, `fBackgroundInfo`), which L4 forbids in a NewGUI look. NewGUI has no desktop window. Yet a
label over a busy background (a photo, a wallpaper) is hard to read in any application.

Alternatives:

1. A `blurFilter` in the Extended profile (open point 8 of specification section 24).
2. Drop the effect, because NewGUI has no desktop.
3. Keep Haiku's multi-pass drawing as a state that applications set.

## Decision

Option 3. **`ControlState::LabelHalo`** (in the compatibility layer `B_LABEL_HALO`) requests a label that stays
readable on a busy background; with the flag, `base` is the background colour. Applications and own views that
draw labels through the look set it; NewGUI's standard controls never do.

The Haiku and BeOS looks draw it with the numbers of Haiku's `DrawLabel()`, and the Flat look inherits it:

- on a light background, black text over a white glow of false bold 2 at alpha 30/255 and 1 at 65/255;
- on a dark background, white text with a black outline (false bold 1 at 30/255) and a black shadow one pixel to
  the lower right at 200/255.

`ControlState::IgnoreOutline` turns it off, as in Haiku. The compatibility layer gained false bold in `BFont`,
`SetFont()` with a mask and `SetBlendingMode()` for the line-by-line port.

## Consequences

**Positive:**

- The Haiku look can be drawn as Haiku draws it, without a blur filter in the Extended profile.
- Labels over images get a readable form through the look.

**Negative:**

- **Deviation:** with the flag the outline always applies; Haiku asked the workspace's background setting and kept
  it in a mutable cache, which a NewGUI look may not have.

**Neutral:**

- The ported code keeps Haiku's variable `isDesktop` for diffing with the original.
- Specification section 24 point 8 still says the effect "is dropped in NewGUI", and the L4 note in 18.3 still says
  the desktop-label logic is dropped without replacement; the overview section 10.3 describes the current state.
- Recorded in PR #23, PR #98, PR #163, PR #194, specification sections 18.3 and 24 point 8, and the overview
  section 10.3.

## History

The first ports (PR #23, PR #98) dropped desktop labels together with the mutable members. PR #163 (2026-11-28)
recorded open point 8 as decided: multi-pass drawing in the look, no `blurFilter`, but dropped because NewGUI has no
desktop. PR #194 (2026-11-29) brought the halo back as `ControlState::Desktop` and renamed it in its second commit
to `LabelHalo`, "because the name was not understandable without knowing Haiku: it named the place, not the
effect".
