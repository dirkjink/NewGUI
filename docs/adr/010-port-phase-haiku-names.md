# ADR-010: Haiku names during the port phase, renamed before release

**Status:** Superseded by ADR-134 (2026-12-09)  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-009 (no compatibility promise behind the names), ADR-011 (the compatibility layer that keeps
Haiku's types), ADR-018 (how new names are chosen)

## Context

Much of NewGUI is Haiku code carried over method by method. Two goals pull apart:

- the code should stay close to Haiku, so that diffs against Haiku stay readable and Haiku's fixes can be taken
  over;
- the released library should have its own conventions (`ngui::Window`, `nullptr`, `<cstdint>`) and a stable API
  from 1.0 on, after which every rename breaks the API.

Some rules cannot be changed mechanically later because they change meaning and signatures (half-open rectangles,
`std::expected`, ownership, messages instead of locking from outside, `enum class`). The sources record no
alternative to the two-phase plan.

## Decision

Two phases (`CONVENTIONS.md` section 2, principles K4 and K5 of the specification 0.7):

| Phase | Until | Names and formatting |
|---|---|---|
| **Port phase** | the first public release | Haiku's coding guidelines, `B` prefix for ported classes, all inside namespace `ngui` (`ngui::BWindow`) |
| **Target phase** | from the first public release | `ngui::Window`, `ngui::ControlValue`, `nullptr`, `<cstdint>`, C++ headers |

- **K4:** in the port phase, Haiku's guidelines apply (tabs, `f`/`s`/`g`/`k` prefixes, `_PrivateMethod()`), with
  the deviations of `CONVENTIONS.md` 4.3: `#pragma once`, standard library types, and in new files already
  `nullptr`, `<cstdint>` types and C++ headers. The semantic rules of `CONVENTIONS.md` section 3 apply from the
  start, also to ported code.
- **K5: same name only with same meaning.** A Haiku name is used only for an element whose behaviour matches the
  original; changed semantics get a new name without `B`, already in the port phase: `gfx::Rect` for `BRect`,
  `ControlLook` for `BControlLook`, `Region` for `BRegion` (half-open API, PR #11), the type code `RGBF` for a
  `gfx::Color` field in `BMessage` instead of Haiku's `RGBC` (PR #28). The look vocabulary got new names but
  Haiku's bit values (PR #17).
- **File names** follow the main class without `B` (`Button.h` for `BButton`), so they survive the rename.
- **The rename** before the release is done on the syntax tree with clang-rename or clang-tidy from a maintained
  mapping table, explicitly **not** with `sed`; then `modernize-use-nullptr`, `<cstdint>` types,
  `modernize-deprecated-headers`, comments and documentation (`CONVENTIONS.md` section 7). Proof: a full test run
  in which layout, DisplayList and SVG snapshots stay unchanged apart from names in the layout snapshot.

## Consequences

**Positive:**

- Ported files diff cleanly against Haiku, and Haiku fixes can be applied.
- The rules that affect meaning are in place from the start, so the rename stays mechanical; `CONVENTIONS.md`
  estimates it at days to two weeks.

**Negative:**

- Until release, the code mixes two styles: ported files as in Haiku (`NULL`, `int32`), new files in the target
  style.
- The rename is still ahead and must be finished before the first release; every public name changes once.

**Neutral:**

- As of this ADR the port phase is still running: public classes carry the `B` prefix.
- Recorded in PR #1, the specification section 1 (K4, K5) and `CONVENTIONS.md` sections 2, 3 (rule 8), 4.2, 6
  and 7.
