# ADR-110: Sizes and parts of controls from the look

**Status:** Accepted  
**Date:** 2026-12-02  
**Deciders:** Maintainer  
**Related:** ADR-109 (the tab bar a look places), ADR-108 (the surface of groups), ADR-050 (the ControlLook
interface the methods join)

## Context

Some sizes and parts of Haiku's controls are fixed in the control, not asked of the look:

- `BButton` is 1.8 times the text's height high, `BMenuField` its menu bar's, `BTextControl` its text view's
  with 2 pixels around it (`kFrameMargin`), the tabs of `BTabView` the text plus 1.3 label spacings.
- `BScrollBar` always has arrow buttons at both ends.
- `BTabView` draws the frame around its pages with `DrawGroupFrame()`, as a box.

A macOS look needs macOS's sizes (buttons and popup buttons 24 points high, text fields 22, tabs 24), a text field
whose rounded border leaves room around the text view (which fills its rectangle), scroll bars without arrows and a
tab view whose pages are rounded less than a box and have an edge. The look's frame and background insets do not
reach these: the button's formula only grows with them.

## Decision

**The look may set them; the defaults are Haiku's.**

```cpp
enum class ControlKind : uint8_t { Button, MenuField, TextControl, TabBar };
class ControlLook {                   // interface version 7
    virtual std::optional<float> ControlHeight(ControlKind, const TextSystem&) const;  // nullopt
    virtual Insets TextControlInsets(const TextSystem&) const;                        // 2 all round
    virtual bool   HasScrollBarArrows() const;                                        // true
    virtual void   DrawTabContentFrame(DrawContext&, gfx::Rect&, const gfx::Color&,
                                       BorderFlags) const;                            // DrawGroupFrame()
};
```

- Heights are pixel counts and replace the control's own formula for its preferred height; a height the
  application gave (`BTabView::SetTabHeight()`) wins.
- `BTextControl` recomputes its sizes and `BSlider` takes its default bar color anew when they come into a window,
  `BTabView` places its pages anew then and when the look changes: a window may have a look of its own
  (specification 18.5).
- Without arrows the scroll bar's thumb moves along the whole bar, and no part of it steps like an arrow.

Recorded in specification 18.13 (rule L18) and 18.2.

## Consequences

**Positive:**

- A look can give controls the sizes and parts of the system it imitates; Haiku's looks and every layout with them
  are unchanged.

**Negative:**

- Plugins built for interface version 6 are refused (L12) and must be rebuilt.
- Only these four controls have a height of the look; others (check boxes, sliders) keep Haiku's formulas until a
  look needs them.

**Neutral:**

- A general "metrics" object for all controls was not chosen: each hook is where Haiku has a fixed value, with
  Haiku's value as its default (L8).

## Addendum: no height is kept from the first look (2026-12-23)

`StatusBar` and `TabView` measured the height of the bar and of the tabs once and kept it, so that after a change to
a look with another font they were 3 pixels lower or higher than in a window made in that look. Both measure each
time now; a height set by `set_bar_height()` or `set_tab_height()` counts as before. Found by switching the gallery
between all looks and comparing its layout with that of a new window; the gallery laid itself out a second time after
each switch, which changed nothing and is gone.
