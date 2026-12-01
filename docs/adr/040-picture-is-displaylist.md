# ADR-040: BPicture is a DisplayList

**Status:** Accepted  
**Date:** 2026-11-29  
**Deciders:** Maintainer  
**Related:** ADR-025 (the DisplayList it wraps), ADR-036 (images kept alive by lists), ADR-041 (BBitmap, one source of
a picture)

## Context

In Haiku, a `BPicture` is a recording of view drawing: `BView::BeginPicture()`/`EndPicture()` capture the calls,
`BView::DrawPicture()` plays them back (four places in the kit), and `BPicture::Play()` feeds them to callbacks.
`CopyBits` copies pixels within a view; `BColumnListView` uses it for scrolling. `BPictureButton`, the last button of
Haiku's Interface Kit missing in NewGUI, shows four pictures.

In NewGUI views draw only in `Draw()`, through a Canvas that already records a DisplayList (ADR-025). Specification
section 16 drops `CopyBits` (the view is redrawn) and `DrawPicture` ("the DisplayList takes over this role").

The sources record no alternatives beyond Haiku's recording on views, which is not provided.

## Decision

`BPicture` is a **thin wrapper around a shared, immutable `gfx::DisplayList`** (PR #176):

- A picture is a value; copies share the same recording.
- It is made either from a recording on its own `gfx::Canvas` (`BPicture(gfx::DisplayListRef)`) or from a `BBitmap`
  (`BPicture(const BBitmap&)`).
- `BPicture::Draw(canvas, where)` takes the place of Haiku's `BView::DrawPicture()`; `DisplayList()` and `Bounds()`
  expose the recording.
- `BView::BeginPicture()`/`EndPicture()` do not exist, because views draw only in `Draw()`.
- No `Play()` with callbacks; the operations are reachable through `DisplayList()` (PR #204). No archiving or
  flattening: `gfx::DisplayList::Serialize()` writes the recording without the pixels of its images.
- `CopyBits` does not exist; a scrolled view is redrawn.

## Consequences

**Positive:**

- No second recording mechanism: a picture is the same list the window composes and the backends render.
- Images in a picture live as long as the picture, also when their bitmaps change or are gone, because the list holds
  a reference to each (ADR-036).
- It made `BPictureButton` possible (PR #176).

**Negative:**

- Haiku code that records with `BeginPicture()`, plays with `Play()` or scrolls with `CopyBits` must be changed.
- Scrolling redraws instead of copying pixels, e.g. in `BColumnListView`.

**Neutral:**

- Recorded in specification section 16, overview section 13.4, `include/ngui/Picture.h`, PR #176 and PR #204.
