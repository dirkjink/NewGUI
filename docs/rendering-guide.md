# Rendering guide: SDL3, Skia and Blend2D

Three third-party libraries take part when a NewGUI window appears on the screen. This guide explains which one does
what, how to choose between the renderers, and why SDL3 shows the pictures but does not draw them.

As of 2026-12-23 (commit `4a0bec65`, SDL 3.4.20).

## Contents

1. [In short](#1-in-short)
2. [Who does what](#2-who-does-what)
3. [The way of a frame](#3-the-way-of-a-frame)
4. [Skia or Blend2D](#4-skia-or-blend2d)
5. [CPU or GPU](#5-cpu-or-gpu)
6. [How SDL puts a CPU frame on the screen](#6-how-sdl-puts-a-cpu-frame-on-the-screen)
7. [Could SDL3 draw as well?](#7-could-sdl3-draw-as-well)
8. [Settings to try](#8-settings-to-try)
9. [Further reading](#9-further-reading)

## 1. In short

- **SDL3 opens the windows and shows the finished pictures. Skia or Blend2D draws them.**
- Use **Skia**, the default. Blend2D is the second renderer, which proves that renderers can be exchanged.
- Drawing on the **CPU** is the default and fast enough for usual windows up to 4K. Skia can draw on the **GPU** with
  `NGUI_RENDERER=gpu`.
- SDL3 has drawing functions of its own, but too few for a user interface. Drawing with them would mean writing a
  graphics library on top.
- On Linux and macOS, SDL already uses the GPU to **show** frames that were drawn on the CPU.

## 2. Who does what

| Library | Role in NewGUI | Library target | vcpkg feature |
|---|---|---|---|
| SDL3 | platform: windows, input, displays, the OpenGL context, putting pixels on the screen | `ngui::sdl3` | `sdl3` |
| Skia | renderer: turns a recorded frame into pixels, on the CPU or the GPU; also PDF | `ngui::skia` | `skia` |
| Blend2D | second renderer, on the CPU only | `ngui::blend2d` | `blend2d` |

The parts know each other only through interfaces:

- A view draws on a `gfx::Canvas`, which only records a `gfx::DisplayList`. No view knows the renderer.
- A renderer implements `gfx::extension::Backend`, which turns display lists into pixels.
- A platform implements `platform::extension::Platform`. Only the SDL platform includes SDL (ADR-072), and a CI job
  checks that.

## 3. The way of a frame

**On the CPU (default)**

```text
window thread   views draw            → DisplayList (recording only)
                Skia or Blend2D       → pixels, only where something changed
                PlatformWindow::present()  copies the changed areas into a buffer
main thread     show_frame()          copies them into SDL's window surface
                SDL                   puts the surface on the screen (section 6)
```

**On the GPU (opt-in, Skia only)**

```text
window thread   views draw            → DisplayList (recording only)
                PlatformWindow::present_list()  hands the list over
main thread     Skia                  draws the newest list with OpenGL
                SDL                   swaps the buffers
```

The main thread draws the GPU frames because SDL allows OpenGL only there. The
[threading model](threading-model.md#drawing-and-presenting) describes who waits for whom.

## 4. Skia or Blend2D

| | Skia | Blend2D |
|---|---|---|
| Purpose in NewGUI | target renderer, default | second renderer, proof that renderers can be exchanged |
| CPU | yes | yes, with code generated at run time |
| GPU | yes, OpenGL | no |
| Blending in linear light | yes | no |
| PDF and printing | yes | no |
| Drawing without antialiasing (`Paint::antialias = false`) | yes | no, always antialiased |
| Named instances of variable fonts | yes | no, draws the default instance |
| Clipping | any region | one rectangle; an operation is repeated for each rectangle of the region |
| Build | large, minutes from source | small |

Axis-parallel rectangles and lines come out pixel for pixel the same with both; curves and text differ slightly at
the edges. The test `CrossBackendTest` checks that.

**Speed.** Blend2D is faster than Skia with simple clips. From about ten clip rectangles on it is slower, because it
repeats the drawing. In usual windows almost every operation has a single clip rectangle (ADR-029).

**Which one?**

- A program for users: **Skia**.
- A test of an own look or view against a second renderer: **Blend2D** beside Skia.
- A program that must do without Skia and needs neither GPU, PDF nor linear blending: Blend2D is possible, although
  ADR-029 does not intend it for production.

A program registers what it links; the higher priority wins (Skia 100, Blend2D 50):

```cpp
(void)gfx::SkiaBackend::add_to_registry(gfx::BackendRegistry::get_default());
(void)gfx::Blend2DBackend::add_to_registry(gfx::BackendRegistry::get_default());
```

## 5. CPU or GPU

The CPU stays the default (ADR-034). Measured on the CI machine with Skia:

| Window | Small change | Everything redrawn |
|---|---|---|
| 1920 × 1080 | under 0.6 ms | 5 ms |
| 3840 × 2160 | about 2 ms | 13–18 ms |

Small changes are cheap because only the damaged areas are drawn. A picture that changes completely all the time, such
as an animation over a whole 4K window, takes most of the 16.7 ms that a frame has at 60 Hz. That is where the GPU
helps.

What to know about the GPU path:

- It depends on the OpenGL driver, and CI tests it only with a software driver.
- It redraws the whole window for every frame, not only the damaged areas.
- Pop-up windows and transparent windows are always drawn on the CPU.
- If no GPU window can be made, the platform warns once and uses the CPU.

Blending in linear light (`NGUI_BLENDING=linear`) costs about eight times as much on the CPU, over 100 ms for a whole
4K frame.

## 6. How SDL puts a CPU frame on the screen

NewGUI asks SDL for the window's surface (`SDL_GetWindowSurface()`), copies the changed areas into it and calls
`SDL_UpdateWindowSurfaceRects()`. What happens then differs by system. This comes from the source of SDL 3.4.20
(`src/video/SDL_video.c`) and may change with another version:

| System | What SDL does |
|---|---|
| Wayland, macOS | always uploads the surface into a texture and shows it with `SDL_Renderer`; SDL has no other way there |
| X11 | the same; directly through X11 if no renderer can be made, and under WSL |
| Windows | copies with GDI, which a comment in SDL calls "way faster" than Direct3D textures, with a note asking whether that still holds |

So "drawn on the CPU" does not mean that the GPU is idle: it often shows the picture.

## 7. Could SDL3 draw as well?

SDL3 has two interfaces for drawing. Neither offers what NewGUI needs from a backend, whatever the look, so neither can
take the place of Skia or Blend2D here. A program that only draws rectangles and textures may well do with
`SDL_Renderer`.

| Interface | Offers | Missing for NewGUI |
|---|---|---|
| `SDL_Renderer` | points, lines, filled rectangles, textures, triangles with color, clipping to a rectangle | antialiased shapes, paths and curves, rounded rectangles, gradients with stops, text by glyphs, PDF |
| `SDL_GPU` | access to Vulkan, Metal and Direct3D 12 | every drawing function; shaders are the program's own, in a format per system |

There are three ways to use them.

### Way 1: a backend on `SDL_Renderer`

NewGUI would have to turn everything that is missing into triangles, antialiasing included, and keep its own store of
drawn glyphs. That is a small graphics library, probably with a lower quality than Skia's. ADR-028 rejected Dear ImGui
as a renderer for the same reason.

### Way 2: a backend on `SDL_GPU`

Good quality and speed are possible, but it is more work still, with shaders for each system. Whoever wants Vulkan,
Metal or Direct3D instead of OpenGL gets there sooner with Skia, which supports all three. NewGUI does not build
them in today (ADR-034).

### Way 3: only show the frames with an own `SDL_Renderer`

Skia or Blend2D would draw as today, and NewGUI would upload the pixels into a texture itself. On Linux and macOS SDL
already does that (section 6), so only this would be gained:

- **One copy less**, the one in `show_frame()`. A copy of a whole frame took about 0.3 ms at 1920 × 1080 and 1.7 ms at
  3840 × 2160 on a desktop computer that was busy at the time, so take it as an order of magnitude. For a small change
  it is close to nothing.
- **Smaller uploads.** SDL uploads one strip over the full width of the window that contains all changes.
- **Control** over VSync, and over what a window shows while it is being resized.

The price:

- a fallback for systems without a renderer,
- rebuilding the textures when the system discards them,
- tests with transparent windows, pop-ups and resizing, where the desktops differ most,
- possibly slower output on Windows, where SDL avoids textures on purpose.

### Assessment

None of the three ways is worth it at present. Drawing takes most of the time, not showing: at most 1 to 2 ms can be
saved out of 13 to 18 ms, and only when a whole 4K window is redrawn. The question is worth asking again if

- measurements show that presenting, not drawing, limits a program,
- a target system must do without Skia **and** without Blend2D, or
- the workarounds for SDL's window surface in `show_frame()` keep growing.

This is an assessment, not a decision record; no ADR covers it.

## 8. Settings to try

All of them work without rebuilding, if the program contains the libraries:

| Variable | Values | Effect |
|---|---|---|
| `NGUI_BACKEND` | `skia`, `blend2d` | the renderer |
| `NGUI_RENDERER` | `cpu`, `gpu` | where Skia draws |
| `NGUI_BLENDING` | `encoded`, `linear` | how colors mix; `linear` with Skia only |
| `SDL_FRAMEBUFFER_ACCELERATION` | `0`, `1` | SDL's own: whether it shows CPU frames as a texture |

`SDL_FRAMEBUFFER_ACCELERATION=1` tries the texture on Windows, `=0` avoids it on X11. **Do not set it to `0` under
Wayland or on macOS:** SDL has no other way there, and windows would stay empty.

For example, the demo with Blend2D, and with Skia on the GPU:

```bash
NGUI_BACKEND=blend2d ./ngui-demo
NGUI_RENDERER=gpu ./ngui-demo
```

## 9. Further reading

- [Canvas layer specification](canvas-core-profile-specification.md): what a renderer has to draw, and how exactly
- [Feature toggles](feature-toggles.md): all build options and environment variables
- [Threading model](threading-model.md): the threads behind section 3
- [CPU path performance](benchmarks/cpu-path.md): the measurements of the last run on `main`
- [ADR-028](adr/028-skia-target-backend.md) (Skia), [ADR-029](adr/029-blend2d-second-backend.md) (Blend2D),
  [ADR-033](adr/033-blending.md) (blending), [ADR-034](adr/034-cpu-default-gpu-opt-in.md) (CPU and GPU),
  [ADR-072](adr/072-sdl3-platform.md) (SDL3)
