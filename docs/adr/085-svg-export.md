# ADR-085: SVG export backend

**Status:** Accepted  
**Date:** 2026-11-22  
**Last updated:** 2026-11-25  
**Deciders:** Maintainer  
**Related:** ADR-025 (the DisplayList it exports), ADR-086 (PDF through Skia), ADR-094 (the core without third-party
dependencies), ADR-090 (SVG snapshots)

## Context

Everything NewGUI draws exists first as a DisplayList, so the same drawing can be written in other formats. SVG is
the vector format of the web and suits documentation and text-based test snapshots; snapshots need byte-identical
output for identical input. The core library has no third-party dependencies, and embedding images in SVG needs PNG
encoding.

Alternatives recorded:

1. **Skia's `SkSVGCanvas`** — the specification (19.4) allows Skia to play a list into it, but rules E1–E3 do not
   apply there; the own backend of 19.3 remains the way for SVG, and Skia is built without its SVG module (spec,
   open point 6).
2. **zlib and libpng in the core** for embedded images — avoided (PR #100).
3. **`Text` as default text mode** (selectable, smaller, but dependent on the viewer's fonts) — not chosen: open
   point 13 weighed it against `Paths`, which is faithful to the original; PR #100 implemented `Paths` as the default
   on 2026-11-25, and PR #161 recorded it in the specification.

## Decision

An own **`gfx::SvgExportBackend`** in the core implements `gfx::ExportBackend` (spec 19.2/19.3, PR #100):

- `gfx::ExportSvg(list, bounds, options)` writes to a `std::ostream`; `ExportOptions` select text mode, embedded
  images, indentation and scale.
- Every DisplayList operation has an element: rectangles with `crispEdges`, rounded shapes, rings and arcs as
  `<path>`, gradients and clip regions once in `<defs>`, images as PNG `data:` URIs once in `<defs>` drawn with
  `<use>`, nested lists as `<g transform>`.
- **E1, deterministic:** identical list and options give identical bytes: IDs by first occurrence, at most three
  decimals without trailing zeros, fixed attribute order. **E2:** the `viewBox` is the bounds in logical pixels,
  `width`/`height` are scaled. **E3:** colours as `#rrggbb` with separate opacity.
- **Text:** default `TextMode::Paths`, each glyph once as a `<path>` in `<defs>`, outlines from the new
  `TextSystem::GlyphOutline()` (HarfBuzz `hb_font_draw_glyph()`). `TextMode::Text` writes `<text>` with family and
  per-character positions where glyphs map 1:1 to characters, and falls back to outlines elsewhere.
- **Images:** a small own PNG writer with stored deflate blocks and Base64, so the core still needs neither zlib nor
  libpng; `ImageRegistry::Pixels()` gives export backends the pixels.

## Consequences

**Positive:**

- SVG output is reproducible byte for byte, which makes `EXPECT_SVG_SNAPSHOT` possible.
- Text looks as on screen in any viewer, independent of installed fonts.
- The core stays free of compression libraries.

**Negative:**

- Text exported as outlines is not selectable or searchable unless `TextMode::Text` is chosen.
- Embedded PNGs are not compressed (stored deflate blocks).

**Neutral:**

- The fuzz target `SvgExport` found an overflow with huge clip rectangles on its first run; it is fixed and kept in
  the corpus.
- Recorded in spec 19.2, 19.3 and section 24 point 13, PR #100 and PR #161.
