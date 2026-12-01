# ADR-007: A window's content size is never negative

**Status:** Accepted  
**Date:** 2026-12-01  
**Deciders:** Maintainer

## Context

For a decorated transparent window NewGUI draws the frame itself, so it derives the content size from the outer
size the platform reports, minus the frame extras (borders and tab). GNOME is known to report size 0 for some
windows. Open question Q20 of the defect analysis: if a platform reports an outer size smaller than the frame
extras, the content width becomes negative and reaches `fRoot->ResizeTo()`, the layout and the size reported to
the window system.

Executed headless, an outer size of 2 × 2 gave a content of -8 × -27; a following report of 0 × 0 made it
-61 × -56, because the negative size piled up. The same subtraction pattern existed in `Zoom()` (a screen area
smaller than the frame) and in the decorator's tab location (a window narrower than its tab).

Options:

1. **Clamp to 0:** never let a derived size become negative; no platform trace needed.
2. **Trace GNOME first:** reproduce on a GNOME desktop whether it happens, then decide.

## Decision

We **clamp to 0** (option 1) wherever a size is derived by subtraction:

| Place | Rule |
|---|---|
| `kWindowResized` | content width and height are `max(0, outer − frame extras)` |
| `Zoom()` | the zoom area (screen area minus border and tab) stays at least empty |
| `SetSizeLimits()` | a negative minimum becomes 0, a maximum below the minimum becomes the minimum |
| `Decorator::SetTabLocation()` | the largest tab location is at least 0 |

`SetSizeLimits()` follows Haiku's app_server (`Window::SetSizeLimits()` and `_ObeySizeLimits()`). Since the
limits bound every resize, that one rule also covers `ResizeTo()`, border drags and `MoveOnScreen()`.

## Consequences

**Positive:**

- Views, layout and surfaces never see a negative size, whatever a window system reports.
- The question whether GNOME does it no longer matters.

**Negative:**

- `SetSizeLimits()` now stores normalized limits, and `GetSizeLimits()` returns them — a documented change of
  the public API, matching Haiku.

**Neutral:**

- The test kit's `WindowRef::Frame()` recognizes NewGUI's frame by its shape, so it returns the content
  rectangle for a framed window of 0 × 0.
- Known and not decided here: for a window narrower than its tab, the tab sets the outer width, so the next
  reported width converts to too small a content width.
- Implemented in PR #264.
