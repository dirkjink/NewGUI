# Concept: proof of concept for a light that follows the mouse

**Status:** draft of 2026-12-30. Nothing is decided or implemented. The statements about the code are as of `a3a6c3a1`.

The mouse carries a lamp across the window. Raised controls such as buttons cast shadows away from it, so that they are
seen as raised. This document describes a proof of concept (POC): what it shows, how it is built without a change to
the core, what is measured, and what the result decides.

## Contents

1. [In short](#1-in-short)
2. [Questions to answer](#2-questions-to-answer)
3. [The model of the light](#3-the-model-of-the-light)
4. [How it is built](#4-how-it-is-built)
5. [Stages](#5-stages)
6. [Measurements](#6-measurements)
7. [Known limits](#7-known-limits)
8. [What the result decides](#8-what-the-result-decides)
9. [Open decisions](#9-open-decisions)

## 1. In short

- **One window in `ngui_showcase`, on a branch of its own.** It is not meant to be merged.
- **No change to the core, the looks or the interfaces.** Heights and shapes of the buttons are fixed values in the POC.
- **The light is a small view below the buttons** that moves with the mouse. Only its old and its new place are drawn
  again, not the whole window.
- **It answers two questions:** does it look convincing, and is it fast enough on the CPU?

## 2. Questions to answer

| | Question | Answered by |
|---|---|---|
| Q1 | Are the buttons seen as raised? | looking at it, stage 1 |
| Q2 | Is a bright edge on the side of the light needed as well? | comparing stages 1 and 2 |
| Q3 | Does it help or distract while working? | using the window for a while, with the light on and off |
| Q4 | What does a movement of the mouse cost? | [section 6](#6-measurements) |
| Q5 | Which values suit: height of the lamp, height of the buttons, radius, strength? | sliders in the window |

**Not part of the POC:** other controls than buttons, nested containers, support in the looks, following with a delay
(that needs `ngui::animation`, ADR-164), light across several windows.

## 3. The model of the light

The lamp hovers at height `H` above the point `L` of the mouse. A button has the height `h`. Its shadow on the
background is the outline of the button, enlarged as seen from `L`:

```text
p' = L + (p - L) * H / (H - h)        for every point p of the outline
```

A rounded rectangle stays a rounded rectangle, so the shadow needs only one multiplication per corner. An edge at the
distance `d` from the lamp moves outward by `d * h / (H - h)`. With `H` = 80 and `h` = 4 logical pixels:

| Distance of the edge from the lamp | 0 | 50 | 100 | 200 |
|---|---|---|---|---|
| The shadow reaches beyond the edge by | 0 | 2.6 | 5.3 | 10.5 |

- **The lamp beside a button:** the shadow falls on the far side. On the near side it stays hidden under the button.
- **The lamp above a button:** a narrow rim shows on all sides.
- **Soft edge:** a real lamp is not a point. With the radius `r`, the edge of the shadow is about `2 * r * h / (H - h)`
  wide, 2.1 pixels for `r` = 20.
- **Strength:** falls with the distance and is 0 at the radius `R` of the cone, for example with
  `(1 - (d / R)²)²`. Without that, one would see where the cone is cut off.

This is an approximation: buttons cast shadows on the background only, not on each other.

## 4. How it is built

### 4.1 The views

```text
LightPanel                     the container, without a layout
├── LightView                  first child, so it lies at the bottom; 2R × 2R, moves with the mouse
├── LitButton "Copy"           a widgets::Button
├── LitButton "Paste"
└── …
```

**`LightView`** asks for all mouse events with `set_event_mask(EventMask::pointer)`. For each movement it

1. moves its center to the mouse with `move_to()`, which marks its old and new place as damaged, and
2. calls `invalidate()`, since the shadows look different from the new place.

In `draw()` it draws the brightening of the background and then a shadow for each button within reach. The buttons are
drawn after it and cover the part of the shadow that lies under them.

This position solves three problems at once:

| Problem | Why it does not arise |
|---|---|
| A button cannot draw outside its frame | its shadow is drawn by another view |
| A view on top would catch the clicks | the mouse finds the topmost view first, and that is the button |
| Invalidating a container draws all of it again | only the `LightView` is invalidated |

### 4.2 The drawing

The operations of the canvas are enough:

- **Shadow:** some rounded rectangles of low opacity on top of each other, from the outer to the inner limit of the soft
  edge. The look `mac-liquid-glass` draws its shadows in a similar way.
- **Brightening:** a prepared image with transparency, since the canvas has no radial gradient.

Skia has a finished shadow of a lamp, `SkShadowUtils::DrawShadow()`. The POC does not use it, because it would need a
new operation of the canvas. It is a candidate for later.

### 4.3 The window

A new topic window of `ngui_showcase` (`light_window.cpp`) with

- about 20 buttons of different sizes, some close together and some alone,
- a switch for the light,
- sliders for `H`, `h`, `R`, `r` and the strength,
- the flat look at first, and a menu to choose another one.

## 5. Stages

| Stage | Content | Continue if |
|---|---|---|
| 1 | shadows and brightening | the buttons are seen as raised, or nearly so |
| 2 | bright edge: `LitButton` draws a line on the side of the lamp after the button itself; buttons that are in the cone, or were, are invalidated | – |
| 3 | measurements, screenshots and a short report | – |

If stage 1 does not convince with any setting, stage 2 is still worth trying, because the edge contributes much to the
impression. If that does not help either, the POC ends there.

## 6. Measurements

Measured is the time from a movement of the mouse until the frame is presented, on the headless platform with Skia on
the CPU, in the manner of `ngui_bench/ngui_bench/frame_bench.cpp`. Each case with the light off and on:

| Varied | Values |
|---|---|
| Scale | 1 and 2, window of 1200 × 800 logical pixels |
| Radius `R` | 150 and 250 |
| Buttons in the window | 20 and 100 |
| Movement per step | 5 pixels (the places overlap) and 300 (they hardly do) |

**Aim:** the median is at most 4 ms at scale 1 and 8 ms at scale 2. That leaves at least half of the 16.7 ms of a frame
at 60 Hz for the program. The figures are proposals.

Also to be observed on the desktop: whether a mouse with 1000 events per second leads to more frames than the display
can show. If so, the light should move once per frame at most.

## 7. Known limits

- **White backgrounds cannot become brighter.** There only the shadows show the light.
- **Shadows that overlap become too dark**, because each is drawn on its own. With one lamp, they would merge.
- **Without a mouse there is no light:** with the keyboard, on a touch screen, or when the mouse leaves the window.
  Buttons are then flat, so nothing important may depend on the shadow.
- **While a menu is open** the light stands still, since `set_event_mask()` gets no events then.
- **Looks with drawn 3D edges**, such as Be, already have light from the top left. The lamp contradicts it.
- **Clicks on the background** within the cone reach the `LightView` instead of the container. That does not matter
  here.
- **The heights are made up.** Only a look can know them in general.

## 8. What the result decides

| Result | Next step |
|---|---|
| Convincing and fast enough | an ADR for lighting in the core (below) |
| Convincing, but too slow on the CPU | the same, limited to the GPU, or a smaller radius |
| Pretty, but distracting | it stays an example, or is dropped |
| Not convincing | dropped; this document records why |

For the core, the parts would be divided like this. It is a sketch and not part of the POC:

| Part | Task |
|---|---|
| Window | knows the position of the lamp, invalidates what lies in the cone |
| Look | gives height and outline of a control, and draws the bright edge; without an answer a control is flat |
| Container | draws the shadows of its children before the children |
| Program | switches the light on, chooses radius and strength |
| `ngui::animation` | lets the lamp follow softly |

It would change the interface of the looks, and plugins would have to be rebuilt (L12). That step should be shared with
ADR-164.

## 9. Open decisions

1. **Should buttons cast a faint shadow without the lamp too?** Then they would look raised all the time, and the lamp
   would only move the shadow. The POC can try it with a fixed lamp far away. It costs nothing while nothing moves.
2. **What happens when the mouse leaves the window?** The light goes out (proposed), or stays where it was.
3. **Does the light respect the desktop's setting to reduce motion?** Proposed: yes, in the core. The POC has its own
   switch.
4. **Are the aims of section 6 right?**
