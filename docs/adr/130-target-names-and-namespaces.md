# ADR-130: Target names and namespaces

**Status:** Superseded by ADR-134 (2026-12-09)  
**Date:** 2026-12-06  
**Deciders:** Maintainer  
**Related:** [ADR-010](010-port-phase-haiku-names.md) (the rename before release that this ADR shapes),
[ADR-014](014-language-and-toolchain.md) (one namespace with nested ones; no modules),
[ADR-018](018-names-describe-the-effect.md) (names describe the effect),
[ADR-129](129-public-headers-and-platform-macros.md) (public names that are no macros of the platforms),
specification K1, K4, K5

## Context

ADR-010 plans the rename of the port phase: before the first release, `ngui::BWindow` becomes `ngui::Window`. It
does not say what the target names look like beyond dropping the prefix, nor how the more than a hundred public
headers are organised once they are. An analysis of the public headers on 2026-12-06 found:

- **The prefix rule is not the one lived.** `CONVENTIONS.md` 4.2 gives `B` to Haiku classes with Haiku's meaning
  and no `B` to new classes. Of 393 public type names, 198 carry `B`. Most are Haiku's classes or enumerations
  for Haiku's `B_` constants and `snake_case` types (`BWindowLook` for `window_look`), as the rule says. About 25
  are new types without a Haiku original that carry `B` anyway (`BSwitch`, `BColorWell`, `BPrintSettings`,
  `BPaper`, `BColorScheme`, `BScrollBarStyle` …): in practice `B` marks "part of the Interface Kit API", not
  "Haiku has it". Within one family the two rules clash: `BColorWell` takes a `ColorWellStyle`, `BScrollBar` a
  `BScrollBarStyle`.
- **The prefix is redundant.** `B` was BeOS's substitute for namespaces, which C++ did not have in 1991.
  `ngui::BWindow` says "this library" twice.
- **The namespaces mix two criteria.** `ngui::gfx` is a subject area: `Rect` and `Color`, which every program
  uses, live there. Text is split: `TextSystem`, `TextLayout` and `BFont` live in `ngui`, `FontSource` and
  `FontTextSystem` in `ngui::text`. Everything else, about 108 headers, lies flat in `ngui`.
- **Private types sit among public ones.** About 25 types that only NewGUI uses live directly in `ngui`
  (`LooperPort`, `MenuTracker`, `TextInput`, `ToolTipPopup`, `BSplitLayout` …), and public headers forward-declare
  them for private members. Helper namespaces are called `detail` in most places and `internal` in
  `BLayoutBuilder`. The internal namespaces `ngui::layout`, `ngui::locale` and `ngui::print` would collide with
  public namespaces of the same subjects.
- **Some public headers serve another audience.** `platform::Platform`, `gfx::Backend`, `LookPlugin` and the hooks
  of `ControlLook` and `TextSystem` are implemented by those who extend NewGUI, not called by programs; nothing
  in their names says so.

C++ namespaces, unlike Java's packages, form a real hierarchy, which shapes the rules below:

- unqualified lookup goes outward through the enclosing namespaces, so code inside `ngui::widgets` sees `View`
  and `gfx::Rect` without qualification;
- a relative name is resolved from the inside out and the first match wins: inside `ngui::widgets`,
  `detail::LooperPort` finds `widgets::detail` and stops there, even if the type is in `ngui::detail`;
- `using namespace ngui::widgets;` brings in only that namespace, not its parents;
- argument-dependent lookup looks only in the innermost namespace of a type (and those of its bases), so free
  functions and operators for a type belong into its namespace;
