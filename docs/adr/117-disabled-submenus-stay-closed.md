# ADR-117: Disabled items with a submenu stay closed

**Status:** Accepted  
**Date:** 2026-12-03  
**Deciders:** Maintainer  
**Related:** ADR-058 (the menu tracking this changes), ADR-005 (another deliberate deviation of menu tracking)

## Context

A program disables a menu item whose command does not apply right now. For an item with a submenu,
`BMenuItem::SetEnabled(false)` disables the submenu as well, and `IsEnabled()` of the item is that of its submenu.

Haiku nevertheless selects such an item and opens its submenu: `BMenuItem::Select()` selects an item if it
`Submenu() != NULL || IsEnabled()`, `_IsActivated()` highlights it the same way, and `BMenu::_SelectItem()` opens
the submenu of whatever it selected. The submenu shows its items disabled. The code dates from 2006. NewGUI ported it
unchanged.

Reported from Beezer: the disabled item "Extract selected" is highlighted under the mouse and opens its submenu as if
it could be used; only the items inside cannot be chosen. Qt, GTK and macOS neither highlight nor open a disabled
submenu.

Options:

1. **Keep Haiku's behavior** and document it.
2. **Deviate:** a disabled item with a submenu is neither selected nor opened, like any other disabled item.
3. **Half way:** highlight it, but do not open its submenu (as Windows does).

## Decision

Option 2. A disabled item with a submenu behaves like any other disabled item:

- `BMenuItem::Select(true)` selects only an enabled item; `Select(false)` always deselects, also an item disabled
  while it was selected.
- `BMenuItem::_IsActivated()` (the highlight) requires `IsEnabled()`.
- `BMenu::_SelectItem()` opens the submenu of the selected item only if it is enabled.

This covers every way a submenu opens: the mouse over the item, Right and Down on the item, a click on a menu bar
title, `MenuTracker::Choose()` and `Start()` with an index. The keyboard already skipped disabled items
(`_NextItem()`), and triggers and `Choose()` already refused them. A click on such an item closes the menus without
choosing anything, as on any disabled item (Haiku's `_UpdateStateClose()`).

## Consequences

**Positive:**

- A disabled submenu looks and acts disabled; programs need no workaround.
- One rule for all disabled items; the change is three conditions, without new state.

**Negative:**

- A deliberate deviation from Haiku: a user can no longer look into a disabled submenu to see what it would offer.
  Documented in `MenuItem.h` and in the overview of deviations (`docs/feature-uebersicht.md`, section 25.1).

**Neutral:**

- A disabled title in a menu bar opens no menu either; moving onto it closes the menu that was open.
- Covered by `MenuBarTest.ADisabledSubmenuIsNeitherSelectedNorOpened`.
