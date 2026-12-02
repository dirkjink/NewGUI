# ADR-057: Popups belong to their window

**Status:** Accepted  
**Date:** 2026-11-24  
**Deciders:** Maintainer  
**Related:** ADR-019 (the thread that owns a window's looper), ADR-058 (menu tracking built on these popups),
ADR-022 (BWindow::Quit() closes the popups at once), ADR-072 (the SDL3 platform that creates them)

## Context

Menus, tooltips and the image that follows the mouse during a drag are, technically, small borderless windows of
their own. In Haiku they are separate windows; the menu code runs in a tracking thread that polls the mouse and
locks the menu windows. In NewGUI every window has its own thread, and a view may only be touched on the thread
of the window it belongs to. A menu that lived in a window of its own would have to reach the views of the window
that opened it across thread boundaries.

The platform adds a constraint: Wayland places a popup only relative to its parent window, never at absolute
screen coordinates.

## Decision

A popup is a **surface of the window that opened it**, drawn and fed events on that window's thread ("Popups
gehören zum Fenster", the architecture decision for W3b).

- `BWindow::OpenPopup()`, `ClosePopup()`, `CountPopups()` and `PopupAt()` show a view in a platform popup of the
  window. The view's frame is on the screen; the popup is registered as a handler in the window's looper.
- Each surface (the window and each popup) has its own dirty regions and its own backend surface; the window's
  content is redrawn only when it needs it, not because a popup changed.
- Mouse dispatch works in screen coordinates across surfaces: capture and enter/exit cross surface borders, and a
  view in a popup that holds the mouse also gets the movements over the window.
- `WindowSpec` carries `parent` and `popup` (and later `tooltip`). Under SDL3 a popup is created with
  `SDL_CreatePopupWindow`, placed relative to its parent, "die einzige Platzierung, die Wayland kennt".
- Popups are created `SDL_WINDOW_NOT_FOCUSABLE` (PR #73): a focusable popup menu took the keyboard focus under
  Wayland, the owning window got `FOCUS_LOST`, and the menu closed. Keys go to the window and from there to the
  menus.
- Tooltips follow the same model (PR #76): at most one per window, created as `SDL_WINDOW_TOOLTIP` so the mouse
  reaches the window below. The drag image is a popup of the window as well (`Window.cpp`).

## Consequences

**Positive:**

- A menu uses the views of its window directly, without messages across threads (overview 4.4).
- One placement model on every platform, including Wayland.
- Snapshots can include the open popups at their screen position (spec 19.1, S3).

**Negative:**

- The window's event dispatch must handle several surfaces and screen coordinates; menus, tooltips and drags
  all depend on that one mechanism.
- Popups cannot take the keyboard focus; key routing to menus goes through the owning window.
- SDL's offscreen driver supports no popups, so the SDL popup tests are skipped in CI; the Wayland behaviour was
  only confirmable on a real desktop.

**Neutral:**

- Deviation from Haiku: no menu windows with their own threads.
- Recorded in PR #52, PR #73, PR #76 and overview section 4.4.
