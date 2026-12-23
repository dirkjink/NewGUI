# ADR-140: What setters notify

**Status:** Accepted  
**Date:** 2026-12-17  
**Deciders:** Maintainer  
**Related:** ADR-012 (marked deviations from Haiku), ADR-138 (the failure contract)

## Context

The API consistency analysis of 2026-12-16 (decision D5; findings 13 to 15, 25, 31, 32, 51 to 54) found that
whether a change sends a message, calls a hook, invalidates or lays out anew depended on the class, not on the
operation: `Spinner::set_value()` invokes, `Slider::set_value()` does not; `TextField::set_text()` sends two
modification messages; `ListView` sends the selection message for `select()` but not for `swap_items()`;
`SpaceLayoutItem::set_visible()` does not lay out anew. Haiku is itself not uniform: `BControl::SetValue()` sends
nothing, `BSpinner::SetValue()` invokes, `BListView::Select()` calls `SelectionChanged()` and sends the selection
message.

## Decision

- **A control's value setter sends no message**: `set_value()`, `set_text()`, `set_range()`/`set_limits()`,
  `set_color()` and the like neither invoke nor send the modification message. User input sends the modification
  message during an interaction and the control's message at its end. `Spinner` and `DecimalSpinner` deviate from
  Haiku here (marked as ADR-012 asks).
- **A change of a list's selection always notifies**, from user input or a call alike, as Haiku's `Select()`:
  every operation that changes the selection (select, deselect, remove, swap, move, replace, sort, empty) calls
  the `selection_changed()` hook and sends the selection message once, as its last step, after the list is
  consistent, the range of its scroll bars included (amended 2026-12-23). An operation that does not change the
  selection notifies nothing. The hook is a hook only: the message is sent outside it.
- **Hooks that are the mechanism of a class stay** (`ScrollBar::value_changed()` scrolls its target).
- **Process-wide settings notify on change only** (`Application::set_blending()`, `set_command_key()`,
  `set_color_scheme()`, `Palette::set_current()`), and say whether they may be called from any thread.
- **Layout:** a setter that changes what a layout measures invalidates it, and only when the value changed.

## Consequences

**Positive:**

- A caller knows from the operation, not from the class, whether a message follows; no echo when an application
  sets a value it received.

**Negative:**

- **behavior**: an application that relied on `Spinner::set_value()` invoking, or on the second modification
  message of `set_text()`, has to send its own; list operations that were silent now send the selection message.
