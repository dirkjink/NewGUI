# ADR-068: Icons as SVG, no HVIF

**Status:** Accepted  
**Date:** 2026-11-24  
**Last updated:** 2026-12-07  
**Deciders:** Maintainer  
**Related:** ADR-069 (the lunasvg overlay port), ADR-001 (the plutovg overlay port beneath it), ADR-033 (icons
blend in linear light), ADR-016 (the replaceable default renderer), ADR-070 (file-type icons), ADR-071 (cursors
from SVG), ADR-079 (notification icons)

## Context

Haiku's icons are vector icons in its own compact format, HVIF. Drawing them needs a renderer of its own (Haiku's
`src/libs/icon`), which was not planned (spec 24.9). Haiku's icon sources are Icon-O-Matic documents, which can be
converted to SVG. For drawing SVG, spec 19.5 names Skia's SVG module (`SkSVGDOM`) and small libraries such as
lunasvg or ThorVG.

Alternatives:

1. Port an HVIF renderer and use Haiku's icons as they are.
2. Keep icons as SVG and draw them with an SVG library.

## Decision

**Icons are SVG** (option 2; "Decided (2026-11-28): no HVIF", spec 24.9). They are drawn by **lunasvg** into
a `BBitmap`.

- **Renderer** (PR #78): the core defines the interface `VectorIconRenderer` with `Default()`/`SetDefault()`, like
  `TextSystem`; the core stays free of dependencies. `svg::LunaSvgRenderer` lives in the library `ngui_svg`
  (vcpkg feature `svg`, option `NGUI_WITH_SVG`). lunasvg's premultiplied ARGB32 is un-premultiplied for
  `B_RGBA32`. `BIconUtils::GetVectorIcon()` draws any SVG; `GetSystemIcon()` draws system icons by name.
- **Bounded dashes:** dashed strokes are drawn dashed. NewGUI's plutovg (`bounded-dashes.patch`, ADR-001) dashes
  only where the stroke can be seen and draws a path solid that would still need more than 100 000 dashes. A
  221-byte fuzz input had made plutovg use gigabytes or crash; with the patch it takes 4 MB.
- **Haiku's icons** (PR #151): all 708 icons, converted from Icon-O-Matic sources (Haiku commit `b1d497bb69`), in
  `data/icons/haiku/svg/` with a README (provenance, conversion, MIT license) and `SHA256SUMS`; the converter is in
  `tools/`, a gallery in `index.html` (PR #221).
- **Embedded or loaded:** only the icons NewGUI shows itself are embedded (`Alert_*`, `Notify_*`, via
  `NguiEmbedFile.cmake`). All others are loaded by name from the icon directory (`SetSystemIconDirectory()` or
  `NGUI_ICON_DIR`); names that lead out of the directory are refused.
- **Level of detail:** Haiku's detail levels are CSS width media queries in the SVGs. lunasvg does not evaluate
  them, so `svg::ResolveMediaQueries()` resolves them for the drawn width first.

## Consequences

**Positive:**

- Haiku's appearance, including its detail levels, with a general SVG renderer that also draws applications'
  own SVGs.
- The core has no third-party dependency; without a renderer there are simply no icons.

**Negative:**

- HVIF is not supported (overview 25.1); applications with HVIF icons must convert them.
- lunasvg needs patches (ADR-069, ADR-001) and NewGUI's own media-query resolver; a path that would need more than
  100 000 visible dashes is drawn solid.

**Neutral:**

- The converter's Python dependencies (numpy, Pillow, shapely) are pinned with hashes and watched by Dependabot
  (PR #225). The MIT notice of the icons must travel with every redistribution (PR #221). The icons of HaikuArchives
  Weather (MIT) are in `data/icons/weather/`, not embedded or used by NewGUI (PR #228).
- SVG instead of HVIF was decided before PR #70 (2026-11-24), which left room for the alert icons "later as
  SVG"; spec 24.9 records "no HVIF" with the date 2026-11-28, when Haiku's own icons arrived.
- Recorded in PR #70, PR #78, PR #151, PR #153, PR #221, PR #225, PR #228, spec 19.5 and 24.9, and overview 13.2.

## History

- **2026-11-24 (PR #78):** the first system icons were NewGUI's own MIT SVGs in Haiku's style (`dialog-information`,
  `dialog-idea`, `dialog-warning`, `dialog-error`), for `BAlert`.
- **2026-11-28 (PR #151):** replaced by Haiku's own icons; the four own SVGs were deleted. PR #153 added Haiku's
  notification icons as defaults for `BNotification`.
- **2026-12-07:** dashes are drawn again. Since 2026-11-24, the stylesheet `*{stroke-dasharray:none !important}`
  had drawn every dashed stroke solid ("Icons need no dashes; Haiku's HVIF has none."): plutovg made every
  dash a path of its own, and a long line with short dashes took gigabytes. `bounded-dashes.patch` in the plutovg
  overlay port bounds that work instead, and was proposed upstream in sammycage/plutovg#98.

## Addendum: an icon for every scale (2026-12-23)

`Control::set_icon()` and `BitmapColumn` took only bitmaps, whose pixels count as logical pixels, so an SVG icon was
blurred on a window of scale 2 unless the program drew it itself. `gfx::Icon` is a system icon or an SVG with a size
in logical pixels; it draws a bitmap once per scale and keeps it. Controls and `BitmapField` take it beside a bitmap.
A bitmap made for a scale says its size on the screen (`Bitmap::logical_size()`,
`ImageRegistry::logical_size()`), and the looks draw a control's icon at that size. There is no icon theme and no
registry of icons.

## Addendum: icons before the text of rows and fields (2026-12-24)

The gallery and the demo each had a list item and a column of their own to show an icon before a text.
`widgets::StringItem` and `widgets::StringField` now take a `gfx::Icon`, which `StringColumn` draws before the string,
and `gfx::Icon::of_type()` gives the icon of a file type with the fallback to its supertype (ADR-070). Menu items take
none until a second program needs it.
