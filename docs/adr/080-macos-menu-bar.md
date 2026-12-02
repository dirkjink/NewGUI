# ADR-080: macOS global menu bar

**Status:** Accepted  
**Date:** 2026-11-27  
**Deciders:** Maintainer  
**Related:** ADR-072 (the SDL platform), ADR-058 (menu tracking), ADR-064 (the command key on macOS)

## Context

On Haiku a `BMenuBar` lives in its window. On the Mac, menus are not in the window but in the bar at the top of the
screen (overview chapter 8), together with an application menu (About, Services, Hide, Quit). A NewGUI application
written like a Haiku one should still look at home on macOS.

The sources record no alternatives and no reason beyond the platform convention; PR #129 implements it "as
decided".

## Decision

On macOS, the key menu bar of the front window **automatically becomes the global menu bar**, and NewGUI builds the
application menu (PR #129).

- **Platform-neutral model:** a window passes its menus as `SystemMenuItem`s (id, label, separator, enabled, marked,
  shortcut with modifiers, submenu) through `PlatformWindow::SetSystemMenuBar()`; `HasSystemMenuBar()` says whether
  the platform has one. The platform reports back `kSystemMenuInvoked` with the item's `"id"`,
  `kSystemMenusBeginning` and `kSystemMenusEnded`.
- **`BWindow`** syncs the model of its key menu bar after each update and hides the bar in the window. A chosen item
  is looked up by its address and invoked only if it still exists and is enabled. `MenusBeginning()` and
  `MenusEnded()` run for these menus too, and the model is sent again afterwards, so changes made there appear at
  once.
- **Opt-out:** `BMenuBar::SetUsesSystemMenuBar(false)` keeps a bar in its window.
- **macOS** (`CocoaMenuBar.mm`, on SDL's Cocoa windows): `NSApp.mainMenu` is the application menu plus the menus of
  the front window (last focused, else the first). "About" sends `kAboutRequested`; Services, Hide, Hide Others and
  Show All follow; "Quit" goes through `terminate:`, which SDL passes on as a quit request. Key equivalents are
  set in lower case with Cmd and the other modifiers, since an upper-case letter means Shift to Cocoa. Menus of the
  same shape are updated in place, so an open menu stays open. A closed window's menus leave the bar with it.
- The headless platform offers a dummy system menu bar for tests (`Options::systemMenuBar`).

## Consequences

**Positive:**

- Applications get the Mac's menu bar without code of their own; the in-window bar stays available per bar.
- The model is platform-neutral, so the logic in `BWindow` is tested headless.

**Negative:**

- Only macOS implements it; the Cocoa code can be compiled and run only in CI.

**Neutral:**

- Recorded in PR #129, `toolkit-gesamtumfang.md` row P3 and overview chapter 8.
