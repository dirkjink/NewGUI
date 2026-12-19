# ADR-002: Waits on the main thread serve the platform's work

**Status:** Accepted  
**Date:** 2026-12-01  
**Last updated:** 2026-12-19  
**Deciders:** Maintainer  
**Related:** ADR-003 (calls from other threads that rely on this), ADR-004 (the end of Run() that waits this way)

## Context

Every BLooper and BWindow runs on a thread of its own; the main thread runs `BApplication::Run()` and, on the SDL
platform, all of SDL: windows are created there, the clipboard is read there. A window thread that needs the
platform queues work for the main thread and waits for it (`OnMain()`).

That is a deadlock whenever the main thread itself waits for that window. Haiku does not have this problem: its
app_server is a separate process with threads of its own. The defect analysis of 2026-11-30 confirmed it by
execution (findings 1, 10, 36): quitting a window whose `QuitRequested()` shows a BAlert hung the application.

PR #240 introduced `WaitingWork`: a thread-local hook that `BApplication::Run()` sets on the main thread
(`platform->RunQueuedWork()`), served every 5 ms by the waits for a reply, for a looper's end and for
BClipboard's lock. That left every other wait open, e.g. the main thread taking a BLocker that a window holds
while it creates a platform window.

Options:

1. Make each known wait site serve the work, one by one.
2. Serve it centrally, in BLocker itself.

## Decision

**Every wait for a BLocker serves the platform's queued work** when the waiting thread has a `WaitingWork` (only
the main thread of a running application has one). The sliced wait moved from `LooperPort.cpp` into
`LooperPort.h` as `WaitServingWork()`:

```cpp
template<typename Lock, typename Predicate>
bool WaitServingWork(std::condition_variable& condition, Lock& lock,
	std::chrono::microseconds timeout, Predicate predicate);
```

Without a `WaitingWork` it waits exactly as before; with one, it runs the work every `WaitingWork::kSlice`
outside the lock. `BLocker::LockWithTimeout()` waits through it, and `BClipboard::Lock()` lost its own copy.

`BLooper::Lock()` from a foreign thread stays a programming error ("send a message"); the case this covers is a
lock that an application shares between its main thread and windows, as Haiku programs guard their data.

## Consequences

**Positive:**

- One place covers every BLocker, including locks applications create themselves.
- The documented difference to Haiku lives in BLocker's class documentation, where users look.

**Negative:**

- Platform work can now run nested inside any lock wait on the main thread; that work must not assume it runs
  at the top of the event loop (the reply and looper-end waits already required this). It runs with the locks
  the main thread holds at that moment.

**Neutral:**

- Threads other than the main thread are unaffected: they have no `WaitingWork`.
- A wait with a zero timeout is no wait and serves no work: `Locker::try_lock()` and a lock with a timeout of 0
  return at once (since 2026-12-19; before, a zero timeout ran the queued work once).
- Implemented in PR #250, test corrected in PR #252 (the first test locked a looper from another thread, which
  the Docs workflow's assertions rejected).
