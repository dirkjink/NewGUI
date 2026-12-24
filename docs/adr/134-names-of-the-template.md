# ADR-134: Names, files and format of the cmake-canonical template

**Status:** Accepted  
**Date:** 2026-12-09  
**Last updated:** 2026-12-23  
**Deciders:** Maintainer  
**Supersedes:** ADR-010, ADR-130  
**Related:** ADR-011 (the compatibility layer), ADR-135 (which ends the layer's exception), ADR-018 (names describe the effect),
ADR-129 (no platform macros as public names), ADR-131 (the export macros this renames)

## Context

The workspace already has the layout of the template `cmake-canonical`: P1204R0 packages, presets, the CI
workflows and the docs site (PR #362 and before). Its code does not follow the template yet. The port phase
(ADR-010) kept Haiku's coding guidelines so that diffs against Haiku stay readable: tabs and tabular class
declarations, `UpperCamelCase` functions, the prefixes `f`, `s`, `g` and `k`, the `B` prefix, file names after
the class (`Window.hpp`). ADR-130 planned the target names: no `B`, namespaces by subject, three levels of API.
It kept the functions in `UpperCamelCase` and the prefixes, and left the date open.

The template's `CONVENTION.md` names functions, variables and constants like the standard library: in
`lower_case`. Every other C++ project of the maintainer follows it. Beezer and CapitalBe, two Haiku programs
ported to NewGUI, follow it for their own names and keep NewGUI's names only where they call or override them.
The switch has to come before the first release (specification K1): after 1.0, every rename breaks the API.

Three programs use NewGUI through a submodule `external/NewGUI`, each pinned to a commit of `main`:
NewGUI-macOS-Liquid-Glass (a look plugin and macOS parts), Beezer and CapitalBe (Haiku ports).

## Decision

**NewGUI takes over the template's `CONVENTION.md`, its names, file names and format, now.** The port phase ends
with this switch. Where NewGUI deviates from the template, `CONVENTION.md` says so, with the reason, as the
template asks of every project.

### Names

| Entity | Rule | Before | After |
|---|---|---|---|
| Class, struct, enumeration, alias | `PascalCase`, no `B` prefix, acronyms as words (ADR-130) | `BWindow`, `BCursorID` | `Window`, `StandardCursor` |
| Function, method | `lower_case` | `AddChild()`, `MessageReceived()` | `add_child()`, `message_received()` |
| Enumerator | `lower_case` | `BWindowType::Titled` | `WindowType::titled` |
| Constant, global, static | `lower_case`; the prefixes `k`, `g` and `s` go | `kInfiniteTimeout` | `infinite_timeout` |
| Message code (a `what` of `app_defs.hpp`) | `msg_` and `lower_case` (amended 2026-12-12, see below) | `kQuitRequested`, `kReply` | `msg_quit_requested`, `msg_reply` |
| Public data member | `lower_case` | `glyphCount` | `glyph_count` |
| Private and protected data member | `lower_case_`; the prefix `f` goes | `fFrame` | `frame_` |
| Private method | `lower_case`; Haiku's `_` goes (it makes a reserved name) | `_InitData()` | `init_data()` |
| Parameter, local | `lower_case`; Haiku's output parameter `_name` loses the `_` | `_width` | `width` |
| Macro | `UPPER_CASE` with the package prefix `LIBNGUI_` | `NGUI_EXPORT`, `B_TRANSLATE` | `LIBNGUI_EXPORT`, `LIBNGUI_TRANSLATE` |
| Integer types | the standard's; `SupportDefs.hpp` goes | `int32` | `std::int32_t` |

- **Message codes keep a prefix** (amended 2026-12-12): without one, the codes `reply`, `copy`, `cut`, `minimize`
  … have the names of locals, parameters and methods everywhere (`Message reply(kReply)`). The plain rename turned
  these into self-initializations and into a `Message(bool)` that compiled, and MSVC stops at each local that hides
  one (C4459). `msg_` is the prefix NewGUI's own private codes use as well (`msg_repeat`).
- **Names of the standard's protocols stay** what the standard requires: `begin`, `end`, `size`, `lock`,
  `unlock`, `try_lock`, `value_type`, `iterator_category`.
- **A name that becomes a keyword or a platform macro gets another**, chosen by the effect (ADR-018): the static
  `Default()` becomes `get_default()`, the pair of `set_default()` as in `std::pmr::get_default_resource()`;
  `Register()` of a registry becomes `add()`, that of a backend or platform `add_to_registry()`; `Export()`
  becomes `write()`; `BTextView::Delete()` becomes `erase()` as in `std::string`.
- **Two old names that meet in one new name** are merged when they mean the same (`Lock()` and `lock()`), become
  overloads when they differ only in the argument (`SetViewColor(Color)` and `SetViewUIColor(ColorWhich)` become
  `set_view_color()`), and are told apart otherwise.
- **Haiku names that read badly without Haiku** are replaced as ADR-130 proposed: `BStringView` → `Label`,
  `BTextControl` → `TextField`, `BBox` → `GroupBox`, `BSeparatorView` → `Separator`, `BColorWhich` →
  `ColorRole`, `BCursorID` → `StandardCursor`. The connection to Haiku goes into the documentation comment.
- **The X11 names of ADR-129's allow-list disappear:** `None`, `Bool` and `Success` become `none`, `boolean`
  and `success`, and `platform::CursorShape` becomes `CursorSpec`.

[`docs/naming/api-names.md`](../naming/api-names.md) lists every name the rules cannot give, the new header of
every public header and the new name of every public type; `docs/naming/api-names.json` holds all public
names, members included. `.github/scripts/api-names.py` generated both from the installed headers; it read the
old names only and was removed on 2026-12-24, commit `4f237baa` has it last.

### Namespaces

ADR-130's namespaces stay: `ngui` for the core (`Application`, `Looper`, `Message`, `Window`, `View` …),
`widgets`, `text`, `layout`, `locale`, `look`, `gfx`, `print`, `accessibility`, `remote`, and as before
`platform`, `svg` and `test`. Each area may have two sub-namespaces:

- **`details`**, the private part (ADR-130's `detail`, spelled as the template spells it): `ngui::details`,
  `widgets::details::MenuTracker`, `layout::details::SplitLayout`. `internal` goes.
- **`extension`**, the API for those who implement rather than call, with the weaker stability promise of
  ADR-130: `gfx::extension::Backend`, `platform::extension::Platform`, `look::extension`.

Code names the `details` or `extension` of another area fully qualified (`ngui::details::LooperPort` inside
`ngui::widgets`). Haiku's `BLayoutBuilder` becomes `layout::builder`. The template allowed nested namespaces only
one level deep; for this switch it allows an area's `details` and `extension` as a second level
(cmake-canonical PR #27).

### Files

- **File names in `lower_case`** with `.hpp` and `.cpp`, after the main type: `Window.hpp` → `window.hpp`,
  `ColumnListView.hpp` → `widgets/column_list_view.hpp`.
- **Header directories follow the namespaces** (ADR-130): `<libngui/widgets/button.hpp>` for
  `ngui::widgets::Button`, `<libngui/gfx/extension/backend.hpp>` for `gfx::extension::Backend`; the core stays
  in `<libngui/...>`.

### Format

The template's `.clang-format`, unchanged: the Google preset with its three changes, 2 spaces, 80 columns.
CI checks it. The formatting commit is listed in `.git-blame-ignore-revs`.

### The compatibility layer

*Replaced by ADR-135 (2026-12-13): the layer and the ported looks follow the same rules as all other code.*
Until then `ngui::compat` (ADR-011) kept Haiku's names: it stands for Haiku's semantics, and the 1:1 ports of the
ControlLooks that use it stayed comparable with Haiku's text. The naming check left it out; the format applied to
it as to the rest.

### How the switch is made

One pull request per step, in this order; nothing else is merged in between:

1. This ADR, the table of names and the template's change.
2. Format: the template's `.clang-format`, one formatting commit, `.git-blame-ignore-revs`, the CI check, and
   `CONVENTION.md` in place of `CONVENTIONS.md`.
3. Files: file names in `lower_case` and the header directories of the namespaces, with `git mv` in a commit of
   its own so that history follows the files.
4. Names, one pull request per area: clang-tidy's `readability-identifier-naming` renames declarations and uses
   on the syntax tree (`--export-fixes`, with the prefixes stripped before `clang-apply-replacements`); the names
   of the table that the rules cannot give are renamed by hand. `.github/scripts/rename-area.py` did this for
   one area; `rename-overrides.json` named what the rules would make clash. Code in branches the Linux build
   does not see (`_WIN32`, `__APPLE__`, `.mm`) follows the table and is checked by the Windows and macOS jobs.
   The script and its two files were removed on 2026-12-23, after the switch; commit `f1cb158a` has them last.
   Evidence as ADR-010 asks: layout, DisplayList and SVG snapshots stay unchanged apart from names.
5. The remaining checks of the template's `.clang-tidy`, in stages as in Beezer.

### Programs that use NewGUI

They stay on the last commit before step 2 until NewGUI's switch is complete. Then each gets a migration of its
own that rewrites its calls, overrides and includes from `api-names.json`. A Haiku compatibility package that
keeps the old names for them is not made: it would be a second API to maintain, and virtual functions cannot be
forwarded under two names without a wrapper class for every base class. Beezer's and CapitalBe's deviation "the
API is Haiku's" goes with it.

## Consequences

**Positive:**

- One convention for all of the maintainer's projects; NewGUI's code reads like the standard library it calls on
  every line.
- The switch comes before the first release, as K1 requires, and every public name changes once: the names of
  ADR-130 and the spelling of the template in the same pass.
- The X11 names of ADR-129's allow-list disappear.
- The programs that use NewGUI get a machine-readable table instead of a list to read.

**Negative:**

- Diffs against Haiku are no longer readable as they are: names, files and format all differ. Taking over a
  Haiku fix means translating it with the table.
- Every program that uses NewGUI must be migrated before it can take a newer NewGUI.
- Main is named in two styles while step 4 is under way, and no other work is merged until the switch ends.
- Some names get longer (`get_default()`, `add_to_registry()`), and code that combines areas names more
  namespaces.

**Neutral:**

- The table describes the public API only; private members, parameters and locals follow the rules without
  being listed.
- ADR-010's two phases end here; its rules for the semantics (`CONVENTIONS.md` section 3) stay and move into
  `CONVENTION.md`.
