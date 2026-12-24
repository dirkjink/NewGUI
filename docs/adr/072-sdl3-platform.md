# ADR-072: SDL3 as platform layer with native additions

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-073 (native restacking), ADR-074 (windows without an app_server), ADR-075 (runtime-loaded libraries),
ADR-078 (drag and drop), ADR-087 (the headless platform beside it), ADR-120 (SDL hidden from applications)

## Context

Haiku's Interface Kit talks to its own app_server. NewGUI runs on Linux (X11 and Wayland), Windows and macOS, each
with its own way to open windows, report keys, compose text, manage the clipboard and report displays. The toolkit
needs one layer that turns system events into messages for the windows and window requests into system calls, so
that no control has to know the operating system.

The canvas specification (section 12) leaves `NativeWindow` to a platform abstraction outside its scope and names
"SDL3, GLFW or native handles" as possibilities. The sources record no comparison of these options; the scope
estimate of 2026-11-22 (`toolkit-gesamtumfang.md`, section 2) states the choice of SDL3 as an assumption.

## Decision

The platform layer is built on **SDL3**, used only inside that layer, with native code added where SDL falls short.

- **Interface** (`ngui/platform/Platform.h`, PR #32): `Platform` and `PlatformWindow`. `CreatePlatformWindow()`
  (`CreateWindow()` until ADR-129), `Displays()`, the window methods and `Wake()` may be called from any thread;
  `ProcessEvents()` and `WaitForEvents()` run on the main thread. Events reach the window's target as `BMessage`s with
  Haiku's command codes and field names (`AppDefs.h`).
- **Main loop:** `ProcessEvents()` → next message without waiting → otherwise `WaitForEvents()`. A waker on the
  application's queue calls `Wake()`, so neither the platform nor the queue starves and a message arriving between
  check and wait is not lost.
- **SDL implementation** (`SdlPlatform`, library `ngui_sdl3`, vcpkg feature `sdl3`, PR #33): SDL video is initialised
  on the main thread; calls from other threads are forwarded there (`CreatePlatformWindow`/`Displays` wait for their
  result). `WaitForEvents()` is `SDL_WaitEvent`; `Wake()` pushes one registered user event, coalescing repeated
  wake-ups. `Present()` copies dirty regions into a buffer that the main thread transfers into SDL's window surface.
  No SDL header appears in a public header; only `src/platform/sdl3/` and `tests/sdl3/` include SDL, and only
  `ngui_sdl3_exposed` links it, `PRIVATE`. The CI job `sdl-boundary` enforces both. On Linux `ngui::sdl3` also hides
  SDL's symbols from the application (ADR-120). SDL is built without default features (on Linux with `x11`, `wayland`
  and later `dbus`).
- **Selection** (PR #92): `BApplication::UsePlatform()` by name or by `PlatformRegistry`; `SdlPlatform::Register()`
  adds `"sdl3"`, `NGUI_PLATFORM` overrides, and `"headless"` is only chosen by name (ADR-087).
- **Native additions** where SDL does not reach (overview 14.2): drag and drop (OLE, NSPasteboard, XDND),
  notifications, screen readers, the macOS menu bar, window z-order, the accent colour and the system fonts. Each has
  its own ADR.

## Consequences

**Positive:**

- One implementation serves X11, Wayland, Windows and macOS on Apple Silicon; SDL supplies events, input methods,
  displays with pixel density, cursors, the clipboard, the OpenGL context, file dialogs and drops.
- The event translation is a pure function and is tested without a window system; platform tests run on SDL's
  offscreen driver.

**Negative:**

- Where SDL is not enough, NewGUI hooks into SDL's own windows (replacing SDL's OLE drop target, replacing a method
  of SDL's Cocoa window class, an X11 event hook). These hooks depend on SDL internals.
- What SDL owns exclusively limits NewGUI: under Wayland SDL holds the only data device, so drag and drop stays
  limited (ADR-078); SDL may recreate a window for its surface (ADR-074).
- On Linux the build needs the window system's development headers.
- On Windows and, for now, macOS the boundary holds at compile time only: `libSDL3.a` is still on an application's
  link line, so an application that finds SDL's headers itself can call into NewGUI's SDL. Linux hides SDL
  (ADR-120).

**Neutral:**

- The effort estimate removed on 2026-11-30 (`toolkit-gesamtumfang.md`) named "fixed version 3.2.x"; the manifest
  uses SDL 3.4.20 (overview 24.2). Spec section 12 listed GLFW as a possibility until PR #271 (2026-12-02).
- Recorded in `toolkit-gesamtumfang.md` sections 2 and 7, overview sections 14 and 24.2, PR #32, PR #33 and PR #92.
  The `sdl-boundary` job was added on 2026-12-04.

## Addendum: late mouse moves are dropped (2026-12-23)

A window takes its events from a queue without a limit. Slow drawing is no problem, since the frames are combined: with
1,000 moves a second and 200 ms for each frame, 200 messages waited at most. A slow `mouse_moved()` is one: at 5 ms for
each move, 2,413 messages waited after 3 s, and the window lagged by 12 s.

As Haiku's `BView` does by default, a looper drops a mouse move that waited longer than 20 ms if the next message is a
newer one. Presses, releases and every other message keep their place and see the move right before them. A move that
leaves the window is never dropped. In the same measurement at most 29 messages wait. A window that keeps up still gets
every move.

Only the moves of SDL may be dropped. Those of the test kit and of a replay always arrive, so that both stay
reproducible. There is no counterpart to Haiku's `B_FULL_POINTER_HISTORY`, because no program needs it so far.

## Addendum: the check searches for the name (2026-12-24)

The check of the CMake files read the arguments of `target_link_libraries()` and missed a target passed through a
variable or a property. Now it searches every CMake file for `SDL3::` and `find_package(SDL3)`, and lists the three
files that may contain them (`.github/scripts/check-sdl-boundary.py`).
