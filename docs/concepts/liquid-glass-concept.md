# Concept: glass surfaces (Liquid Glass)

**Status:** draft of 2026-12-30. Nothing is decided or implemented. The statements about the code are as of `fd9d36c2`.

Since macOS 26, bars, menus and some controls of macOS look like glass: what lies behind them shows through, blurred and
bent at the edges. This document describes what NewGUI has of that today, what is missing, how it could be added, what
it costs, and what has to be decided.

## Contents

1. [In short](#1-in-short)
2. [What the effect consists of](#2-what-the-effect-consists-of)
3. [Today](#3-today)
4. [What lies behind the glass](#4-what-lies-behind-the-glass)
5. [Options](#5-options)
6. [The proposal](#6-the-proposal)
7. [Points that need care](#7-points-that-need-care)
8. [Measurements](#8-measurements)
9. [Steps](#9-steps)
10. [Open decisions](#10-open-decisions)

## 1. In short

- **Glass over the window's own content is feasible** on every system, with one new operation of the canvas. Skia, in
  the version NewGUI already builds, has what it needs.
- **Glass over the desktop and other programs' windows** is possible only where the window system draws it. NewGUI has
  that for menus on macOS (ADR-128).
- **It needs the GPU.** Blur and refraction of a side panel take 0.3 ms there, but 14 ms on the CPU, and 59 ms at
  scale 2 ([section 8](#8-measurements)). The CPU is NewGUI's default (ADR-034), so a look must also have a form
  without glass.
- **Recommendation:** a trial with one bar over a scrolling list, on the GPU only. It decides whether the rest is worth
  it.

## 2. What the effect consists of

| Part | What one sees | What it needs |
|---|---|---|
| Blur | shapes behind the glass become soft patches of color | reading the pixels already drawn |
| Tint | the glass is lighter or darker than what is behind it | a color with opacity, possible today |
| Refraction | near the edge, what is behind is displaced as by a lens | reading the pixels at another place, per pixel |
| Highlight | a bright line along the edge, stronger towards the light | the distance to the edge, per pixel |
| Movement | surfaces give way when pressed, slide, and flow into each other | values over time (ADR-164), a shape made of several |

Apple does not publish how it calculates the effect. A copy can come close by measuring, as with the other looks, but
will not be identical.

## 3. Today

- **Menus on macOS** lie on the system's own glass. `Platform::has_materials()` and `PlatformWindow::set_materials()`
  place an `NSGlassEffectView` behind the transparent pop-up window, and the look lays its `material_tint()` over it
  (specification 18.20, ADR-128). macOS does all the calculation.
- **The look `mac-liquid-glass`** (NewGUI-Commercial-Looks) has the measured shapes and colors. Its menus are opaque on
  other systems.
- **The canvas cannot read what it has drawn.** It has no blur either: the look draws soft shadows as rings of falling
  opacity.
- **A flag for blur existed** in `Caps` and was removed on 2026-12-22, because no backend ever reported it (ADR-026).

## 4. What lies behind the glass

This decides what is possible:

| Behind the glass | Who has the pixels | Possible |
|---|---|---|
| content of the same window | NewGUI | everywhere, with the operation of section 6 |
| the window under a menu or another pop-up | NewGUI, but in another surface | not with this operation: a pop-up is a window of its own |
| the desktop, other programs | the window system only | where the window system offers it |

For the last row, macOS is done. As far as known, Windows and KDE Plasma offer programs a blur behind a window but no
refraction, and GNOME offers nothing comparable. **This has not been checked** and is not part of this concept.

## 5. Options

| | A: one operation for glass | B: general filters and shaders | C: native views of the system |
|---|---|---|---|
| Idea | `Canvas::draw_backdrop()` with a few parameters | the canvas takes any filter or shader source | materials as for menus, also inside a window |
| Systems | all | all | macOS only |
| Looks can | choose the parameters | invent effects | choose a tint |
| Backends | each implements one effect, or reports that it has none | tied to Skia's shader language | not involved |
| Tests | pictures, as for every operation | the same | can only check that it is asked for |
| Main drawback | another effect needs another operation | breaks the isolation of the backends (ADR-026) | needs transparent holes in an opaque window, which the canvas cannot draw (ADR-128) |

**A is recommended.** B would make every look that uses it dependent on Skia. C stays what it is: the right way for
menus on macOS.

## 6. The proposal

### 6.1 The operation

The names are a sketch:

```cpp
struct Backdrop {
  float blur = 0;          // standard deviation, in logical pixels
  float refraction = 0;    // the largest displacement at the edge
  float edge = 0;          // width of the zone that bends and shines
  float highlight = 0;     // 0 to 1
  Color tint;              // laid over the result
};

void Canvas::draw_backdrop(const RRect& shape, const Backdrop& backdrop);
```

It replaces the pixels inside `shape` by what has been drawn there **so far**, blurred, displaced and tinted. What is
drawn afterwards, such as the label of a bar, lies on the glass and stays sharp.

In Skia this is a `saveLayer()` with a backdrop filter, made of `SkImageFilters::Blur` and
`SkImageFilters::RuntimeShader`. The trial of section 8 did exactly that in about 20 lines of shader code.

### 6.2 Who does what

| Part | Task |
|---|---|
| Canvas | records the operation in the `DisplayList` |
| Backend | draws it, or skips it: unknown operations are skipped already |
| `Caps` | says whether this surface can draw it; a look asks before it uses it |
| Look | chooses the parameters, and draws an opaque surface where there is no glass |
| View | lies above the content; draws no opaque background of its own |

Views need no new order of drawing: `View::record_tree()` draws a view's children one after the other, so a later child
finds the pixels of the earlier ones.

### 6.3 Without glass

A look must be complete without it. It draws the same shape in an opaque color when

- the backend has no glass (Blend2D, the PDF export),
- the window is drawn on the CPU,
- the user has asked the system for less transparency, or
- the program has switched it off.

This is the same rule as for animations (ADR-164): off as soon as one of them says so.

## 7. Points that need care

- **The damaged area.** On the CPU, a window redraws only what has changed and keeps the other pixels. Those already
  contain the glass. If only a part of the glass were redrawn, it would blur its own result, and the picture would
  depend on the order of the changes. So a change under the glass, or within its reach, must redraw the whole glass and
  its surroundings (about three times `blur`, plus `refraction`). The GPU path redraws the whole window anyway and does
  not have the problem.
- **`Caps` belong to the backend, not to the surface.** Skia would have glass on the GPU but should not offer it on the
  CPU, and pop-ups are always drawn on the CPU. The answer has to depend on the surface.
- **Overlapping views.** The layout lint of the test kit reports overlapping siblings (specification 20.6). Glass needs
  them, so such a view has to be exempted, which the lint already allows.
- **Content under a bar.** A list has to reach under the bar, yet its first row must be visible at the start.
  `ScrollView` has no such inset today.
- **Readability.** Text on glass must be readable over any content. If the tint alone has to guarantee the contrast of
  4.5:1 that WCAG 2 asks for, a white tint under black text needs at least 46 % opacity and a black tint under white
  text 54 %. Those are the worst cases, black and white behind the glass. Blur lowers the need in practice but
  guarantees nothing.
- **Movement.** Surfaces that spring need values beyond 0 to 1, which `look::Motion` does not promise. Surfaces that
  flow into each other need an operation with several shapes, drawn by their common container. Both come after the
  static glass.
- **Remote pictures.** Scrolling under glass changes more pixels per frame, which matters for the
  [browser platform](browser-platform-concept.md).
- **Interface version.** A new field or method for looks raises the version of the look interface, and plugins must be
  rebuilt (L12). It should share that step with the changes of ADR-164.

## 8. Measurements

A program outside the repository drew colored bars and laid glass over them, with the Skia of the `tidy` build
(milestone 148) on an AMD Ryzen AI 9 HX PRO 370 with Radeon 890M. Blur 8, refraction 12 and edge 14 logical pixels.
Median of 40 frames, in milliseconds, for the glass alone:

| Glass (logical pixels) | Scale | CPU, blur | CPU, blur and refraction | GPU, blur | GPU, blur and refraction |
|---|---|---|---|---|---|
| bar, 1200 × 52 | 1 | 1.5 | 5.7 | 0.20 | 0.25 |
| bar, 1200 × 52 | 2 | 6.1 | 22.7 | 0.29 | 0.34 |
| panel, 260 × 700 | 1 | 3.1 | 14.4 | 0.25 | 0.28 |
| panel, 260 × 700 | 2 | 12.9 | 59.0 | 0.43 | 0.34 |
| knob, 40 × 26 | 2 | 0.1 | 0.4 | 0.16 | 0.17 |

A frame at 60 Hz has 16.7 ms.

- **On the GPU, the size hardly matters** in this range.
- **On the CPU, refraction costs three to four times as much as blur.** Blur alone would be affordable for a bar at
  scale 1. Small controls would be affordable even with refraction.
- **Limits:** one machine, one driver, one simple scene, and nothing of NewGUI's own work. Differences of about 0.1 ms
  on the GPU are noise. An older or weaker GPU was not measured, nor macOS or Windows.
- **The picture:** blur, tint and rounded corners were as expected. Refraction could hardly be seen with this much blur,
  so its parameters need tuning against the original.

## 9. Steps

Each step can be the last one.

| Step | Content | Result |
|---|---|---|
| 1 | Trial on a branch: `draw_backdrop()` in Skia, one bar over a scrolling list, GPU only, blur and tint | the real cost, and whether it looks right |
| 2 | Refraction and highlight, compared with pictures from a Mac | how close it comes to the original |
| 3 | ADR; the operation, `Caps` per surface, damaged areas, specification, tests | glass for programs and looks |
| 4 | `ScrollView` with an inset; bars in `mac-liquid-glass` with their opaque form | the look uses it |
| 5 | Movement, after `ngui::animation` exists | surfaces that spring and merge |

Tests can draw the glass on the CPU, where the time does not matter, and compare pictures as for every other operation.
The operation should therefore work on the CPU, even if windows do not offer it there.

Steps 1 and 2 change nothing for programs. They should come before an ADR, because the decision depends on their result.

## 10. Open decisions

1. **Is glass wanted while the GPU is opt-in?** By default nobody would see it. Alternatives: a program that wants glass
   asks for the GPU, or the default is reconsidered (ADR-034).
2. **What does the CPU offer?** Nothing (recommended), blur for small surfaces only, or everything at the program's own
   risk.
3. **Which parts are glass?** Only bars and panels, or controls such as the knob of a slider too.
4. **Who may use it?** Only looks, or programs in their own views as well.
5. **Is the operation part of the core or of the extended profile?** Extended is recommended, since Blend2D would not
   have it.
6. **How is "less transparency" of the desktop read?** NewGUI does not read it today. macOS and Windows have such a
   setting; what Linux desktops offer has to be found out.
