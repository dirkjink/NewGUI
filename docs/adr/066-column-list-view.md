# ADR-066: BColumnListView as own implementation

**Status:** Accepted  
**Date:** 2026-11-26  
**Deciders:** Maintainer  
**Related:** ADR-013 (provenance and licensing of ported material), ADR-081 (the table roles for accessibility),
ADR-078 (drag and drop the list takes part in)

## Context

Haiku's `BColumnListView` (a list of rows in columns with titles, as in a file manager's detail view) lives in
`ColumnListView.cpp` and `ColumnTypes.cpp`. Unlike the rest of the Haiku code NewGUI ports, these files are under
the **Open Tracker License** (Be Inc.), not MIT. NewGUI is to stay entirely under the MIT license.

Alternatives:

1. Port Haiku's code, as for the other controls.
2. Write a new implementation that follows Haiku's API.

## Decision

`BColumnListView`, `BRow`, `BField`, `BColumn` and the field types of `<ngui/ColumnTypes.h>` are a **new
implementation after Haiku's API** (option 2): "So that NewGUI stays pure MIT, this is not a port". Only the
shape of the headers and known behaviour were taken from Haiku, no code. The source files carry only the NewGUI
copyright and the MIT license.

It was built in three steps: rows, columns, selection and sorting (PR #113); column handling, state and field
types (PR #114); accessibility as a table or tree table, demo and lint (PR #115).

Where the behaviour differs from Haiku, the class documentation says so, among others:

- The list owns its rows, columns and status view (`std::unique_ptr`).
- Sorting runs at once in the window's thread; Haiku sorts large lists in a thread of its own.
- Only visible rows are selected; collapsing a row deselects its subrows.
- `SaveState()`/`LoadState()` keep the columns by their logical field index, in a message of their own layout.
- Drag and drop (PR #245): `InitiateDrag()` after 5 pixels, once per press. A press on a row that is already part
  of a multiple selection changes the selection only on release (as Haiku's `BListView`), because otherwise "a
  selection of several rows could not be dragged"; Haiku's `BColumnListView` selects the row alone at once.
  `MessageDropped()` passes the message on to `MessageReceived()` by default; Haiku's does nothing.

## Consequences

**Positive:**

- NewGUI stays under a single license.
- Ported applications keep using Haiku's API (the drag hooks were added for the probe port of Beezer).

**Negative:**

- Behaviour is reproduced from Haiku's headers and known behaviour, not from its code; each difference has to be
  found and decided (as the drag behaviour was, during the Beezer port).
- Synchronous sorting runs in the window's thread for large lists too.

**Neutral:**

- Listed as a deviation in overview 25.1 ("Tabellen").
- PR #113 records the decision in `toolkit-gesamtumfang.md` section 11 point 5; that file was removed from the
  repository on 2026-11-30 and remains in the Git history.
- Recorded in PR #113, PR #114, PR #115, PR #245 and overview section 9.2.

## Addendum: the keys differ from ListView's (2026-12-23)

The two lists treat some keys differently, and that is intended:

| Keys | `ListView` | `ColumnListView` |
|---|---|---|
| Page Up, Page Down | scroll by a page; the selection stays, as in Haiku | move the focus row by a page and select it (Haiku's scrolls only) |
| Space | invokes the selection, as in Haiku | selects the focus row; toggles it in a multiple selection list |
| Shift with the arrows, Home and End | extends the selection or shrinks it by one item | selects the range from the anchor row |
| Shift with Page Up, Page Down | as without Shift | selects the range from the anchor row |
| Control with a key that moves the focus | as without Control | moves the focus row and leaves the selection |

`ListView` is a port and follows Haiku's `BListView`: it has no focus apart from its selection, so Space has nothing to
toggle there. `ColumnListView` is a class of its own with a focus row, which its keys work on.
