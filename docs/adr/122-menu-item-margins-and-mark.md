# ADR-122: Menu item margins and mark by the look

**Status:** Accepted  
**Date:** 2026-12-04  
**Deciders:** Maintainer  
**Related:** ADR-114 (round corners of menus), ADR-115 (menu shadows), ADR-118 (list metrics by the look)

## Context

A menu's items keep a margin on the left for the mark of a marked item (`BMenu::SetItemMargins()`). NewGUI took
Haiku's: 2.3 times the label spacing (14 pixels at Haiku's 12-point font), and drew Haiku's check mark in it
(`BMenuItem::_DrawMarkSymbol()`), both in its own code.

macOS 26's menus have a wider column for the mark (the label begins 23.5 points from the menu's edge, the check mark
lies between 10 and 19.5 points; measured in the macOS look's repository, `screenshots/menu.light.png`) and inset
their selection 5 points. With Haiku's margin, the macOS look's mark lay on the menu's left edge, under its rounded
corner (the look's desktop test, 2026-12-04).

A menu field opens its menu 8 pixels left of its bar's item, Haiku's width of the mark's column less the bar's own
margin, so that the label stays where it was.

## Decision

**The look names the items' margins and draws the mark; the menu keeps the layout.**

```cpp
class ControlLook {                                                       // interface version 15
    virtual Insets MenuItemMargins(const TextSystem&) const;              // Haiku's formula
    virtual void   DrawMenuItemMark(DrawContext&, const gfx::Rect& margin, const gfx::Color&,
                                    ControlStateFlags) const;             // Haiku's check mark
};
```

- **Margins:** `BMenu` takes them when it is made, as Haiku took the label spacing (since 2026-12-24 at each layout,
  see the addendum). Menu bars and a menu field's bar
  keep setting their own (Haiku).
- **Mark:** the look gets the item's left margin over the item's height (exclusive, as `Frame()`), the color Haiku
  tinted from the label's, and Disabled and Activated; the default reproduces Haiku's drawing exactly.
- **Menu field:** the menu opens 8 pixels left as before, and further left by what the look's left margin exceeds
  Haiku's (the default's) with the same label spacing.

Recorded in specification 18.16.

## Consequences

**Positive:**

- A macOS look can give the mark its column inside the menu and draw macOS's check mark.
- Haiku's looks draw menus unchanged: the defaults reproduce the former drawing, and the snapshots stay the same.

**Negative:**

- Plugins built for interface version 14 are refused (L12) and must be rebuilt.

**Neutral:**

- A menu takes its margins from the look current when it is made, like Haiku's label spacing; a window with a look of
  its own does not change the margins of menus made before.

## Addendum: a menu follows the look (2026-12-24)

A menu asks its look for the margins each time it lays out or draws its items, unless `set_item_margins()` set them.
Before, it kept those of the look it was made in, so that after a change of look it differed from the menus of a new
window. `StatusBar` and `TabView` lost the same behavior on 2026-12-23 (addendum to ADR-110). Menu bars and a menu
field's bar set their own margins, as before.
