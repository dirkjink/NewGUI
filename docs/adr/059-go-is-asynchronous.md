# ADR-059: Go() never blocks

**Status:** Accepted  
**Date:** 2026-11-24  
**Deciders:** Maintainer  
**Related:** ADR-005 (Go() on a pop-up menu with a supermenu), ADR-058 (event-driven tracking), ADR-061 (the
modal windows BAlert uses), ADR-086 (the print dialogs follow the same pattern)

## Context

In Haiku, `BPopUpMenu::Go()` and `BAlert::Go()` block the calling thread until the user has chosen and return
the chosen item or button index. That stops the calling window until the dialog closes. It contradicts the rule
that no window waits for another, and it can deadlock window threads (overview 4.5, 25.1).

Alternatives:

1. Haiku's blocking `Go()` that returns the item or index.
2. A `Go()` that returns at once and reports the choice later.

## Decision

`Go()` is **asynchronous only** (option 2; "Go() asynchronous only", decision for W3c). A blocking `Go()` that returns
the index does not exist.

```cpp
std::expected<void, Error> BPopUpMenu::Go(gfx::Point where, GoOptions options = {}, DoneFunction done = {});
static std::expected<void, Error> BPopUpMenu::Go(std::unique_ptr<BPopUpMenu> menu, gfx::Point where,
    GoOptions options = {}, DoneFunction done = {});
static std::expected<BMessenger, Error> BAlert::Go(std::unique_ptr<BAlert> alert,
    std::unique_ptr<BInvoker> invoker = nullptr);
static std::expected<BMessenger, Error> BAlert::Go(std::unique_ptr<BAlert> alert,
    std::function<void(int32 which)> done);
```

- **Pop-up menus** (PR #55): `Go()` opens the menu in a popup of the window whose message is being handled
  (Haiku's `LooperForThread()`) and returns at once. The choice arrives through `done` and, with `autoInvoke`,
  through the item's message. `BPopUpOptions` bundles Haiku's arguments `autoInvoke`, `keepOpen` and
  `clickToOpen`. The owning overload destroys the menu after it closed, also when the window closes meanwhile
  (Haiku's `SetAsyncAutoDestruct()`).
- **Alerts** (PR #70): `Go()` is static because the alert, being a window, is handed to its own looper. The
  answer comes as `"which"` in the invoker's message or through the callback, which runs on the alert's thread
  and reports only once.

## Consequences

**Positive:**

- No window waits for a dialog or menu; no deadlocks between window threads.
- Ownership of a self-destroying menu or alert is explicit in the signature.

**Negative:**

- Porting code that uses the returned index must move the follow-up into a callback or message handler.
- `BPopUpMenu::Go()` fails outside a window message, while menus of that window are open, or while the menu is
  open itself.
- Items without a target send to the window that called `Go()` (Haiku: the menu's own window), and the shortcuts
  of a standalone menu are not installed in the window, so they cannot displace those of the menu bar.

**Neutral:**

- The print dialogs `ConfigPage()`/`ConfigJob()` follow the same pattern (PR #124).
- Recorded in PR #55, PR #70 and overview sections 4.5 and 25.1 ("Waiting for dialogs").
