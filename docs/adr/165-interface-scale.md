# ADR-165: The interface scale and the desktop's coordinates

**Status:** Accepted  
**Date:** 2026-12-31  
**Deciders:** Maintainer  
**Related:** ADR-031 (the scale factor of a surface, which this uses), ADR-072 (the SDL3 platform, where the
coordinates are converted), ADR-087 (the headless platform, which knows the scale too), ADR-007 (content sizes are
never negative)

## Context

Under Windows a program of NewGUI is tiny on a screen of high resolution: it ignores the scaling the user set for the
display. NewGUI computes in logical pixels and draws at the scale of the window (ADR-031), but `SdlPlatform` took that
scale from `SDL_GetWindowPixelDensity()`. This is the ratio of a window's pixels to SDL's window units, not the size
the user wants things to have:

| Window system, user's scaling 200 % | SDL's window unit | Pixel density | Content scale of the display |
|-------------------------------------|-------------------|---------------|------------------------------|
| macOS, Wayland                      | a logical pixel   | 2             | 1                            |
| Windows, X11                        | a device pixel    | 1             | 2                            |

Under Windows and X11 the scaling is only in SDL's content scale, which NewGUI did not use. SDL declares the program as
aware of the DPI of each monitor, so Windows does not enlarge it either.

A user may also want the interface larger or smaller than the system's setting, or have none that helps.

Two questions follow:

1. Where the larger size comes from: larger fonts, as in Haiku, or a larger scale of the whole window.
2. What a position on the desktop means when the screens have different scales. Dividing the desktop's coordinates by
   the scale of the screen makes neighboring screens overlap: with a screen of 3840 pixels at 200 % at the left and one
   at 100 % that begins at 3840, everything is well, but with their order swapped the screen of 200 % that begins at
   1920 would move to 960, into the other one.

## Decision

### The scale of the whole window

NewGUI scales the whole window, not the fonts: borders, icons and fixed distances grow with the text, no control
has to know of it, and text and icons are drawn at the final resolution. The **interface scale** of a window is

```text
interface scale = system's scale × user's scale
system's scale  = SDL_GetWindowDisplayScale() / SDL_GetWindowPixelDensity()
drawing scale   = pixel density × interface scale        (PlatformWindow::scale())
```

The system's scale is 1 under macOS and Wayland, where SDL's units are logical pixels already.

### The conversion lies in the platform

`SdlPlatform` converts at the border to SDL; above it, everything stays in logical pixels
(`platform/sdl3/private/interface_scale.hpp` holds the arithmetic as pure functions).

- **Sizes** are rounded to SDL's nearest unit, by the rule a backend rounds a surface by, so that both have the same
  pixels. A size SDL tells is the one the window asked for (or its smallest or largest size) if that rounds to the same
  units, else the units divided by the scale. A window thus never hears that it is a fifth of a pixel smaller than it
  asked, which would shorten a label with "…", and no size drifts by being converted back and forth. The position of a
  window follows the same rule.
- **Positions in a window** (mouse, drops, the input method's area, the frame's hit test, the input shape) are divided
  or multiplied by the interface scale.
- **Positions on the desktop** keep the origin of the screen in the desktop, as Qt does; only the distance from it is
  divided by the system's scale of that screen. The user's scale is the same for all screens and divides the whole:

  ```text
  logical = (origin + (position − origin) / system's scale) / user's scale
  ```

  Screens never overlap as long as no system's scale is below 1; there are gaps between them instead. The screen of a
  window is the one that holds its center, or the nearest one.
- **Popups** are placed relative to their window and use its scale, also where they reach into another screen.

### When the scale changes

The window gets `msg_window_resized` with the new `"be:scale"`, as for a change of the density before, and a
`msg_window_moved`, since its logical position changes too. A window that the user cannot resize keeps its logical
size, and so does one that the program moves to another screen; SDL keeps their pixels. For other windows the window
system decides: Windows scales a window that is dragged to another screen itself.

### The user's scale

`Application::set_ui_scale(float)` and `Application::ui_scale()`, or the environment variable `NGUI_UI_SCALE`, set the
user's scale from 0.5 to 4, 1 by default. It belongs to the process like the blending and applies at once: every
window keeps its logical size and so grows or shrinks on the screen, at most to the screen's usable area; a maximized
or full-screen window keeps its place and shows more or less. The name is not "zoom", which is `Window::zoom()`,
Haiku's word for maximizing. `Platform::set_ui_scale()` passes it to the platform; by default a platform ignores it.

NewGUI binds no keys to it; a program that wants Ctrl and plus adds the shortcut itself.

## Consequences

**Positive:**

- Programs have the size the user set, under Windows and X11, without a change to them.
- Text, icons and lines stay sharp at every scale.
- Every platform-independent part, with its tests and snapshots, is unchanged.

**Negative:**

- Programs become larger on the screen under Windows and X11 with a scaling above 100 %: who worked around the old
  behavior with larger windows or fonts has to take that back.
- The size and position a user gives a window may have fractions (1067 pixels at 150 % are 711.33).
- Lines of one logical pixel are one or two device pixels wide at 150 %, depending on where they lie (ADR-031).
- There are gaps between screens in logical coordinates: a position in a gap belongs to the nearest screen.
- A window whose center crosses to a screen of another scale jumps in logical coordinates.

**Neutral:**

- A cursor image keeps its pixels: a program chooses the scale with `Cursor::from_svg()`.
- X11 has one scale for all screens, as its desktops set it (`Xft.dpi`).
- Under XWayland the scale is what the compositor tells X11 programs; where it enlarges them itself, it tells 1.
