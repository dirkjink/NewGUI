# ADR-022: BLooper::Quit() is virtual

**Status:** Accepted  
**Date:** 2026-12-01  
**Deciders:** Maintainer  
**Related:** ADR-019 (Quit() belongs to the looper's own thread), ADR-057 (the popups that close with the window),
ADR-004 (the end of loopers at the end of Run())

## Context

A window ends its menus, tooltip, drag and popups when it quits. Their done callbacks and `MenusEnded()` may use
the window's subclass, so they must run while the window is still whole. Finding 69 of the defect analysis of
2026-11-30: they ran only in `~BWindow`, on a window whose subclass was already destroyed.

PR #235 fixed the message path: `BWindow::DispatchMessage()` closed menus and popups on `kQuitRequested` and
`kQuitNow`. A direct `Quit()` from window code still left the cleanup to `~BWindow`, because "`BLooper::Quit` is
not virtual; that would need a hook in `Looper.h`". In Haiku, `BLooper::Quit()` is virtual, and "Haiku programs
often override `BWindow::Quit()`".

Options:

1. Keep `Quit()` non-virtual and add a separate hook in `Looper.h`.
2. Make `BLooper::Quit()` virtual, as in Haiku, and override it in `BWindow`.

## Decision

**`BLooper::Quit()` is virtual** (option 2, PR #249):

```cpp
void
BWindow::Quit()
{
	// BLooper's first: it checks the thread
	BLooper::Quit();
	_ClosePopups();
}
```

- `BWindow::Quit()` calls `BLooper::Quit()` first, which asserts that it runs on the looper's own thread, then
  `_ClosePopups()`, which ends the menus, the tooltip and a running drag and closes the popups at once, inside
  the call.
- `BWindow::DispatchMessage()` drops its special cases for `kQuitRequested` and `kQuitNow`; only the check for
  `NotClosable` remains. `BLooper` handles both messages and calls `Quit()`, which is now the window's.
- An override calls the base class's `Quit()` (documented in `Looper.h`).

## Consequences

**Positive:**

- Every path that ends a window (message, `kQuitNow`, direct `Quit()`) closes menus and popups while the subclass
  still exists; the new test `WindowTest.ADirectQuitClosesTheMenusAtOnce` fails without the change.
- Haiku code that overrides `BWindow::Quit()` keeps working.

**Negative:**

- A subclass that overrides `Quit()` and does not call the base class leaves the looper running and the popups
  open.

**Neutral:**

- At the time of the change, no NewGUI code declared its own `Quit()`, so making it virtual hid nothing.
- `Quit()` only marks the loop to end after the current message; queued messages are dropped.
- Recorded in PR #249, completing PR #235 (finding 69 of the defect analysis).
