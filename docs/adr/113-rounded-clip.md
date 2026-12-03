# ADR-113: A rounded clip in the canvas

**Status:** Accepted  
**Date:** 2026-12-02  
**Deciders:** Maintainer  
**Related:** ADR-025 (the recording canvas and its DisplayList), ADR-106 (the window frame a look supplies)

## Context

The canvas clips to a region of whole-pixel rectangles (specification 7); clipping to paths or rounded rectangles
was left to the extended profile, as none of Haiku's looks needs it. A window frame with rounded corners at the
bottom (macOS's) must cut the window's content there: the views fill their rectangles to the corners. With only
rectangles and no blend modes, the frame can neither mask the content nor erase its corners.

The options were a rounded clip in the canvas, cutting the corners in whole-pixel steps (ClipOutRect() per row)
under the frame's anti-aliased outline, or leaving the corners square.

## Decision

**`Canvas::ClipRRect()`: the region is cut to the rounded rectangle's bounds, and each operation to the rounded
rectangle itself.**

- The canvas keeps the rounded rectangles (normalized, translated) with the region; Save() and Restore() keep them.
- A clip table entry of the DisplayList holds its rectangles and its rounded rectangles
  (`DisplayList::ClipShapes()`); the binary form is version 2.
- Skia (also for PDF) clips with `clipRRect()`, anti-aliased; the SVG export nests a group per rounded rectangle;
  Blend2D, which clips to rectangles only, takes the pixels whose centres lie inside, in rows; the dumps name them.

Recorded in specification 7.1, 11.3 and 16.

## Consequences

**Positive:**

- A window's content can follow a frame's rounded corners, smoothly with Skia, the default backend.
- Operations without a rounded clip are recorded and drawn as before.

**Negative:**

- Serialized lists of version 1 are no longer read (remote rendering, stored snapshots of lists).
- Blend2D draws an operation once per row of a rounded corner; rounded clips are meant for few operations (a
  window's content as one nested list).

**Neutral:**

- Clipping to general paths stays outside the profile.
