# ADR-048: Loading fonts by path or bytes

**Status:** Accepted  
**Date:** 2026-11-30  
**Last updated:** 2026-12-23  
**Deciders:** Maintainer  
**Related:** ADR-044 (the bundled and system fonts next to loaded ones), ADR-045 (the BFont façade),
ADR-017 (legacy parts kept for porting)

## Context

Haiku's `BFont::LoadFont()` takes a file or an `area_id`, optionally a face index and a variable-font instance, and
`UnloadFont()` removes the font again. `BFont::Blocks()` returns Haiku's 128-bit `unicode_block` of the font's
coverage, and `IncludesBlock()` asks about a range. NewGUI has no areas, and a font's `FontId` may still be referenced
by recorded glyph runs and by every backend that received the file.

Decided: "path and bytes, unloaded softly"; for blocks: "both, with Haiku's table". The sources record no
alternatives.

## Decision

- **`BFont::LoadFont(file[, index])` and `LoadFont(bytes[, index])`** add a font file to the `TextSystem`; the bytes
  are copied. `index` selects the face of a collection (`.ttc`). The `BFont` becomes that font and keeps its size;
  family and style come from the file's name table, weight and slant from OS/2, monospace from `post`. Haiku's
  variable-font `instance` is not offered.
- **`BFont::UnloadFont()`** removes the font from the list and resets the `BFont` to the plain font, as in Haiku.
  **The file stays loaded until the process ends**, "because glyph runs already drawn and the backends may still
  need it through its `FontId`". Another `BFont` of that family then measures in the plain font.
- **Errors:** an existing family and style (bundled ones included) → `already_exists`; a file that is missing or
  cannot be read → `io_error`; no font or no such index → `bad_data`; unloading a font not loaded → `not_found`. On error the `BFont` is unchanged.
- **Blocks:** `BUnicodeBlock` with Haiku's 71 constants and range table, ending at U+FFFF as in Haiku.
  `Blocks()` and `IncludesBlock(start, end)` read the cmap through HarfBuzz (`hb_face_collect_unicodes`);
  `IncludesBlock()` works for any range, also beyond Haiku's list.
- **Hooks:** `TextSystem::AddFont()`, `RemoveFont()` and `CodePoints()`, defaulting to `NotSupported` / `nullopt`.
  A text system that cannot tell reports all blocks and `IncludesBlock() == false`.

## Consequences

**Positive:**

- No dangling `FontId` in recorded DisplayLists or backends after an unload.
- Fonts from memory work without a file system path.

**Negative:**

- Memory of unloaded fonts is not reclaimed before the process ends.
- Loaded fonts belong to the process, not to an application as in Haiku.

**Neutral:**

- `BUnicodeBlock` with its U+FFFF limit is listed as a porting aid; `IncludesBlock()` is the current form
  (overview 25.2).
- A fuzz target `FontLoad` feeds arbitrary bytes as font files.
- Recorded in PR #214, PR #215 and the overview sections 10.2 and 25.2.

## Addendum: the face by the weight (2026-12-23)

`details::face_of_weight()` gives a font its face from its weight and slant, for loaded fonts and for the three
systems' sources alike: light up to 300, bold from 700, heavy from 900, on the scale of the source. A loaded font
used to be bold from 600 and heavy from 800, so the same semibold or extra-bold file was another face loaded than
installed.
