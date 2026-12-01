# ADR-046: String spacing by default; false bold in glyph-run flags

**Status:** Accepted  
**Date:** 2026-11-29  
**Deciders:** Maintainer  
**Related:** ADR-038 (false bold as part of the Extended profile), ADR-045 (the BFont façade it extends),
ADR-056 (the label halo drawn with false bold), ADR-017 (Bitmap and Fixed kept as legacy formats)

## Context

Haiku's `BFont` has a spacing mode (`B_CHAR_SPACING`, `B_STRING_SPACING`, `B_BITMAP_SPACING`, `B_FIXED_SPACING`)
whose default is Bitmap, and a false-bold width. NewGUI's first `BFont` (PR #67) had neither and always shaped with
kerning and ligatures. Adding spacing raised the question of the default; adding false bold raised the question of
how a width gets from the font through the recorded DisplayList to every backend.

Alternative for the default: **Haiku's Bitmap**, rejected. The sources record no alternative for the false-bold
encoding beyond keeping the record format unchanged.

## Decision

**Spacing** (`BFontSpacing`, `BFont::SetSpacing()`) goes into shaping as `FontSpec::spacing`:

| Spacing | Effect |
|---|---|
| `String` (default) | kerning and ligatures, as NewGUI always shaped |
| `Char` | fractional advances, no kerning, no ligatures |
| `Bitmap`, `Fixed` | as `Char`, each advance rounded to whole pixels; `Fixed` behaves like `Bitmap`, as in Haiku |

The default deviates from Haiku "so that all existing texts and reference images stay as they are".

**False bold** (`BFont::SetFalseBoldWidth()`) travels `FontSpec::falseBoldWidth` → `ShapedText` →
`GlyphRun::falseBoldWidth` → bits 2–15 of the `DrawGlyphRun` flags in 1/16 px (capped at 1023.9375). Skia and
Blend2D draw fill plus a stroke of double width, as Haiku's outline does; the SVG export writes `stroke`, the dump
shows `bold=`. Advances stay unchanged, so text does not get wider. The record format is unchanged;
`Deserialize()` now accepts flags above 3.

## Consequences

**Positive:**

- Existing texts and reference images are untouched by the new API.
- False bold works on every backend and in exports without a new DisplayList operation.

**Negative:**

- Deviation from Haiku's default spacing; ported code that relies on Bitmap spacing must set it.
- Bold text deviates more between Skia and Blend2D (mean 3.25/255 instead of 2.9/255); `CrossBackendTest` allows
  bold up to a quarter more deviation than normal text.

**Neutral:**

- `Bitmap` and `Fixed` are listed among the legacy formats that only help porting (overview 25.2).
- Recorded in PR #192, PR #193, the overview section 10.3 and specification sections 11.2 and 16.
