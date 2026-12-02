# ADR-065: The menu key opens the context menu

**Status:** Accepted  
**Date:** 2026-11-29  
**Deciders:** Maintainer  
**Related:** ADR-064 (the Command key mapping and HID key codes), ADR-059 (the asynchronous pop-up menus a
context menu uses)

## Context

Haiku has a Menu-key modifier (`B_MENU_KEY`) that shortcuts can use. On Windows and the Linux desktops, the Menu
key of a PC keyboard and Shift+F10 open the context menu of the active element instead.

Alternatives:

1. Haiku's `B_MENU_KEY` as a shortcut modifier.
2. The Menu key and Shift+F10 open the context menu, "wie unter Windows und den Linux-Desktops".

## Decision

The Menu key and Shift+F10 open the context menu (option 2); Haiku's `B_MENU_KEY` modifier is not provided.

- New hook `BView::ContextMenuRequested(where)`. On the Menu key or Shift+F10 the window asks the focus view first,
  then its parents, until one shows its context menu and returns `true`. `where` is the centre of the asked view's
  bounds. If no view answers, the key goes to the focus view as before.
- Shift+F10 counts only without Command, Control and Option; Command+Shift+F10 is handled as a shortcut first, as
  in Haiku.
- `BTextView` shows Haiku's context menu (Undo, Redo, Cut, Copy, Paste, Select all) below the caret at the end of
  the selection, or in the middle of the view if the caret is out of sight; this applies to `BTextControl` too.
- Key codes in `"key"` are USB HID codes like SDL's scancodes: `keys::kMenuKeyCode` (0x65) and
  `keys::kF10KeyCode` (0x43).

## Consequences

**Positive:**

- Context menus are reachable without a mouse, as users of Windows and Linux expect.

**Negative:**

- Ported code that uses `B_MENU_KEY` in shortcuts has no equivalent.

**Neutral:**

- Listed as a deviation in overview 25.1 ("Menü-Taste").
- The real Menu key was not tested on hardware; SDL reports it as `SDL_SCANCODE_APPLICATION`, which is 0x65.
- Recorded in PR #179 and overview sections 5.2 and 25.1.
