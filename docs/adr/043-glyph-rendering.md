# ADR-043: Pre-shaped glyph runs, grayscale antialiasing

**Status:** Accepted  
**Date:** 2026-11-28  
**Deciders:** Maintainer  
**Related:** ADR-042 (the text subsystem that shapes the runs), ADR-038 (false bold and quarter turns of glyph
runs), ADR-089 (the text tolerance of snapshot comparisons)

## Context

The canvas records text as `GlyphRun`s and hands them to Skia or Blend2D. Two questions followed from that: what a
glyph run carries, and how a backend rasterises it. Open point 3 of the specification asked whether three subpixel
variants are enough and how to deal with subpixel (LCD) antialiasing, proposing grayscale AA in the Core profile.

The three variants came from the glyph atlas of the rejected ImGui backend (specification appendix A.4), which
rasterised each glyph at x offsets 0, 1/3 and 2/3. Options:

1. Grayscale antialiasing at the backend's own subpixel positions.
2. LCD (subpixel) antialiasing.

## Decision

**Glyph runs are pre-shaped.** A `GlyphRun` carries a `FontId`, the size, glyph indices of the font file and
baseline positions, plus optionally the UTF-8 text and per-glyph clusters for export, tests and accessibility
(render backends must ignore them). Backends draw from the same font files as the text subsystem and compute no
metrics of their own.

**Grayscale antialiasing with the backend's subpixel positions** (option 1):

- **Skia** builds an `SkTypeface` per `FontId` from the same file, draws with subpixel positioning, no hinting
  (`SkFontHinting::kNone`) and grayscale AA (`Edging::kAntiAlias`); its glyph cache distinguishes four positions per
  axis (quarter pixels).
- **Blend2D** fills the glyph outlines at the exact position.
- **LCD antialiasing is not provided.** Reason given: it needs an opaque background and the subpixel layout of the
  screen, and snapshots would differ per screen.

## Consequences

**Positive:**

- Snapshots are independent of the user's screen.
- Text does not depend on an opaque background.

**Negative:**

- Text is not pixel-identical between Skia and Blend2D; comparisons use the text tolerance (up to 3 % differing
  pixels in the bounding box, identical baselines).
- No LCD sharpening on low-density screens.

**Neutral:**

- Unhinted fonts also make linear metric scaling exact (ADR-045).
- Recorded in PR #162, specification sections 10, 13.4, 24 point 3 and appendix A.4.
