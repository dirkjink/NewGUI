# ADR-045: BFont as a name-based façade; role fonts per look

**Status:** Accepted  
**Date:** 2026-11-24  
**Deciders:** Maintainer  
**Related:** ADR-016 (`BFont::Plain()` instead of `be_plain_font`), ADR-044 (the font files behind the names),
ADR-046 (spacing and false bold added later), ADR-047 (the font of each view), ADR-050 (the looks that name fonts)

## Context

Haiku's `BFont` is a handle the app_server resolves. NewGUI has no app_server; fonts live in a replaceable
`TextSystem` (`TextSystem::Default()`), and tests swap it for fixed doubles. A `BFont` must therefore survive a
change of text system. `TextSystem` also needed measuring methods for an arbitrary font next to its role methods
(plain, bold, fixed).

Specification 18.2 originally said a look does not determine the font. Point 9 of section 24 then noted that a look
after BeOS R5 needs a different choice of font than Haiku's Noto Sans.

Alternative recorded for the API: virtual `FontSpec` overloads next to the role methods, rejected because they
would trigger clang's `-Woverloaded-virtual` in every test double that overrides only the roles. The sources record
no alternatives for the role fonts.

## Decision

**BFont is a façade.** It holds family, style and size by name and resolves them against `TextSystem::Default()`
only when measuring (`BFont::Spec()` → `FontSpec`), so it stays valid when the text system changes.
`TextSystem` has non-virtual `FontSpec` methods that call protected `Do*` hooks; their defaults scale the role
metrics linearly, which is exact without hinting. `TextSystem::Style(family, style)` looks up one style instead of
copying hundreds of system styles on every measurement. `Plain()`, `Bold()`, `Fixed()`, `Families()` and `Styles()`
replace Haiku's globals and `get_font_family()`. Unknown names give `NotFound` and leave the font unchanged.

**Each look names its role fonts** (`LookInfo::fonts`, a `LookFonts`):

| Look | Plain / Bold / Fixed |
|---|---|
| `be` | Liberation Sans Regular / Bold, Liberation Mono (embedded as fonts 4–6) |
| `haiku`, `flat` | none named: Noto Sans / Noto Sans Bold / Noto Sans Mono |

Only built-in fonts count, "so that every machine shows the same". Sizes stay unchanged. What Liberation lacks
comes first from the Noto of the same role, then the other Noto fonts, then the system. `FontTextSystem::RoleFont()`
follows the application's current look, so `BFont::Plain()` is "Liberation Sans" under the BeOS look. A look switch
reaches the views (`kLookChanged`): `BTextView` swaps the role fonts of the old look for the new ones, and fixed-frame
controls (`BButton`, `BCheckBox`, `BTextControl`, `BMenuField`) recompute their height, so specification 18.7
("switching is like starting in it") holds both ways.

## Consequences

**Positive:**

- Fonts survive text-system changes; test doubles need no `FontSpec` overrides.
- The BeOS look draws in fonts close to BeOS R5 without changing any size.

**Negative:**

- Under the BeOS look 94 snapshots were rewritten; tests that check Noto itself now run under the Haiku look.
- `compat::BFont`, the helper of the ported looks, stayed a separate type.

**Neutral:**

- Specification 18.2 listed the font among what a look does not determine until PR #271 (2026-12-02) aligned it
  with point 9 of section 24.
- Recorded in PR #67, PR #86, PR #156, specification section 24 point 9 and the overview sections 10.2 and 11.2.

## History

PR #67 left out slant, rotation, spacing, encoding, flags and escapements. Escapements and character-wise measuring
came with PR #192, spacing and false bold with PR #193 (ADR-046); shear, rotation, encoding and flags are still
omitted (`include/ngui/Font.h`).

## Addendum: the desktop's interface font (look interface version 29)

"Every machine shows the same" is right for Haiku's looks and wrong for a look of a desktop: GNOME's applications show
the font its user chose. Since 2026-12-27 a look says with `LookInfo::system_fonts` that it wants that font, and
`Application::set_system_fonts()` or `NGUI_SYSTEM_FONTS` (`look`, `on`, `off`) decides over the look's head. The
platform names the fonts (`Platform::system_fonts()`): on Linux the portal's `font-name` and `monospace-font-name`, on
Windows the font of message boxes. macOS names none, since its interface font is not among the installed ones the text
system can open.

- Only the family is taken, with its style where the name has one. The size stays the text system's, so layouts keep
  their measurements. Bold is the family's bold style; without one the look's bold font stays.
- A font that is not installed leaves the look's in place.
- The fonts are read when the application gets its platform and starts, and when the look or the setting changes. A
  change in the desktop's settings while the program runs is not heard.
- The headless platform names none by itself, so tests and snapshots stay the same on every machine.
