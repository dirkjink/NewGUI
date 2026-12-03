# ADR-115: A shadow around open menus

**Status:** Accepted  
**Date:** 2026-12-03  
**Deciders:** Maintainer  
**Related:** ADR-114 (round corners and shadows of frames and menus), ADR-057 (popups belong to their window)

## Context

macOS's menus cast a soft shadow around them. ADR-114 rounded the menus, but left them without a shadow: a menu's
popup window is exactly as large as the menu, so there is no room around it to draw one, and a larger window would
catch the clicks next to the menu and hand the menu positions offset by the shadow.

## Decision

**The look names how far a menu's shadow reaches and draws it; the window makes the menu's popup that much larger,
takes the mouse only on the menu, and hands the menu its own positions.**

```cpp
class ControlLook {                                           // interface version 11
    virtual Insets MenuShadowInsets() const;                  // none
    virtual void   DrawMenuShadow(DrawContext&, gfx::Rect menu) const;   // nothing
};
```

- Where the platform has transparent windows, a menu's popup window is the menu's frame grown by the insets (at most
  64 per side; negative or non-finite insets count as 0), transparent and cleared transparent.
- It is drawn as the look's shadow around the menu, then the menu (cut to `MenuCornerRadius()`) beside it at
  (left, top).
- Its input shape (`WindowFrameLayout::input`, ADR-114) is the menu.
- Mouse positions from the popup are moved by (−left, −top) before they reach the menu.
- The root view's frame stays the menu's own: positioning, tracking and snapshots do not see the shadow; snapshots
  with popups draw it before the menu.

Recorded in specification 18.16.

## Consequences

**Positive:**

- A macOS look gets menus with a shadow that does not catch clicks, where the window system supports input shapes.
- Without insets, or without transparent windows, menus are exactly as before.

**Negative:**

- Plugins built for interface version 10 are refused (L12) and must be rebuilt.
- Where the window system cannot cut the input, clicks on the shadow reach the menu's popup, which takes them as
  clicks outside the menu and closes it.
- Placing the menu on the screen ignores the shadow; it may reach beyond the screen's edge.
