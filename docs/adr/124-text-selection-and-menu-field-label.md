# ADR-124: Text selection and menu field label by the look

**Status:** Accepted  
**Date:** 2026-12-04  
**Deciders:** Maintainer  
**Related:** ADR-122 (menu item margins and mark by the look)

## Context

The macOS look's desktop test (2026-12-04) found two of Haiku's behaviours that macOS does not share:

- **Text selection:** `BTextView` marks its selection as Haiku does, with `B_OP_INVERT` over background and text. On
  a white field the selection became black with white text; macOS fills it light blue (#B3D7FF, dark #3F638B) and
  keeps the text's color.
- **Menu field label:** while its menu is open, `BMenuField` fills its label with `MenuSelectedBackground`, as BeOS
  R5 and Haiku do. In the macOS look that is the accent blue; macOS does not mark a popup button's label.

## Decision

**The look may name a selection color and leave the label as it is.**

```cpp
class ControlLook {                                                       // interface version 18
    virtual std::optional<gfx::Color> TextSelectionBackground(const Palette&, ControlStateFlags) const; // nullopt
    virtual bool                      HighlightsMenuFieldLabel() const;                                   // true
};
```

- **Selection:** with a color, the text view fills each part of its selection with it and draws the text over it in
  its own colors; without, it inverts as before. It shows its selection only while it has the focus in the active
  window (Haiku), so `flags` has `Focused` then.
- **Label:** false leaves the label unfilled while the menu is open; the menu opens as before.

Recorded in specification 18.18.

## Consequences

**Positive:**

- A macOS look can show a light blue selection and an unchanged label.
- Haiku's looks are unchanged: the defaults keep the inversion and the highlight.

**Negative:**

- Plugins built for interface version 17 are refused (L12) and must be rebuilt.

**Neutral:**

- A text view without the focus still shows no selection; macOS shows it grey then. A look cannot change that yet.
