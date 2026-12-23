# ADR-019: The thread owns its looper; other threads hold messengers

**Status:** Accepted  
**Date:** 2026-11-23  
**Deciders:** Maintainer  
**Related:** ADR-002 (waits on the main thread that this model needs), ADR-004 (the end of all looper threads),
ADR-020 (the application's loop on main), ADR-022 (Quit() on the looper's thread), ADR-057 (popups on their
window's thread), ADR-059 (no blocking Go())

## Context

As in BeOS and Haiku, every NewGUI window is a looper with a thread of its own, so that a busy window does not
stop the others. Haiku lets any thread lock a foreign looper and change it directly: `LockLooper()`,
`BMessenger::Target()`/`LockTarget()`, loopers created with `new` and deleting themselves in `Quit()`. That
makes concurrent access to a window's views possible and leaves pointers that dangle once the looper is gone.

`CONVENTIONS.md` section 3 rule 4 sets the rule for NewGUI: "Across window boundaries, work is done exclusively
with messages. No access to views of foreign windows, no locking from outside." The overview (2.2) gives the
reason: no concurrent access to the same data and "no hard-to-find errors that occur only sometimes".

## Decision

**The thread owns its looper; other threads hold only messengers** (PR #29, CONVENTIONS rule 4, G3):

```cpp
BMessenger looper = *BLooper::Run(std::make_unique<MyLooper>());
looper.SendMessage(kMyCommand);                        // asynchronous
looper.SendMessage(BMessage(kAsk), &reply, 1s);        // synchronous, with a deadline
looper.SendMessage(kQuitRequested);                    // asks QuitRequested()
```

- `BLooper::Run(std::unique_ptr<BLooper>)` hands the looper to its thread and returns a `BMessenger` to it. The
  thread destroys the looper when its loop ends; there is no `new` and no `delete this`.
- `Quit()`, `Lock()`, `AddHandler()`, `PostMessage()` and `SetPreferredHandler()` belong to the looper's own
  thread or to the time before `Run()`; elsewhere a debug assertion stops. Other threads end a looper with
  `kQuitRequested`.
- `LockLooper()`, `BMessenger::Target()` and `LockTarget()` do not exist.
- A `BMessenger` is a value with a weak reference to the queue: after the looper's end, sending gives `NotFound`,
  never a dangling pointer. A synchronous send to one's own looper gives `InvalidArgument`; a sender waiting for
  a reply to a message that is destroyed gets `kNoReply`.
- Windows are referenced by messenger, not by `BWindow*`: `BApplication::Windows()` and `WindowAt()`
  (PR #37, PR #196), `BWindow::SendBehind(const BMessenger&)` (PR #200), `AddToSubset()`/`RemoveFromSubset()`
  (PR #209). `BApplication::QuitRequested()` asks the windows synchronously through their messengers, in order of
  creation, where Haiku uses `Lock()` (PR #37).

**`BLocker` is new code on standard primitives** with Haiku's semantics (PR #27): recursive with an owner thread,
`LockWithTimeout(std::chrono::microseconds)` returning `std::expected<void, Error>` with deadlines on
`steady_clock`, `std::thread::id`, usable with `std::scoped_lock`. Haiku's semaphore, benaphore option and `Sem()`
are dropped ("a free lock is always cheap"); `BAutolock` stays because, unlike `std::scoped_lock`, it can say
whether it got the lock and release it early. Unlocking without owning asserts in debug builds and is ignored in
release builds.

## Consequences

**Positive:**

- No thread touches another window's views; a messenger never dangles.
- Ownership of every looper is visible in the code that starts it.

**Negative:**

- Porting Haiku code changes every place where loopers and windows are created and ended, and every API that
  passed a `BWindow*`.
- Synchronous waits across loopers can still deadlock where one side waits for the other; ADR-002 and ADR-059
  deal with the cases found.

**Neutral:**

- `BMessenger::IsTargetLocal()` is always `true`: messengers only reach loopers in the process.
- Recorded in PR #27, PR #29, PR #37, PR #196, PR #200, PR #209, `CONVENTIONS.md` section 3 rule 4 and the
  overview 2.2.

## Addendum: a looper has no lock (2026-12-23)

`Looper` had kept Haiku's `Lock()`, `Unlock()` and `IsLocked()` and held a `Locker` while it dispatched a message. Since
`lock()` refused every thread but the looper's own, nothing could ever wait for that lock. No program called the three
functions (searched: NewGUI, its demo, CapitalBe, Beezer and the macOS look). They are gone, with the lock itself.

A program that called `lock()` on the looper's own thread drops the call: the thread already has the looper to itself.
Data that several threads share needs a `Locker` of the program's own (ADR-002).
