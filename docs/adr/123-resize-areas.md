# ADR-123: Resizing at the edges of a look's frame

**Status:** Accepted  
**Date:** 2026-12-04  
**Last updated:** 2026-12-05  
**Deciders:** Maintainer  
**Related:** ADR-106 (frames drawn by NewGUI), ADR-114 (round corners and shadows of frames)

## Context

A frame NewGUI draws (`WindowDecorator`) resizes the window at its right bottom corner (`ResizeRect()`). Its other
parts move the window: the window tells the window system so (`WindowFrameHit::Move`), and NewGUI moves it itself
where the window system does not. Like Haiku, a border resizes only with the secondary button.

macOS's windows resize at every edge and corner with the primary button, from a margin slightly outside the window.
SDL's hit test does not resize under macOS, it only moves; there, a drag at the edge of the macOS look's window moved
it (the look's desktop test, 2026-12-04).

## Decision

**A frame may name where the primary button resizes, by which border or corner.**

```cpp
class WindowDecorator {                                                  // interface version 16
    struct ResizeArea { gfx::Rect rect; Region region; };
    virtual std::vector<ResizeArea> ResizeAreas() const;                 // none
};
```

- **Window system:** the window adds the areas to the frame's layout as areas that resize at that side or corner,
  before the frame's parts that move; under Wayland and Windows the window system resizes there.
- **NewGUI:** a press with the primary button in an area starts the resizing NewGUI does for the secondary button on
  a border (Haiku's), by the area's border or corner: at a left or top one the window's origin moves with it. It does
  so where the window system passes the press on (SDL under macOS).
- **Footprint:** the areas belong to the frame's footprint, so that the window gets the mouse there, also out in a
  shadow.
- A window that is not resizable has no such areas.

Recorded in specification 18.9.

## Consequences

**Positive:**

- A macOS look's window resizes at every edge, also under macOS, where SDL does not.
- Haiku's frames are unchanged: they name no areas.

**Negative:**

- Plugins built for interface version 15 are refused (L12) and must be rebuilt.

**Neutral:**

- Since 2026-12-05 the window shows the resize cursor of the border or corner over the areas and `ResizeRect()`,
  before the cursor of the view under the mouse; under macOS, where SDL resizes nothing, no other one appeared (the
  macOS look's desktop test).
