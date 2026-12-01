# ADR-074: Windows and input without an app_server

**Status:** Accepted  
**Date:** 2026-11-29  
**Deciders:** Maintainer  
**Related:** ADR-072 (the SDL platform), ADR-073 (restacking), ADR-053 (the frames NewGUI draws),
ADR-039 (no inverting), ADR-088 (the clock behind DelayedInvalidate), ADR-024 (pulse)

## Context

Many functions of Haiku's `BWindow`, `BView` and `BApplication` rely on the app_server: it knows the whole screen
and every window on it, draws the decorator, tells an application when it becomes active, keeps event masks and the
mouse state, and takes some messages before the view sees them. NewGUI has no app_server. The window system,
reached through SDL, knows only part of this, and some of it differently (Wayland, for instance, hides a window's
position and border). Each such function needed a rule.

The sources record the rejected Haiku behaviour where NewGUI deviates, and no further alternatives.

## Decision

The functions keep Haiku's API; where the app_server's knowledge is missing, NewGUI uses the following rules.

### Geometry (PRs #197, #198, #217)

- `CenterOnScreen()` centres in the usable area of the screen, like `Zoom()`, so that a dialog does not land under
  the top bar; Haiku uses the whole screen.
- `MoveOnScreen()` works with the frame included, but clamps at the screen edge instead of at 0, so that it is right
  on several screens.
- `DecoratorFrame()` takes the first available source: the frame NewGUI draws; else the system frame through
  `PlatformWindow::OuterFrame()` (`SDL_GetWindowBordersSize()`, not available on Wayland); else Haiku's fallback
  sizes (border 5, `Bordered` 1, `NoBorder` none, no tab).
- `Flush()` and `Sync()` do nothing and `IsOffscreenWindow()` is false, because there is no server. Window alignment
  is validated and stored but not applied, as in Haiku, whose app_server does not apply it either.
- `ScreenChanged(screenFrame, scale)` passes the scale instead of Haiku's colour space; SDL checks after display
  events whether a window's screen changed. `IsFront()` considers only the application's windows.
- `DisableUpdates()` is not counted, as in Haiku; view transactions hold frames back the same way.

### Activation (PR #196)

`AppActivated(bool)` uses `kAppActivated`, which shares its code with `kWindowActivated` as in Haiku. The SDL
platform checks `SDL_GetKeyboardFocus()` after **all events of one pump pass**: a switch between two windows arrives
as a loss and a gain, which taken one by one would look like leaving and returning. `GetAppInfo()` returns signature,
process ID, thread and executable, without Haiku's launch flags and port.

### Input routing (PR #206)

- `SetEventMask(Pointer|Keyboard)`: the window keeps the listener lists; each view hears an event once; events
  while menus are open and keys the window takes itself are excluded. Haiku's `B_LOCK_WINDOW_FOCUS` does not exist.
- `GetMouse()` reports the state of the last processed event; it does not look into the queue as Haiku could.
- `DelayedInvalidate()` runs on `Clock::Default()`, and the window takes the message before the view's
  `MessageReceived()`, as the app_server does, so it works in views that swallow all messages.
- `BeginRectTracking()` draws dark dashes on a light ground, at most one rectangle per window: Haiku inverts the
  background, which a DisplayList cannot do.

### Window surface (PR #229)

`CreateCpuWindow()` acquires the SDL window surface right after creating the hidden window, not at the first frame.
SDL may back the surface with OpenGL and recreate the window (`SDL_RecreateWindow()`), hiding and showing it; after
`Show()` that cost the focus (a popup closed at once under GNOME/XWayland) and left NewGUI with the native handle of
a destroyed X11 window. The rule lives in one comment in `CreateCpuWindow()`.

## Consequences

**Positive:**

- Haiku's window, activation and input API works on every platform, with the deviations named in the class
  documentation.
- Popups no longer lose the focus on their first frame, and the native handle used for restacking and XDND is the
  shown window.

**Negative:**

- `IsFront()` and the centring rules cannot see other applications' windows or behave exactly as on Haiku.
- Wayland gives no border sizes, so `DecoratorFrame()` falls back to Haiku's sizes there.
- Rubber-band rectangles look different from Haiku's inverted ones.
- Real minimising and the SDL path of `ScreenChanged()` are not tested automatically; the offscreen driver and Xvfb
  without a window manager cannot do it.

**Neutral:**

- Recorded in PR #196, PR #197, PR #198, PR #206, PR #217 and PR #229.
