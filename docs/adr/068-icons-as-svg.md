# ADR-068: Icons as SVG, no HVIF

**Status:** Accepted  
**Date:** 2026-11-24  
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

**Icons are SVG** (option 2; "Entschieden (2026-11-28): kein HVIF", spec 24.9). They are drawn by **lunasvg** into
a `BBitmap`.

- **Renderer** (PR #78): the core defines the interface `VectorIconRenderer` with `Default()`/`SetDefault()`, like
  `TextSystem`; the core stays free of dependencies. `svg::LunaSvgRenderer` lives in the library `ngui_svg`
  (vcpkg feature `svg`, option `NGUI_WITH_SVG`). lunasvg's premultiplied ARGB32 is un-premultiplied for
  `B_RGBA32`. `BIconUtils::GetVectorIcon()` draws any SVG; `GetSystemIcon()` draws system icons by name.
- **No dashes:** the stylesheet `*{stroke-dasharray:none !important}` draws every dashed stroke solid. A 221-byte
  fuzz input made plutovg use gigabytes or crash; memory fell from 1.3 GB to 4.5 MB. "Icons brauchen keine
  Striche; Haikus HVIF kennt keine."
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
- lunasvg needs patches (ADR-069, ADR-001) and NewGUI's own media-query resolver; dashed strokes are never drawn.

**Neutral:**

- The converter's Python dependencies (numpy, Pillow, shapely) are pinned with hashes and watched by Dependabot
  (PR #225). The MIT notice of the icons must travel with every redistribution (PR #221). The icons of HaikuArchives
  Weather (MIT) are in `data/icons/weather/`, not embedded or used by NewGUI (PR #228).
- SVG instead of HVIF was decided before PR #70 (2026-11-24), which left room for the alert icons "später als
  SVG"; spec 24.9 records "kein HVIF" with the date 2026-11-28, when Haiku's own icons arrived.
- Recorded in PR #70, PR #78, PR #151, PR #153, PR #221, PR #225, PR #228, spec 19.5 and 24.9, and overview 13.2.

## History

- **2026-11-24 (PR #78):** the first system icons were NewGUI's own MIT SVGs in Haiku's style (`dialog-information`,
  `dialog-idea`, `dialog-warning`, `dialog-error`), for `BAlert`.
- **2026-11-28 (PR #151):** replaced by Haiku's own icons; the four own SVGs were deleted. PR #153 added Haiku's
  notification icons as defaults for `BNotification`.
