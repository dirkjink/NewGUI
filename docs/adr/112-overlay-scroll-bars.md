# ADR-112: Scroll bars over the content

**Status:** Accepted  
**Date:** 2026-12-02  
**Deciders:** Maintainer  
**Related:** ADR-110 (scroll bars without arrows), ADR-050 (the ControlLook interface the methods join)

## Context

Haiku's scroll bars lie beside the content and are always shown. macOS's default (overlay) scroll bars lie over the
content, take no room of their own, and appear only while the content scrolls or the mouse is near; then they fade
out. A look can draw a thin thumb, but where a scroll bar lies and when it is visible are the scroll bar's and the
scroll view's business.

The options were the full behaviour in NewGUI, an overlay appearance beside the content (always shown, thin thumb),
or the legacy style only.

## Decision

**The full behaviour, chosen by the look or the application.**

```cpp
enum class BScrollBarStyle { FromLook, Legacy, Overlay };     // BScrollBarInfo::style, default FromLook
class ControlLook {                                            // interface version 9
    virtual bool ScrollBarsOverlay() const;                    // false
    virtual void DrawOverlayScrollBar(DrawContext&, gfx::Rect bar, gfx::Rect thumb, const gfx::Color&,
                                      ControlStateFlags, BOrientation, float opacity) const;
};
```

- `BScrollBar::IsOverlay()` is the application's style if it chose one, else the look's.
- An overlay scroll bar shows on a value change and while the mouse is on it or a part is pressed; then it stays
  1 s and fades out over 250 ms, drawn anew every 40 ms (`DelayedInvalidate()`, `Clock::Default()`). It has no
  arrows; the look draws it with `DrawOverlayScrollBar()` at the opacity, with `ControlState::Hover` under the mouse.
- `BScrollView` lays its target over the whole inside of its border and the bars over its edges, after the target
  among its children; its preferred size stays the same. It decides after its children are attached
  (`AllAttached()`) and when the look changes, as the bars ask the window's look.

Recorded in specification 18.15 (rule L19) and 18.2.

## Consequences

**Positive:**

- A macOS look shows macOS's scroll bars; any application may choose the style, with any look.
- Haiku's looks and the default style are unchanged.

**Negative:**

- Plugins built for interface version 8 are refused (L12) and must be rebuilt.
- An overlay scroll bar is drawn again every 40 ms while it fades; NewGUI has no opacity for a whole view, so the
  look applies the opacity to its colours.

**Neutral:**

- macOS also widens the thumb under the mouse; the look does that with `ControlState::Hover`. Whether the system
  shows scroll bars always (a mouse without gestures) is not read from the platform; the application's style
  covers it.
