# ADR-015: API style: std::expected errors, unique_ptr ownership, standard types

**Status:** Accepted  
**Date:** 2026-11-22  
**Last updated:** 2026-12-17  
**Deciders:** Maintainer  
**Related:** ADR-137 to ADR-141 (the contracts that refine this style, 2026-12-17), ADR-009 (the break with the BeAPI that allows it), ADR-014 (the compiler floor it causes),
ADR-016 (process-wide objects instead of globals), ADR-019 (ownership of loopers), ADR-030 (half-open geometry)

## Context

Haiku's API reports errors as `status_t` codes that callers may ignore, passes objects as raw pointers whose
ownership is implicit, and uses its own `BString`, `BList`/`BObjectList` and `AutoLock`. Haiku even shared a
view's layout between two owners and needed `_LayoutLeft` as a workaround (PR #41).

`CONVENTIONS.md` section 3 notes that rules about meaning and signatures "cannot be changed mechanically later"
and therefore have to apply from the start, also to ported code. The alternatives were Haiku's own types and
conventions, which `CONVENTIONS.md` 4.3 replaces.

## Decision

**Errors** (`CONVENTIONS.md` section 3, rule 2; PR #10):

- Every fallible function returns `std::expected<T, ngui::Error>`. No exception crosses the API boundary.
  Refined on 2026-12-17 by ADR-138: a runtime condition returns `std::expected`, a programming error asserts and
  is ignored; ADR-137 puts `[[nodiscard]]` on every such result.
- `ngui::Error` holds an `ErrorCode` and a message; `ngui::Failure(code, message)` builds the error value.
- `ErrorCode` is derived from `status_t`, with the mapping in `ngui/Error.h`: `InvalidArgument` (`B_BAD_VALUE`),
  `OutOfRange` (`B_BAD_INDEX`), `NotSupported`, `NotFound`, `OutOfMemory`, `BadData`, `IoError`, `TimedOut`,
  `BadType`, `BadScriptSyntax`. Codes are added as ported code needs them (`TimedOut` in PR #27, `BadType` in
  PR #28).

**Ownership** (rule 3; PR #35, PR #41, PR #43, PR #51, PR #57, PR #63, PR #64):

- `std::unique_ptr` for exclusive ownership; a function that takes ownership shows it in its signature.
  `std::shared_ptr` only for really shared objects, e.g. looks (`std::shared_ptr<const ControlLook>`).
- `AddChild(std::make_unique<BButton>(…))` gives the child to its parent; `RemoveChild()`/`RemoveSelf()` return
  it. Layouts own their items and views their layout; menus own their items, items their submenus and messages;
  lists, tab views, `BMenuField` and `BInvoker` own what they hold. Remove calls give ownership back.
- `AddView` always wraps a view in an item: a layout with an owner cannot be an item. A builder starts only at an
  owned window, view or layout; Haiku's free-standing `Group<>(B_VERTICAL)` is not ported, since "this view
  would have no owner" (PR #43).

**Types in signatures** (rules 1, 5 and 6): `std::string`/`std::string_view`, `std::vector`/`std::span`,
`std::function` for callbacks; geometry and colour from `ngui::gfx`; enumerations as `enum class`, bit sets as
`Flags<E>`.

## Consequences

**Positive:**

- "The compiler reminds you to evaluate" an error, and "who must free which object is always clear"
  (overview 2.5).
- No use-after-free from pointers kept in two owners, as with Haiku's `ReplaceItem()` in an outline list
  (PR #64).

**Negative:**

- Every ported signature changes; ported code cannot be dropped in unchanged.
- Ported Haiku code that would throw on allocation failure kept C allocation instead of `std::vector`
  (`Region`, PR #11). Since ADR-151 running out of memory ends the program, and `Region` uses a vector (ADR-032).
- Some Haiku APIs need replacements or change behaviour: the new `BLayoutItem::TakeView()`; the layout items
  of `BMenuField`/`BTextControl` are handed out only once while they live (PR #57); `BOutlineListView` moves
  ownership between its visible and hidden lists when a row expands or collapses (PR #64).

**Neutral:**

- Recorded in `CONVENTIONS.md` sections 1, 3 (rules 2, 3, 5, 6) and 4.3, the overview 2.5, PR #10, PR #35,
  PR #41, PR #43, PR #51, PR #57, PR #63 and PR #64.
