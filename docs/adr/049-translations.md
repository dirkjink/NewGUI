# ADR-049: Translations and locale formats without ICU

**Status:** Accepted  
**Date:** 2026-11-25  
**Last updated:** 2026-12-13  
**Deciders:** Maintainer  
**Related:** ADR-042 (the text stack, also without ICU), ADR-087 (the test environment that fixes the language),
ADR-134 (the macros' names)

## Context

Haiku's Locale Kit offers `B_TRANSLATE()` with its own catalog format, plurals through `BStringFormat` with ICU
patterns, and `BNumberFormat`, `BDateFormat` and `BTimeFormat` on top of ICU. The scope estimate (former
`toolkit-gesamtumfang.md`, module G7) planned "an adapter for gettext or ICU". Options recorded:

1. **gettext library** for catalogs, **ICU** for plurals and formats.
2. **Own small implementations:** gettext's `.mo` format read by NewGUI itself; formats from the C library and
   Windows.

## Decision

Option 2, "own small implementations instead of large libraries" (overview 24.2):

**Translations** (`BCatalog`, `BLocaleRoster`):

- NewGUI reads gettext `.mo` files itself: both byte orders, `msgctxt`, plural messages, every length and offset
  checked against the file size. A small own parser evaluates `Plural-Forms` (depth 64, 512 nodes, division by 0
  gives 0, fallback `n != 1`).
- Haiku's `B_TRANSLATE*` macros are kept; new `B_TRANSLATE_PLURAL(singular, plural, n)` maps to `ngettext`. A text
  without translation in its context is looked up without context, because `xgettext` does not see
  `B_TRANSLATION_CONTEXT`.

  Since ADR-134 the macros are `LIBNGUI_TRANSLATE*`, and a file gives its context as a constant instead of
  Haiku's macro: `constexpr const char* translation_context = "Name";`, which the macros find where they are
  called. `cppcoreguidelines-macro-usage` flags a `#define` of a constant, and the name had Haiku's `B_`.
- Language: `NGUI_LANGUAGE`, then `LANGUAGE`, `LC_ALL`, `LC_MESSAGES`, `LANG` (Windows: the user's display
  languages); catalogs under `locale/<lang>/LC_MESSAGES/<domain>.mo` next to the program or in `../share/locale`.
- `NGUI_LANGUAGE=x-pseudo` gives pseudo-localisation (specification 20.6): accented, a third longer, bracketed,
  placeholders kept.

**Formats:** `BNumberFormat`, `BDateFormat`, `BTimeFormat` as in Haiku, but digits come from `std::to_chars` and
the locale's conventions from `nl_langinfo_l()`/`strftime_l()` (POSIX) or `GetLocaleInfoEx()`/`GetDateFormatEx()`
(Windows). An unknown or "C" locale writes like C everywhere; on Windows the locale's existence is checked with
`EnumSystemLocalesEx()`, because Windows invents a locale for any BCP-47 tag.

**Kit-internal UI strings stay English** (print dialogs, the `BTextView` context menu), "because the kit has no
translation catalog of its own".

## Consequences

**Positive:**

- No ICU or gettext dependency; the gettext format brings its tools and translation platforms.
- Pseudo-localisation shows tight layouts and forgotten strings without a real translation.

**Negative:**

- Results differ per operating system (e.g. macOS writes `en_US` times in 24 hours; POSIX has no long-date pattern,
  so it is derived from `D_T_FMT`).
- `BNumberFormat::Parse()` is hand-written, because older libc++ lacks float `from_chars` and `strtod` follows the C
  locale.
- Replaced catalogs are kept alive for ever, because `B_TRANSLATE()` returns pointers into them (as in Haiku).
- Kit-provided UI is not translated.

**Neutral:**

- Fuzz targets `Catalog`, `PluralForms` and `NumberParse` cover the parsers.
- Recorded in PR #90, PR #91, PR #126, PR #167, PR #171, the overview sections 18 and 24.2, and the former
  `toolkit-gesamtumfang.md` module G7.
