# ADR-106: Window frames supplied by the look

**Status:** Accepted  
**Date:** 2026-12-02  
**Deciders:** Maintainer  
**Related:** ADR-053 (Haiku's decorators, which this opens to other looks), ADR-052 (look plugins, which can now bring
a frame), ADR-050 (the ControlLook interface the factory joins), ADR-011 (the compatibility layer the public
interface keeps out)

## Context

[ADR-053](053-window-frames.md) lets NewGUI draw window frames with Haiku's decorators. The decorator class lived in
`src/decor` (namespace `ngui::detail`), was built on the compatibility layer (`compat::BRect`, `CompatView`), and
`MakeDecorator()` chose it by the look's id among `be`, `haiku` and `flat`. Every other look, plugins included,
kept the window system's frame.

A macOS look (Liquid Glass), developed in a repository of its own on NewGUI as a submodule, needs its own frame: a
title bar over the whole width, three buttons at its left (close, minimize, zoom) whose symbols show only under
the mouse, the title in the middle. Three things stood in the way:

1. No public interface: a project outside NewGUI cannot derive from a class in `src/`.
2. The choice by id: a look could not supply a frame.
3. Haiku's model: a tab with two buttons (close, zoom), no minimize button, no notion of the part under the mouse.

The options were a virtual method on `ControlLook` (a new interface version for plugins, L8 and L12) or an
optional extra C function a plugin exports beside the three of ADR-052. A frame belongs to a look as its controls
do, and a look linked into an application has no C functions to export, so the virtual method serves both ways
of delivering a look.

## Decision

**The look supplies the frame through a public interface.**

```cpp
class WindowDecorator {               // <ngui/WindowDecorator.h>
public:
    enum class Region : uint8_t { None, TitleBar, CloseButton, ZoomButton, MinimizeButton, /* borders, corners */ };
    // the window's state: kept by the base class, each change reported once to StateChanged()
    void SetWindowLook(BWindowLook);  void SetFlags(BWindowFlags);  void SetTitle(std::string_view);
    void SetFocus(bool);  void SetContentSize(gfx::Size);  void SetPressed(Region, bool);  void SetHover(Region);
    // the frame, in content coordinates, half-open
    virtual gfx::Rect Bounds() const = 0;  virtual std::vector<gfx::Rect> Footprint() const = 0;
    virtual Region RegionAt(gfx::Point) const = 0;  virtual gfx::Rect ButtonRect(Region) const = 0;
    virtual gfx::Rect TitleBarRect() const = 0;  virtual void Draw(DrawContext&) = 0;
protected:
    virtual void StateChanged(Change) = 0;
};

class ControlLook {                   // interface version 3
    virtual std::unique_ptr<WindowDecorator> CreateWindowDecorator(const TextSystem&) const;  // nullptr by default
};
```

- **The base class keeps the window's state** (look, flags, title, focus, content size, pressed button, hover) and
  calls `StateChanged()` once per real change; a decorator lays itself out there. Haiku's ported decorator derives
  from it and copies the state into its own fields as Haiku's setters did, so its drawing code is unchanged.
- **Haiku's looks** override `CreateWindowDecorator()` in `PortedLook` with the decorator of their id; the choice
  by id is now theirs, not the window's.
- **Minimize button:** `Region::MinimizeButton`, `BWindowFlag::NotMinimizable` (Haiku's `B_NOT_MINIMIZABLE`: no
  button, `Minimize()` still works), and a click that minimizes. The window tells the window system every button
  `ButtonRect()` gives as an area whose clicks it gets.
- **Hover:** on every mouse move the window sets the part of the frame under the mouse, `Region::None` when the
  mouse leaves the window (`be:exited`), and draws the frame anew when it changed.
- **Lifetime:** the window keeps the look that made its frame (`fDecoratorLook`, declared before the frame so that
  it is destroyed after it) until the frame is gone, also across a look switch, since a plugin's frame runs the
  plugin's code (specification L14).
- **Geometry the window derives** from `Bounds()`: the content's place in the window, the zoom area and the border
  width of `GetDecoratorSettings()`; the tab's sliding stays an optional virtual (`SetTabLocation()`).

Recorded in specification 18.9 (rules L13 and L14), 18.2, 18.6, 18.8 and section 24 point 9.

## Consequences

**Positive:**

- A look outside NewGUI, linked in or loaded as a plugin, brings its own window frame, drawn on the Canvas without
  the compatibility layer.
- Frames can show what is under the mouse and offer a minimize button; Haiku's frames stay as they were (all
  existing tests unchanged).
- `BWindow` no longer knows the looks' ids.

**Negative:**

- Plugins built for interface version 2 are refused (L12) and must be rebuilt.
- The window draws its frame anew whenever the mouse crosses from one part of the frame to another, also for
  frames that do not change under the mouse.
- Rounded window corners and a shadow beyond the frame are not covered: the content cutout is a rectangle, and
  clicks on a transparent margin would not pass to the windows below (input regions of the platform layer).

**Neutral:**

- `WindowDecorator` belongs to the window's thread and may hold mutable state, unlike a look (L4, L13).
- The public header includes `<ngui/Window.h>` for `BWindowLook` and `BWindowFlags`.
- Implemented in PR #274.
