# ADR-071: Cursors from the system, Haiku cursors as SVG

**Status:** Accepted  
**Date:** 2026-11-25  
**Deciders:** Maintainer  
**Related:** ADR-068 (the vector icon renderer that draws SVG cursors), ADR-072 (the SDL3 platform),
ADR-016 (static BApplication calls instead of be_app)

## Context

Haiku's `BCursor` offers 29 system cursors (`BCursorID`), cursors from a bitmap (RGBA32 or CMAP8 only) and the
68-byte cursor data of BeOS R5; Haiku's app_server draws its own cursor images. NewGUI runs on other operating
systems, each with its own cursor theme, and has no app_server.

Alternatives for the system cursors:

1. Show Haiku's own cursor images.
2. Use the operating system's cursors.

## Decision

`BCursorID` maps to the **operating system's cursors** (option 2; PR #81). NewGUI ships no images for them. "The
cursors therefore look the way the user knows them from their system." (overview 13.5)

- Under SDL3 through `SDL_CreateSystemCursor()`, the nearest match: arrow where SDL has none (`ContextMenu`, `Copy`,
  `Help`, `ZoomIn`, `ZoomOut`, `CreateLink`), the hand for `FollowLink`, the move cursor for `Grab`/`Grabbing`, a
  transparent pixel for `NoCursor`; all on the main thread without the window thread waiting.
- Custom cursors: from a `BBitmap` of any colour space (converted to non-premultiplied RGBA), and the BeOS R5 data.
- Which cursor shows follows Haiku: `BView::SetViewCursor()` applies over the view but not its children; the
  application's cursor (`BApplication::SetCursor()`, static, as there is no `be_app`) applies elsewhere and over
  menus; hiding nests.
- **SVG cursors** (PR #220): `BCursor::FromSvg(svg, scale)` draws with `VectorIconRenderer::Default()` at the SVG's
  size times `scale`, at most 512 pixels per side. The hotspot is the centre of the circle `id="ngui.hotspot"`
  (`r="0"`, so it draws nothing), in user units through all transforms and the `viewBox`; without it, the top-left
  pixel. lunasvg's bounding box was rejected for this because it returns (0, 0) for a circle of radius 0; `cx`/`cy`
  are parsed by hand because Xcode's libc++ lacks `from_chars()` for floats.
- **Haiku's cursors as SVG** (PR #223, PR #226): the 29 cursors in `data/cursors/haiku/`; `cursor-22px/` (cut as
  the app_server shows them, 22 × 22 px) is for NewGUI, `svg/` holds the 64-unit originals as source material.
  `tools/set_hotspots.py` sets the circle from `hotspots.json` at the centre of Haiku's hotspot pixel, so it "hits
  the right pixel at every scale".

## Consequences

**Positive:**

- Cursors match the user's system and theme; applications that want Haiku's look can load its cursors from SVG.
- SVG cursors stay sharp at every pixel density.

**Negative:**

- Six Haiku cursors have no SDL counterpart and show as the arrow.
- SVG cursors need the vector icon renderer; without it there is no cursor.

**Neutral:**

- Haiku's odd hotspots are kept unchanged (`Cross` one pixel off centre, `Grab`/`Grabbing` at (1, 1));
  `VerticalText` has no hotspot because it is not an app_server cursor.
- Recorded in PR #81, PR #220, PR #223, PR #226 and overview 13.5.

## Addendum: a hotspot circle with a radius

A circle of radius 0 is hard to pick and move in an SVG editor. The hotspot circle may now also have a radius, as
long as it draws nothing (`fill="none"`, no stroke). For such a circle the hotspot is the center of lunasvg's
bounding box through all transforms, so `cx`/`cy` may have any unit lunasvg knows, percentages included. The box
only has a position for a radius above 0, so `r="0"` keeps the attributes parsed by hand, and the shipped cursors
stay as they are. A clip path or mask of the circle's own cuts its box and moves the center; a circle's box is
square, so a box that is not (a clipped circle, an ellipse) is `bad_data`. A clip path on a group around the circle
does not matter, because lunasvg's box of an element only applies the element's own clip.
