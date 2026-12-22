# ADR-109: Tab bar placed by the look

**Status:** Accepted  
**Date:** 2026-12-02  
**Deciders:** Maintainer  
**Related:** ADR-108 (the surface of the tab view's content), ADR-050 (the ControlLook interface the method joins)

## Context

`BTabView` places its tabs as Haiku does: at the start of their side, after the window spacing, the box around
the pages beginning after them without its border on the tabs' side, drawn after the tabs. The look draws each tab
(`DrawActiveTab()`, `DrawInactiveTab()`) and its label (`DrawLabel()`), but the label carries only the disabled
state, so a look cannot tell the selected tab's label from the others.

macOS 26 draws the tabs of a tab view as a segmented control: in the middle of the top edge, the content's box
running through the middle of the control, the selected segment in the accent colour with a white label. The
geometry is the tab view's, not the look's; a look drawing the tabs as segments would still get them at the left,
above the box, with a dark label on the accent.

The options were:

1. The look says how the tabs are placed (`TabBar()`: centered, the box through them), and the selected tab's label
   is drawn activated.
2. A segmented control as a view of its own, which a macOS application would use instead of `BTabView`.
3. No change in NewGUI: the look draws segments where Haiku puts the tabs, the selected one without the accent.

## Decision

**The look places the tab bar, and the selected label is activated (option 1).**

```cpp
struct TabBarLayout { bool centered = false; bool overContent = false; };
class ControlLook {                   // interface version 6
    virtual TabBarLayout TabBar() const;   // {}: Haiku's
};
```

- `centered`: `TabFrame()` puts the tabs together in the middle of their side; their sizes stay the tab view's.
- `overContent`: `DrawBox()` begins in the middle of the tabs with every border, and `Draw()` draws it before the
  tabs. The pages still begin after the tabs.
- `BTab::DrawLabel()` passes `ControlState::Activated` for the selected tab, without `ControlState::IsControl`,
  which only `ControlLook::Flags()` of a control sets (since interface version 25 `Control::look_state()`); Haiku's looks ignore it there.

Recorded in specification 18.12 (rule L17) and 18.2.

## Consequences

**Positive:**

- A look such as the macOS one draws the tab bar where macOS has it, with the selected label in its own colour.
- Haiku's looks and every existing tab view are unchanged.

**Negative:**

- Plugins built for interface version 5 are refused (L12) and must be rebuilt.
- A look tells the selected tab's label by a flag combination (activated, not a control) rather than a flag of its
  own; Haiku's vocabulary (L5) has none for it.

**Neutral:**

- Option 2 may still come for applications that want a segmented control outside a tab view; `BTabView` is what
  Haiku applications use for pages.
