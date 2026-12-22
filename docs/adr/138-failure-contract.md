# ADR-138: Failure contract: bad input, indices out of range, batches and ownership

**Status:** Accepted  
**Date:** 2026-12-17  
**Last updated:** 2026-12-22  
**Deciders:** Maintainer  
**Related:** ADR-015 (`std::expected` errors and `unique_ptr` ownership, refined here), ADR-019 (the thread that
owns a looper), ADR-137 (the attribute on the results), ADR-139 (the index type), ADR-141 (reversed ranges)

## Context

The API consistency analysis of 2026-12-16 (decisions D2 and D3; findings 7, 8, 33, 45 to 50, 55 to 60) found no
common contract for failure. The same kind of failure was a `std::expected`, a `bool`, `nullptr`, -1, a clamp, an
append or nothing, depending on the class:

- calls from the wrong thread asserted and returned in `Looper::add_handler()`, asserted and carried on (a data
  race in release builds) in `quit()` or `post_message()`, and were not checked in `Handler::add_filter()`;
- an index out of range was refused by `ListView::add_item()`, appended by `Layout::add_item()`, clamped by
  `OutlineListView::add_item()` (an override changing its base's contract) and ignored by `GridLayout`;
- batch adds were all or nothing (`ListView`), skipped failures (`ColumnListView`, `OutlineListView`) or stopped
  at the first (`Menu`);
- replacing an owned object returned the old one (`ListView::replace_item()`, `ScrollView::set_target()`) or
  destroyed it (`Tab::set_view()`, `GroupBox::set_label()`).

`error.hpp` claims that "every fallible function returns `std::expected`". Making that literally true would change
about 30 `void` functions.

## Decision

### Programming errors and runtime conditions

- **A programming error asserts and is ignored.** That is a call the documentation rules out and that a correct
  program never makes: from a thread that does not own the looper, with `nullptr` where an object is required,
  with an enumerator outside its enumeration (only possible through a cast), with a handler of another looper. In
  a debug build the assertion fires; in a release build the call does nothing and returns what its signature
  gives for "nothing" (`false`, `nullptr`, an empty result or the error the function already reports). It never
  carries on half-done.
- **A runtime condition returns `std::expected`**: a file, a platform, a peer or the user's data, which a correct
  program cannot rule out: missing, unreadable, malformed, refused, exhausted.
- **A value outside its domain is normalized, as documented**: a size is clamped at 0, NaN keeps the old value,
  a count is clamped to its maximum. Functions that already report such values keep reporting them.
- `void` functions stay `void`; the documentation of each says which of the three cases applies.

### Indices out of range and batches

- **An index out of range is refused**, with the result the function has (`false`, `nullptr`, `out_of_range`).
  `index == count` appends, wherever an index places something. No function clamps an index silently, and an
  override keeps its base's contract. A clamp or wrap that the documentation of the function states is allowed
  (amended 2026-12-22): `ListView::scroll_to(index)` and `ListView::select(start, finish)` clamp to the list,
  `TabView::set_focus_tab()` wraps.
- **A batch is all or nothing.** It checks every element first and adds none if one fails; an empty batch
  succeeds.

### Ownership

- **An object handed in is destroyed when the call fails**, as `View::add_child()` does; the call does not hand it
  back. The one exception is `LayoutItem::take_view()`, which gives the view back because it never took it.
- **A setter that replaces an owned object returns the old one** (`std::unique_ptr`), so the caller decides. The
  exception is `View::set_layout()` with its overrides and `Window::set_layout()` (amended 2026-12-22): they return
  the new layout, which layout builders go on with, and destroy the old one, whose items refer to the view's
  children.
- Removing a node of a tree returns the whole subtree.

## Consequences

**Positive:**

- One rule per kind of failure; a caller can tell misuse from a condition to handle.
- No data race from a call on the wrong thread in release builds.

**Negative:**

- **behavior**: calls that clamped, appended or skipped now refuse; racing calls become no-ops.
- **source** for the setters that destroyed the old object (they return it now) and for removing a subtree.

**Neutral:**

- `error.hpp` is reworded: every function that can fail *at run time* returns `std::expected`.
