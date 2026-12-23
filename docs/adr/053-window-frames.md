# ADR-053: Window frames from Haiku's decorators

**Status:** Accepted  
**Date:** 2026-11-27  
**Last updated:** 2026-12-02  
**Deciders:** Maintainer  
**Related:** ADR-050 (the look the frame follows), ADR-051 (the same 1:1 porting method), ADR-072 (SDL3, whose hit
test moves the window), ADR-034 (CPU and GPU drawing), ADR-061 (modal windows the feels build on)

## Context

Without a module of its own, the host system draws window frames. A Be-style title tab, only as wide as the title,
needs client-side decorations (specification section 24, point 9). Specification 18.2 and 18.8 originally put
window frames outside the look. Haiku draws frames in the app_server with a decorator per look (`BeDecorator`,
`DefaultDecorator`, `FlatDecorator`). Not every window system can show a transparent area beside a narrow tab: under
X11 without a compositor the area showed black.

The sources record the host frame as the alternative, which stays the default and the fallback.

## Decision

**Haiku's decorators, per look, on request.** `Decorator` and `TabDecorator` are ported, simplified to the single
tab a window has here (no Stack & Tile, no outline resizing); `BeDecorator` (look `be`), `DefaultDecorator`
(`haiku`) and `FlatDecorator` (`flat`) are ported line by line; since ADR-153 they draw with the canvas instead of the
compatibility layer.

- **Opt-in:** `BApplication::SetWindowFrames(BWindowFrames::Look)` or `NGUI_WINDOW_FRAMES=look`; the default is
  `BWindowFrames::System`. A NewGUI frame is drawn only if the look has a decorator and the platform has transparent
  windows (`Platform::HasTransparentWindows()`: Wayland, Windows, macOS, X11 only with a compositor owning
  `_NET_WM_CM_S<n>`). Otherwise, and for looks without a decorator, the system frame stays. Since
  [ADR-106](106-window-frames-from-the-look.md) the look supplies its decorator through the public
  `WindowDecorator`, so a plugin can bring one.
- **The frame's look, chosen apart (2026-12-06):** `BApplication::SetWindowFrames(BWindowFrames::Look, id)` or
  `NGUI_WINDOW_FRAMES=look:id` takes the frames from the look `id` whatever look the controls are drawn in, as Haiku
  chooses its decorator apart from its control look; windows keep that frame through look changes. A look that is not
  registered, does not fit the backend or has no decorator leaves each window its own look's frame.
- **Coordinates stay the content's:** `Frame()`, `MoveTo()`, `ResizeTo()`, size limits and view coordinates are
  those of the content, as in Haiku; events are converted at the platform boundary.
- **One DisplayList:** frame and content are recorded together on a transparent background, so it works the same
  for CPU and GPU drawing.
- **SDL:** `SDL_WINDOW_TRANSPARENT` plus `SDL_SetWindowHitTest()`, which tells the window system which areas move or
  resize the window: "under Wayland it only works this way". The hit-test layout has its own lock.
- **Look switch:** on `kLookChanged` a window swaps its decorator; the content stays in place.

**Window looks and feels at run time.** `SetLook()` and `SetType()` work while a window exists; the getter is
`WindowLook()`, because `BWindow::Look()` is already the control look. `Document`, `Modal` and `Floating` looks are
drawn per look from Haiku's `TabDecorator` (the document resize knob through `Decorator::ContentCutout()`). With
system frames, `PlatformWindow::SetDecorated()` maps to `SDL_SetWindowBordered`, and `Floating` uses
`SDL_WINDOW_UTILITY` at creation. A window created without a NewGUI frame was never transparent and cannot become
so later, so it keeps the system frame. Feels follow Haiku's app_server: `FloatingApp` windows leave the screen
while the application is inactive (`IsHidden()` unchanged), `FloatingAll` is always on top, `ModalSubset` and
`FloatingSubset` work on subsets, `ModalAll` is `ModalApp` plus always on top.

## Consequences

**Positive:**

- The yellow BeOS tab and Haiku's frames, switching with the look.
- Where it cannot work, the operating system's frame remains, never a broken one.

**Negative:**

- Through SDL's hit test, Shift-sliding the tab and resizing with the secondary button are lost; both remain only
  where `BWindow` gets the clicks itself (headless).
- Transparent windows draw on the CPU for now, even when GPU drawing is wanted.
- The tab is as wide as its shaped (kerned) title. Until 2026-12-23 it had to be wider, because truncation went by
  single advances only (addendum of [ADR-042](042-text-stack.md)).
- `ModalAll` cannot block other programs; the utility flag cannot change after creation.

**Neutral:**

- An application counts as active until the platform first reports otherwise, so a palette-only application is
  not invisible.
- Recorded in PR #143, PR #144, PR #145, PR #157, PR #201, PR #207, PR #208, PR #209, specification section 24
  point 9 and the overview section 11.5.

## Addendum: Xwayland counts as composited (2026-12-23)

Under Xwayland the Wayland compositor blends every window, but GNOME's does not own `_NET_WM_CM_S<n>` there, so
`has_transparent_windows()` was false and the system frame stayed. SDL takes its X11 driver on such desktops where the
compositor lacks newer Wayland protocols, so this was the usual case on GNOME 46. An X server with the extension
`XWAYLAND` (Xwayland 23.1 and later) now counts as composited; on older ones the selection decides as before. An
Xwayland that runs as a window of its own (rootful) counts too, although nothing may blend its windows; it is rare and
`NGUI_WINDOW_FRAMES=system` helps there.
