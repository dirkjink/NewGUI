# ADR-044: Bundled fonts first, system fonts as fallback

**Status:** Accepted  
**Date:** 2026-11-23  
**Last updated:** 2026-12-04  
**Deciders:** Maintainer  
**Related:** ADR-042 (the text stack that shapes with these fonts), ADR-045 (the role fonts of each look),
ADR-048 (fonts loaded by the application), ADR-075 (fontconfig loaded at run time)

## Context

The text subsystem needs font files for metrics and shaping, and every backend must draw from the same files
(specification section 10). An application should look the same on every system, yet no bundled font covers every
script: CJK, Thai and many symbols are missing from Noto Sans. The order was decided first ("bundled fonts first,
system fonts later"), the system sources a day later ("fallback fonts through the native services; the default
fonts stay Noto").

For the Linux source the alternative was **fontconfig from vcpkg**; it was rejected because it would look for its
configuration in the vcpkg directory instead of the user's `/etc/fonts`. The sources record no other alternatives.

## Decision

**Bundled fonts.** `ngui_text` embeds unhinted Noto Sans Regular and Bold and Noto Sans Mono (about 1.25 MB,
specification 13.4: no hinting), later also Liberation Sans Regular and Bold and Liberation Mono 2.1.5 (ADR-045),
all SIL OFL. `libngui/cmake/NguiEmbedFile.cmake` generates byte arrays without path or timestamp, so the build stays
reproducible; licence text and SHA-256 of the sources live in `data/fonts/`. Backends receive the files through
`Backend::AddFont()`, before the first frame and, for fonts loaded later, before the frame that needs them.

**Fallback per grapheme cluster** (UAX #29, so an accent stays with its letter):

1. the other bundled fonts (Noto Sans has no arrows, Noto Sans Mono has);
2. a `text::FontSource`, asked once per font and character with the family, weight and slant wanted;
3. otherwise the font's own .notdef glyph.

**Native sources** (`text::SystemFontSource()`):

| System | Source |
|---|---|
| Linux and other Unix | the system's `libfontconfig.so.1` via `dlopen`, about twenty functions declared by hand from its stable ABI; `FcFontSort()` for fallback, `FcFontList()` for listing |
| Windows | DirectWrite `IDWriteFontFallback::MapCharacters()` with the user's language; simulated faces and non-local fonts are left out |
| macOS | CoreText `CTFontCreateForStringWithLanguage()` with the user's first language, after the wanted family or else the system font; LastResort counts as none, as does a font FreeType cannot draw (macOS 26's PingFang has only Apple's `hvgl` outlines), then the next drawable font of the cascade list or any font with the character; the system's own fonts (".SF …") are not listed; a collection's face is found by its PostScript name with HarfBuzz, since CoreText gives no index |

`FontTextSystem::CreateBundled()` stays bundled-only; `FontTextSystem::Create(source, size)` adds a source, as the
demo does with `text::SystemFontSource()`.

## Consequences

**Positive:**

- The bundled fonts look the same everywhere; CJK characters appear in the font the user chose for the language.
- No build dependency on fontconfig; the user's aliases and preferences apply.

**Negative:**

- fontconfig is never unloaded (`FcFini()` is unsafe inside a library), so `tests/lsan.supp` suppresses its state
  under AddressSanitizer.
- `ShapedText` has several runs, and `TextSystem::Fonts()` became a growing vector.

**Neutral:**

- Collections (`.ttc`) pass their face index through `Backend::AddFont()`; Skia gets fonts as files from the text
  subsystem, never from the system.
- Until the CoreText source (2026-12-04), macOS had no system fallback: characters outside the bundled fonts were
  .notdef boxes there (found by the macOS look's desktop test).
- Recorded in PR #38, PR #39, PR #85, PR #86, PR #87, the overview sections 10.1 and 10.2, and
  `include/ngui/text/FontSource.h`.
