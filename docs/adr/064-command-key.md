# ADR-064: Command key mapping

**Status:** Accepted  
**Date:** 2026-11-23  
**Deciders:** Maintainer  
**Related:** ADR-065 (the Menu key, the other keyboard deviation), ADR-072 (the SDL3 platform that translates
keys), ADR-080 (the macOS global menu bar)

## Context

Haiku's shortcuts use the Command modifier. On PC keyboards Haiku's default keymap puts Command on **Alt**, Control
on Ctrl and Option on the Windows/Super key, so copying is Alt+C. Users of Windows and Linux expect Ctrl+C; Haiku's
keyboard preferences offer to swap the keys for them. On Mac keyboards Command is the Cmd key.

SDL3 reports the physical modifiers; NewGUI must map them to Haiku's `BModifier` bits. The sources record no
alternative weighed against keeping Alt as the default; the switch to Ctrl is offered as an option, not as the
default.

## Decision

The **Command key is Alt by default**, as in Haiku's keymap, and Ctrl can be selected:

| Keyboard | Command | Control | Option |
|---|---|---|---|
| PC, `BCommandKey::Alt` (default) | Alt | Ctrl | Super/Windows |
| PC, `BCommandKey::Control` | Ctrl | Alt | Super/Windows |
| Mac (setting has no effect) | Cmd (`SDL_KMOD_GUI`) | Ctrl | Option (`SDL_KMOD_ALT`) |

- `BApplication::SetCommandKey(BCommandKey)` / `CommandKey()` and the environment variable
  `NGUI_COMMAND_KEY=alt|ctrl`, read at start. The value lives in a `std::atomic`, because the platform reads it on
  the main thread and menus read it on window threads; it applies to keys pressed afterwards.
- `sdl3::Modifiers()` applies the mapping on both the key and the mouse path.
- Menus show the symbol of the key that really is Command or Control; NewGUI adds a ⌘ symbol (17 × 11, as wide as
  "Alt") for Mac keyboards.
- Window shortcuts follow Haiku's `_HandleKeyDown()`: Command+W/X/C/V/A, Command+Q straight to the application;
  the window keeps Command keys even without a matching shortcut.

## Consequences

**Positive:**

- Haiku's convention holds by default, and users of other systems can switch with one call or variable.
- On a Mac, Cmd works for every shortcut, also those without an entry in the global menu bar.

**Negative:**

- The default surprises users of other systems ("eine Gewohnheit aus Haiku, die Benutzer anderer Systeme
  überraschen kann", overview 25.2).
- The Ctrl symbol is 5 pixels wider than Alt, so switching changes menu widths.

**Neutral:**

- Key codes in `"key"` are USB HID usages (= SDL scancodes); `"bytes"` carries the typed text, and letters with
  modifiers carry their keycode's character so shortcuts are found (PR #33, PR #54).
- Recorded in PR #33, PR #51, PR #54, PR #218, PR #219 and overview sections 4.3 and 25.2.

## History

- **2026-11-23 (PR #33):** Alt → Command, Ctrl → Control, Super → Option on all systems.
- **2026-11-30 (PR #218):** Ctrl selectable as Command on Windows and Linux; default stays Alt.
- **2026-11-30 (PR #219):** fix for macOS. The first mapping made Cmd the Option key and Option the Command key,
  contrary to `BModifier`'s documentation; Cmd+C in a text field typed "c". Since then Cmd is Command on Macs.
