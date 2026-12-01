# ADR-035: Frame cycle: one update per batch, only dirty regions presented

**Status:** Accepted  
**Date:** 2026-11-23  
**Deciders:** Maintainer  
**Related:** ADR-019 (the window's looper thread), ADR-025 (view lists and their composition), ADR-034 (partial
rasterisation of the same areas), ADR-062 (the layout engine run before the frame)

## Context

In Haiku the app_server collects update regions and sends a window `_UPDATE_`; layout is triggered by a
`B_LAYOUT_WINDOW` message. NewGUI has no app_server: each `BWindow` records its views, renders into its own surface
and hands the pixels to the platform. Several changes in a row (three `Invalidate()` calls, a moved view, a shown
child) should not cause several frames, and only changed pixels should travel to the screen.

The sources record no alternatives.

## Decision

A `BWindow` runs this **frame cycle** (PR #36, specification 11.4 and 12):

1. `Invalidate()`, changes to the view tree and to frames, and `Show`/`Hide` of views report **regions in window
   coordinates**. A region contained in one already reported is dropped; a larger one replaces the smaller ones it
   covers (overview 3.6).
2. Per batch of changes the window posts **one** update message to itself, `_UPD` (`kUpdate`, after Haiku's
   `_UPDATE_`).
3. The update composes the view lists (`RecordTree()`, ADR-025), renders them into the window surface and gives
   **only the dirty regions** in device pixels to the presenter. Since PR #159 the backend also rasterises only
   those regions (ADR-034).

Further rules:

- **Layout before the frame:** instead of `B_LAYOUT_WINDOW`, the window lays out before the next frame while that
  frame is pending, "so that moved views get into the same frame" (PR #41).
- **Fonts before rendering:** fonts loaded while recording (fallback fonts) are passed to the backend before the same
  frame is rendered, also for popups (PR #85).
- **Whole frames:** a window draws everything on first show, after a resize, on a change of look, colours or
  blending, and when the frame NewGUI draws itself changes (overview 3.6). On `EXPOSED`, `RESIZED` and
  `PIXEL_SIZE_CHANGED` the SDL platform presents the last frame again in full, and `ShowFrame()` copies the whole
  frame into a surface of new size (PR #73).
- `DisplayList()` returns the list of the last frame for screenshots; `FrameCount()` and `UpdateIfNeeded()` exist.

## Consequences

**Positive:**

- Any number of invalidations in one batch cost one frame (a triple `Invalidate()` once reported the same rectangle
  three times, fixed in PR #36).
- A blinking caret in a large window transfers only the small rectangle around it.

**Negative:**

- Deviation from Haiku: there is no `B_LAYOUT_WINDOW` message; layout happens inside the frame cycle.
- Presenting only dirty regions relies on the platform keeping the previous pixels; under Wayland a resize arrives
  after the drawn frame and left a stale, wrongly sized surface until PR #73 made the platform present whole frames
  on resize and expose.

**Neutral:**

- Recorded in specification sections 11.4 and 12, overview section 3.6, PR #36, PR #41, PR #73 and PR #85.