- a namespace protects nothing: `detail` is an agreement, as in Boost; only unshipped headers, anonymous
  namespaces, symbol visibility or modules hide a name (ADR-014's addendum).

## Decision

### Names without prefix

**Public names carry no prefix; the namespace is the prefix.** `BWindow` becomes `Window`, `BButton` becomes
`widgets::Button`, `BWindowLook` becomes `WindowLook`. This replaces the `B` rule of the port phase for the target
names of ADR-010; the compatibility layer `ngui::compat` keeps Haiku's names, since it stands for Haiku's
semantics.

**A name says what the element is in NewGUI** (ADR-018). Haiku's name stays wherever it reads well without Haiku,
which is the large majority (`Window`, `View`, `Button`, `Looper`, `Message`, `Messenger`, `ListView`,
`TextView`). Names that only make sense to someone who knows Haiku are replaced; each is approved one by one in
the mapping table. First candidates:

| Today | Target | Why |
|---|---|---|
| `BStringView` | `widgets::Label` | what it is everywhere else |
| `BTextControl` | `widgets::TextField` | a labelled one-line field |
| `BBox` | `widgets::GroupBox` | "box" alone says nothing |
| `BSeparatorView` | `widgets::Separator` | "View" adds nothing |
| `BColorWhich`, `SetViewUIColor()` | `ColorRole`, `SetViewColor(ColorRole)` | names what happens: the color follows the palette |
| `BCursorID` | e.g. `StandardCursor` | not `CursorShape`, which is an X11 macro (ADR-129) |

The connection to Haiku goes into the documentation comment ("Haiku: `BStringView`"), with a "Differences to
Haiku" section where the behaviour differs, as `BPrintJob` has. Without the prefix a name no longer promises
Haiku's behaviour; K5 becomes a rule for the documentation.

### Spelling

- Types in UpperCamelCase. Enumerations are `enum class`; Haiku's `snake_case` types and `B_` constants become
  UpperCamelCase (`window_look` and `B_TITLED_WINDOW_LOOK` → `WindowLook::Titled`).
- Sets of flags are `XxxFlag` plus `XxxFlags = Flags<XxxFlag>`, as today.
- Structs end in `Options` for what a caller sets and `Info` for what a query describes.
- Acronyms are written as words: `Id`, `Pdf`, `Svg`, `Ui` (`FontId`, `ExportPdf` as today; `MessageID` →
  `MessageId`).
- Functions stay UpperCamelCase as in Haiku. `Get…` only with output parameters, which new API avoids; a returned
  value is named after the thing (`Font()`). `Is…`/`Has…` for truth values.
- Members, statics, globals and constants keep `f`/`s`/`g`/`k`, private methods `_Private()`, output parameters
  `_name` (`CONVENTIONS.md` 7 keeps them).
- No public name is a macro of `<windows.h>` or Xlib (ADR-129): no enumerator called `None`, `Bool` or
  `Success`.

### Namespaces by subject

Sub-namespaces follow the **subject**, not the audience, as `ngui::gfx` already does: an area gets its own
namespace when it has its own vocabulary and does not depend on views and windows.

| Namespace | Contents | State |
|---|---|---|
| `ngui` | the core: `Application`, `Looper`, `Handler`, `Message`, `Messenger`, `MessageFilter`, `MessageRunner`, `Invoker`, `PropertyInfo`, `Clipboard`, `MimeType`, `Notification`, `Cursor`, **`Window`**, **`View`**, `Error`, `Flags`, `Locker`, `Clock`, the definitions of `AppDefs.h`, `InterfaceDefs.h`, `SupportDefs.h` | decided |
| `ngui::widgets` | controls, lists, menus, views that show text (`TextView`, `TextField`, `Label`, `TextRun`), tab and scroll views, tooltips, and the finished dialogs `Alert` and `FilePanel`; `widgets::Control` stays the base of the elements with a value | decided |
| `ngui::text` | `Font` and all font infrastructure: `TextSystem`, `FontSpec`, `FontHeight`, `ShapedText`, `TextLayout`, `UnicodeBlock`, `FontSource`, `FontTextSystem` | decided |
| `ngui::layout` | layouts, layout items, `LayoutContext`, `LayoutUtils`, the layout builder, `GroupView`, `GridView`, `CardView`, `SplitView`, `Alignment`, `Orientation` | decided |
| `ngui::locale` | `Catalog`, `DateFormat`, `NumberFormat`, `LocaleRoster` | decided |
| `ngui::look` | `ControlLook`, `LookRegistry`, `LookPlugin`, the looks, `Palette`, `Material` | decided |
| `ngui::gfx` | as today, plus `Bitmap`, `Picture`, `Shape`, `Polygon`, `IconUtils` | decided |
| `ngui::print`, `ngui::accessibility`, `ngui::remote` | `PrintJob` and the print service; the accessibility model; remote control and recording | decided |
| `ngui::platform`, `ngui::svg`, `ngui::test` | as today | unchanged |

`Window` stays in the core beside `View`: both know each other, and an `ngui::window` namespace would hold four
headers and repeat its main type (`window::Window`). The widget namespace is `widgets`, not `controls`: only 17
of its 38 headers are controls in NewGUI's sense (an element with a value that invokes), while `ListView`,
`TextView`, `Menu` or `ScrollView` are not.

### Three levels of API

| Level | For | Where |
|---|---|---|
| **Application API** | programs | the namespace of the subject (`Window`, `widgets::Button`, `text::Font`) |
| **Extension API** | those who implement a backend, a platform, a look or a text system | the sub-namespace **`extension`** of the subject (`gfx::extension::Backend`, `platform::extension::Platform`, `look::extension`), public |
| **Private** | NewGUI only | the sub-namespace **`detail`** of the subject (`ngui::detail::LooperPort`, `widgets::detail::MenuTracker`, `layout::detail`), in `src/` or, where a private member needs it, in a public header |

- The line between the first two is **implement versus select**: what a program picks or registers stays
  application API (`gfx::SkiaBackend`, `platform::SdlPlatform`, the registries, which `main()` calls); the
  abstract interfaces one implements are extension API. `ngui::test` is application API: programs test with it.
- `extension` is visible where it is used: `using namespace ngui::platform::extension;` says "this file
  implements a platform". `spi` and `provider` were rejected because they bring a design pattern along,
  `plugin` because it means "loaded at run time" (as `LookPlugin`), `ext` because in C++ it often means
  experimental. Putting the extension API under `detail` or `internal` was rejected: both mean "hands off" in C++,
  the opposite of an interface meant to be implemented.
- Classes that serve both levels (`ControlLook`, `TextSystem`) stay in the application namespace; their extension
  side is the protected virtual hooks.
- **The extension API has a weaker stability promise.** Semantic Versioning (K1) applies to the application API
  as stated. The extension API may change incompatibly in a minor release, never in a patch release, and the
  release notes name every such change. Whether it gets the full promise is reconsidered once implementations
  outside the repository are known.
- **The API reference has a Doxygen group "Extending NewGUI"** that collects the extension API: the `extension`
  namespaces and the hooks of the classes that serve both levels, which a namespace cannot mark.
- **`detail` is the only name for private namespaces**; `internal` goes. The internal namespaces `ngui::layout`,
  `ngui::locale` and `ngui::print` become `layout::detail`, `locale::detail`, `print::detail`. Private classes
  carry no prefix (`BSplitLayout` → `layout::detail::SplitLayout`).
- **`detail` and `extension` of another area are named fully qualified** (`ngui::detail::LooperPort` inside
  `ngui::widgets`), since relative lookup would stop at the nearer namespace of the same name.

### How the switch is made

- **Header directories follow the namespaces** (decided): `include/ngui/widgets/Button.h` for
  `ngui::widgets::Button`, `include/ngui/text/Font.h` for `ngui::text::Font`, as `gfx/`, `text/` and `platform/`
  do today; the core's headers stay in `include/ngui/`. Extension and private headers follow their sub-namespace
  (`include/ngui/gfx/extension/Backend.h`), private headers that no public header needs stay in `src/`. File
  names keep following the main class without prefix (`CONVENTIONS.md` 8.1).
- First a mapping table of every public and private name (old name → new name and namespace) for approval, then
  the rename per area on the syntax tree as ADR-010 prescribes, with the snapshot proof of ADR-010.
- The X11 names that ADR-129 lists as known exceptions (`None`, `Bool`, `Success`, `CursorShape`) are renamed in
  the same pass and leave that list.

## Consequences

**Positive:**

- One rule for names (no prefix, the namespace says the area) replaces two rules that the code no longer
  followed.
- A `using` directive shows what a file does: use NewGUI, extend it, or (inside NewGUI) touch its internals.
- Names read without knowing Haiku; Haiku stays one click away in the documentation.
- Font and the other text types are found in one place.
- Backends, platforms and looks can still be reshaped after 1.0 without a major release.

**Negative:**

- Every public name and almost every header path changes once, and ported code drifts further from Haiku's text;
  diffs against Haiku need the mapping table.
- Code that combines areas gets longer (`layout::Builder::Group<>(...).Add(new widgets::Button(...))`); programs
  will use `using` directives or aliases (`namespace gx = ngui::gfx::extension;`), never in headers.
- Those who implement the extension API outside the repository must follow its changes in minor releases.
- `ngui::Window`, `ngui::text::Font` and others are also X11 type names; they collide only in code that writes
  `using namespace ngui` next to Xlib.

**Neutral:**

- A namespace hides nothing; `detail` stays an agreement until an optional module (ADR-014's addendum) exports
  only the application and extension API.

## Open

- **When** the switch is made. On 2026-12-06 the maintainer decided not to make it yet; the date is decided later.
  Until then the port-phase rules of ADR-010 apply to new code, and this ADR stays Proposed.
