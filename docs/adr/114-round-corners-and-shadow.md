# ADR-114: Round corners and shadows of frames and menus

**Status:** Accepted  
**Date:** 2026-12-03  
**Deciders:** Maintainer  
**Related:** ADR-113 (the rounded clip), ADR-106 (the window frame a look supplies), ADR-057 (popups belong to their
window)

## Context

macOS's windows have round corners at the bottom too, and a soft shadow; its menus are rounded. In NewGUI the views
fill their rectangles to the window's and the menu's corners, a frame cannot cut the content (until ADR-113), menu
popups are opaque windows cleared with the menu colour, and a frame drawn larger than its visible part catches the
clicks there, since SDL's hit test covers the whole window.

## Decision

**The frame names the content's shape, the platform is told where the window takes the mouse, and the look rounds
open menus.**

```cpp
class WindowDecorator {
    virtual gfx::RRect ContentShape() const;              // empty: the content as it is
};
struct WindowFrameLayout { …; std::vector<gfx::Rect> input; };   // frame areas and content
class ControlLook {                                       // interface version 10
    virtual float MenuCornerRadius() const;               // 0
};
```

- The window draws its content under `ClipRRect(ContentShape())`.
- A frame may reach beyond its visible parts (`Bounds()`) for a shadow; `input` is its footprint and the content,
  and the SDL platform sets the window's shape from it (`SDL_SetWindowShape()`), so clicks outside go through where
  the window system supports shapes. SDL's renderer also masks what the window shows with that shape, which erased
  the shadow; under macOS, Wayland (`wl_surface_set_input_region`) and X11 (`ShapeInput`) NewGUI therefore sets the
  input shape natively instead (2026-12-06 for Wayland and X11).
- A menu's popup is made transparent when the look rounds menus and the platform has transparent windows, cleared
  transparent, and its list cut to the radius; snapshots with popups show it rounded.

Recorded in specification 18.16 and 18.2, 18.9.

## Consequences

**Positive:**

- A macOS look gets round window corners, a shadow that does not catch clicks, and round menus.
- Haiku's looks and decorators are unchanged; the input shape of their frames is their footprint and content, which
  lets clicks through beside a tab as well.

**Negative:**

- Plugins built for interface version 9 are refused (L12) and must be rebuilt.
- How a window system applies the shape differs (an input region, or the visible region too); where it cuts the
  visible region, a shadow outside the input is not seen.
- On macOS, AppKit keeps a window's frame below the menu bar while it is dragged, and the frame includes a shadow
  above the title bar: the title bar stops that far below the menu bar (24 pt with the macOS look). Raising the limit
  with `constrainFrameRect:toScreen:` does not help, AppKit's drag does not ask it (desktop test, 2026-12-05); this
  is accepted.

**Neutral:**

- Menus have no shadow of their own here; ADR-115 adds it.
