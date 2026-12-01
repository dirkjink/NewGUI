# ADR-041: BBitmap without an app_server

**Status:** Accepted  
**Date:** 2026-11-24  
**Deciders:** Maintainer  
**Related:** ADR-025 (views draw only through the Canvas), ADR-012 (Haiku bugs fixed and marked), ADR-017 (the scope
of the Haiku API), ADR-036 (the image registry behind `Image()`), ADR-040 (a picture made from a bitmap)

## Context

Haiku's `BBitmap` is normally linked to the app_server: it can accept child views, be locked and serve as an
offscreen drawing target, and the server converts between colour spaces. Only the `B_BITMAP_NO_SERVER_LINK` part
works without the server. NewGUI has no app_server; views record DisplayLists through the Canvas, and images reach a
backend through the `ImageRegistry`.

The sources record no alternatives.

## Decision

`BBitmap` is ported **only from the part without a server link** of Haiku's `Bitmap.cpp`, plus
`ColorConversion.cpp` (Haiku commit `b1d497bb69`, PR #77):

- `BBitmap(bounds, colorSpace, bytesPerRow = kAnyBytesPerRow)`: rows padded to four bytes as in Haiku, pixels start
  at zero, `InitCheck()` reports invalid size, colour space or row length. Bounds are half-open, sizes count pixels.
- Access through `Bits()`, `BitsLength()`, `BytesPerRow()`, `ColorSpace()`, `Bounds()`; `ImportBits()` from raw data,
  from another bitmap, or as a clipped section.
- **Not a drawing target for views:** no `AddChild()`, no `Lock()`, no offscreen views.
- **New `Image()`:** the pixels as an `ImageRegistry` image for `Canvas::DrawImage()`; changed pixels give a new
  image, and the old one is released.
- **Colour spaces:** RGB32, RGBA32, RGB24, RGB16, RGB15, RGBA15, Gray8, Gray1 and their big-endian variants. Not
  supported: CMAP8 (it needs the system palette), 48/64-bit and YUV.

Views use bitmaps through the Canvas, for example `BView::SetViewBitmap()` (PR #204): a copy of the bitmap is drawn
between the background and `Draw()`, once, in a row, in a column or tiled over the view, its target following the
view's size by the resizing mode as with Haiku's app_server, with at most 65,536 tiles "so that a tiny tile does not
create a huge DisplayList". `BTextView::SetColorSpace()` only stores the value, because NewGUI draws without an
offscreen bitmap; it starts as RGB32, since Haiku's default `B_CMAP8` does not exist here (PR #216).

## Consequences

**Positive:**

- Bitmaps work without a server and without locking; they serve as icons, backgrounds, drag images, picture sources
  and screenshot results (overview 13.1).
- The port fixes three bugs in Haiku's conversion: reads and writes past the buffer end when copying equal colour
  spaces, neighbour bits leaking into widened components (RGB16 → RGB32 gave red 0xfc instead of 0xf8), and an
  inverted, neighbour-overwriting Gray1.

**Negative:**

- Haiku code that draws into a bitmap through attached views does not port as is; `Caps::offscreenTargets` is
  reported by no backend.
- No CMAP8, 48/64-bit or YUV bitmaps.
- The legacy 15/16-bit and big-endian formats stay only for porting (`ColorConversion.cpp`, 517 lines, overview 25.2).

**Neutral:**

- Recorded in overview sections 13.1 and 25.2, PR #77, PR #204 and PR #216.
