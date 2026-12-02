# ADR-108: Groups filled by the look

**Status:** Accepted  
**Date:** 2026-12-02  
**Deciders:** Maintainer  
**Related:** ADR-050 (the ControlLook interface the method joins), ADR-107 (the colours a look supplies the same
way), ADR-106 (the window frame a look supplies)

## Context

Haiku draws a box (`BBox`) and the content of a tab view (`BTabView`) as a frame on the window's background: its
looks' `DrawGroupFrame()` strokes lines, the label of a box sits on the top line. The views in the group, the
controls and the layout views, fill their rectangle with the panel background (`BColorWhich::PanelBackground`), as
`BControl` and `BGroupView` set it; `BControl` does not take its parent's colour.

macOS 26 draws a box and the content of a tab view as a filled area (#F7F7F7 light, #252525 dark) without a
frame, the title of a box above it. A look that fills the group in `DrawGroupFrame()` alone would show every
control in it as a rectangle of the window's colour on the grey, and the label of a box on the edge of the fill.

The options were:

1. The look names the colour of a group's surface; NewGUI gives the views in the group a palette in which the
   panel background is that colour, and a box with a surface puts its label above it.
2. The controls take their parent's colour when attached, as some Haiku views do (`AdoptParentColors()`), and the
   box sets its view colour to the surface.
3. No change in NewGUI: the look draws only an outline, or the application colours the views in its boxes.

## Decision

**The look names the surface, and the views in a group lie on it (option 1).**

```cpp
class ControlLook {                   // interface version 5
    virtual std::optional<gfx::Color> GroupBackground(const Palette& palette) const;  // nullopt
};
```

- A fancy box (not used as a separator) and a tab view with a fancy border ask the window's look. With a colour,
  their children are recorded with a palette whose panel background is the surface (`BView::RecordTree()`), and
  `ViewColor()` and `BView::Record()` of a view resolve its UI colour the same way (`BView::_Palette()`). A box's
  label view is left out: it lies above the surface.
- The look draws the surface itself in `DrawGroupFrame()`, as it draws the frame.
- A box with a surface puts its label above it (`TopBorderOffset()` is the label's height) and spaces its child
  from the surface's edges by the look's `FrameInsets(FrameType::Group)`; without a surface Haiku's sizes stay.
- `SetBorder()` of a box or tab view invalidates their descendants, since their surface comes or goes.

Recorded in specification 18.11 (rule L16) and 18.2.

## Consequences

**Positive:**

- A look such as the macOS one draws boxes and tab views as macOS does, the controls on the surface without
  patches; the application changes nothing.
- Haiku's looks, which fill no groups, and every existing layout are unchanged.

**Negative:**

- Plugins built for interface version 4 are refused (L12) and must be rebuilt.
- Views with a fixed colour (a plain `BView` keeps Haiku's white) stay rectangles on the surface; the application
  gives them the panel background as UI colour if they should lie on it.

**Neutral:**

- Option 2 would change Haiku's colour rules for every look and every view; the palette of a subtree touches only
  groups of a look that fills them.
- Nested groups lie on the surface their look names for the palette inside the outer group.
