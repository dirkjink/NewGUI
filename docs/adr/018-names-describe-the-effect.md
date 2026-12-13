# ADR-018: New names describe the effect

**Status:** Accepted  
**Date:** 2026-11-29  
**Deciders:** Maintainer  
**Related:** ADR-010 (K5: a new name whenever the meaning changes), ADR-056 (the label halo that was renamed)

## Context

K5 (ADR-010) says when NewGUI needs a new name: whenever its element does not mean what Haiku's does. It does not
say how to choose that name. Haiku's names often describe where or why something happens in Haiku.

PR #194 brought Haiku's halo around labels: a light glow or a dark outline that keeps a label readable on a busy
background. Haiku draws it for labels in its Desktop window (desktop feel and desktop look) and asks the current
workspace's background setting for it. NewGUI has no such window. The new `ControlState` flag that requests the
halo was first named `ControlState::Desktop`, after Haiku's trigger.

Options for the flag's name:

1. `ControlState::Desktop`, the place where Haiku uses the effect.
2. A name for the effect itself.

## Decision

The flag is **`ControlState::LabelHalo`** (in the compatibility layer `B_LABEL_HALO`, option 2). The second commit
of PR #194 renamed it "because the name was not understandable without knowing Haiku: it named the place, not the
effect".

The rule this applies: **a new name says what the element does, so that a reader understands it without knowing
Haiku or its history.** Inside ported code, Haiku's names stay where they ease the comparison with the original:
the ported `DrawLabel()` keeps its local variable `isDesktop`, now computed from `B_LABEL_HALO`. (Since ADR-135
the ported code has the project's names: `draw_label()` with `is_desktop`, computed from
`look::ControlState::label_halo`.)

## Consequences

**Positive:**

- The public API reads on its own: a caller who draws a label on a wallpaper or picture finds `LabelHalo`
  without knowing about Haiku's Desktop window.

**Negative:**

- Public and ported names diverge (`LabelHalo` versus `isDesktop`), so a reader of a port must map one to the
  other.

**Neutral:**

- The sources record the rule only through this rename; `CONVENTIONS.md` does not state it.
- Recorded in PR #194.
