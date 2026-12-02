# ADR-073: Native window restacking

**Status:** Accepted  
**Date:** 2026-11-29  
**Deciders:** Maintainer  
**Related:** ADR-072 (the SDL platform it extends), ADR-074 (IsFront() and the other window functions),
ADR-075 (the Xlib loaded at run time), ADR-019 (messengers instead of window pointers)

## Context

Haiku's `BWindow::SendBehind(const BWindow*)` puts a window directly behind another one; the app_server knows the
stacking of every window on the screen. NewGUI's windows are SDL windows, and SDL cannot restack windows. The
application's own window order also decides `IsFront()` and the target of drags inside the application.

The sources record no alternatives.

## Decision

`BWindow::SendBehind(const BMessenger& window)` restacks through **native calls** behind a new platform hook
(PR #200):

- With a window of the application, the window goes directly behind it; with an invalid messenger, behind all
  windows. The window itself, or a messenger that belongs to no window, gives `InvalidArgument`. Haiku takes a
  `BWindow*`; NewGUI takes a messenger (CONVENTIONS.md 3.4).
- `PlatformWindow::SendBehind(other)` returns `NotSupported` by default. The SDL platform implements it natively
  (`WindowStacking.h`):

| System | Call |
|---|---|
| X11 | `XReconfigureWMWindow`, as ICCCM 4.1.5 prescribes; with a window manager the request goes to it. Uses the Xlib that `X11DragDrop.cpp` already loads with `dlopen` |
| Win32 | `SetWindowPos` without activation (`WinStacking.cpp`) |
| Cocoa | `orderWindow:relativeTo:` or `orderBack:` (`CocoaStacking.mm`) |
| Wayland, offscreen | `NotSupported`; the order stays unchanged |

- **Lifetime:** `BWindow` fetches the other window's platform window under the window-list lock, so it cannot be
  destroyed during the call. The platform only copies its state there and works on the main thread afterwards;
  nothing waits under the lock.
- The application's window order, used by `IsFront()` and drag targets, follows the new stacking.
- The headless platform keeps a stacking order (`StackingOrder()`): `Show()` and `Activate()` bring a window to the
  front, `SendBehind()` inserts it.

## Consequences

**Positive:**

- Haiku's call works on X11, Windows and macOS, and its effect is testable headless.
- No window can disappear under a running `SendBehind()`, and no thread waits while holding the window-list lock.

**Negative:**

- Three pieces of system-specific code for one call; under Wayland it does nothing and reports `NotSupported`.
- The Windows and Cocoa tests could not be run locally and were first executed in CI.
- `IsFront()` knows only the application's own windows (PR #198); Haiku asks the app_server about the whole screen.

**Neutral:**

- Tests: headless (`WindowStateTest`), X11 under Xvfb checked with `XQueryTree`, Windows with `GW_HWNDNEXT`, Cocoa
  with `NSApp.orderedWindows`.
- Implemented in PR #200, with PR #198 for `IsFront()`.
