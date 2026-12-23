# ADR-042: Text stack: HarfBuzz, libunibreak, SheenBidi

**Status:** Accepted  
**Date:** 2026-11-23  
**Deciders:** Maintainer  
**Related:** ADR-043 (how the shaped glyph runs are drawn), ADR-044 (where the fonts come from), ADR-049 (the same
avoidance of ICU for formats)

## Context

The canvas takes text only as finished glyph runs (specification section 10): shaping, BiDi, kerning, line breaking
and truncation belong to a separate text subsystem, and no backend may compute its own metrics. That subsystem needs
a shaper, Unicode boundaries (UAX #14 lines, UAX #29 graphemes and words) and the bidirectional algorithm (UAX #9).

The scope estimate (former `toolkit-gesamtumfang.md`, section 6 and open question 4) named the candidates:

1. **ICU** for boundaries and BiDi ("complete, large").
2. **Small libraries:** libunibreak for boundaries, SheenBidi or fribidi for BiDi.

A second question was whether BiDi belongs in the first TextView (open question 2, "BiDi in the MVP?").

## Decision

The text subsystem `ngui_text` (vcpkg feature `text`) is built from three small libraries:

| Task | Library | Notes |
|---|---|---|
| Shaping, metrics | **HarfBuzz** 15.1.0 | without default features, with its own OpenType functions, no FreeType, no ICU |
| Line, word, grapheme boundaries | **libunibreak** 7.0 (zlib) | `TextSystem::Boundaries()`; a boundary never falls inside a code point, even in malformed UTF-8 |
| Bidirectional algorithm | **SheenBidi** 3.0.0 (Apache-2.0) | no dependencies of its own |

- **LTR first, BiDi-ready API.** `TextLayout` (X6) ported Haiku's line breaking LTR-only, but the API asks by
  offset, moves visually (left/right) and returns a selection as a list of rects, so the LTR assumption sat only in
  the implementation. BiDi was decided "later" and followed one day after.
- **BiDi, display then editing** (two PRs): paragraph direction comes from the first strong character (P2/P3),
  alignment stays absolute as in Haiku, RTL runs are shaped RTL by HarfBuzz (mirroring, joining). In editing,
  arrows, clicks and selection follow the screen; at a direction boundary the caret sits at the edge of the
  character in paragraph direction (the "strong" caret, no split caret); word jumps stay logical.
- **A pre-filter** sends text without RTL characters down the old path, so all existing reference images and
  Haiku's behaviour stay unchanged.

## Consequences

**Positive:**

- Small, dependency-free libraries instead of ICU; Skia is built without its own HarfBuzz and ICU, so there is one
  way to shape text.
- Mixed Arabic, Hebrew and Latin text displays and edits as on screen.
- LTR text keeps Haiku's behaviour bit for bit.

**Negative:**

- Deviations from Haiku in line breaking: boundaries come from Unicode instead of Haiku's `CanEndLine()` and
  character classes; tab stops count from line start; a trailing newline makes its own empty last line.
- No split caret at direction boundaries; a selection in mixed text is several rects.
- The fuzzers found several malformed-UTF-8 cases (a stray continuation byte can start a SheenBidi run); carets and
  hits are pulled to the previous grapheme boundary.

**Neutral:**

- Every backend draws from the same font files through `FontId` (specification section 10).
- Recorded in PR #38, PR #58, PR #88, PR #89, PR #165, specification sections 10 and 13.4, the overview sections 10.1
  and 24.2, and the former `toolkit-gesamtumfang.md` sections 6 and 11.

## Addendum: text that does not wrap is laid out once (2026-12-23)

`TextView` laid text without wrapping out twice for each change: once for the widest line, then again in a text
rectangle of that width. The width only moves such lines by the alignment, so `TextLayout::set_width()` sets it
afterwards. One typed character in 200 KB takes 34 ms instead of 67 ms.

## Addendum: a text that fits is not truncated (2026-12-23)

`truncate()` is Haiku's algorithm with the advances of the single characters, while `string_width()` is the advance
of the shaped text, kerning included. The sum of the advances can be larger, so a label drawn at exactly the width
its control had measured was cut ("Show hidden files" in Noto Sans at 12 px: 98.99 px shaped, 99.23 px summed).
`FontTextSystem::truncate()` now returns a text whole if its shaped width fits; only a text that does not is cut, by
Haiku's algorithm. The price is one shaping per call.
