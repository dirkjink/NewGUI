# ADR-003: Platform calls from any thread are safe at any time

**Status:** Accepted  
**Date:** 2026-12-01  
**Deciders:** Maintainer  
**Related:** ADR-002 (the main-thread wait it uses), ADR-004 (the same end of Run())

## Context

Some NewGUI functions may be called from any thread: `BApplication::SetColorScheme()` (through
`detail::ApplyColorScheme()`), `BNotification::Send()`, the clipboard, the file panel, alerts, menus and
tooltips (`ScreenFrame.h`), the cursor. They reach the platform through `platform::Current()`, which returned a
raw pointer. At its end, `BApplication::Run()` reset that pointer, and `~BApplication` destroyed the platform.

Open question Q9 of the defect analysis: a call that fetched the pointer just before the reset used the
destroyed platform, or waited for ever in `OnMain()` because the main thread no longer ran queued work.
`Platform.h` limited the pointer to "while Run() runs", but nothing in the any-thread APIs said so, and a program
that sends a notification while shutting down cannot avoid the race.

Options:

1. **Allowed any time:** the calls hold the platform while they run and become harmless once it is gone.
2. **Only during Run():** document it as a programming error and change no code.

## Decision

The any-thread calls are **safe at any time** (option 1).

- An internal RAII type `detail::PlatformUse` (`src/ApplicationPrivate.h`) takes the platform under the
  application's lock and counts itself; its destructor releases the count. Every internal caller of
  `platform::Current()` uses it; `platform::Current()` itself stays as it is.
- At its end, `Run()` withdraws the platform first: new calls get none and do nothing, or return
  `ErrorCode::NotSupported` (`BNotification::Send()`, `BFilePanel::Show()`).
- `Run()` then waits for the calls still running through `WaitServingWork()` (ADR-002), so their `OnMain()` work
  is served and they finish. After 10 s it reports on stderr and keeps waiting: the platform is never destroyed
  under a running call.

The documentation of `platform::Current()`, `SetColorScheme()` and `BNotification::Send()` states the rules.

## Consequences

**Positive:**

- No use-after-free and no hang for calls racing with the end of the application; without the change the
  regression test crashed deterministically (SIGSEGV in `AccentColor()` on the destroyed platform).
- Programs need no shutdown choreography for these calls.

**Negative:**

- `Run()` can take longer to return while a call from another thread is still in the platform.
- A small counter and lock on every platform call.

**Neutral:**

- `platform::Current()` keeps its raw pointer for the thread that runs the application; only NewGUI's own
  any-thread functions hold the platform.
- Implemented in PR #265, together with ADR-004.
