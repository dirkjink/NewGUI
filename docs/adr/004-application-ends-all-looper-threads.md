# ADR-004: BApplication ends all looper threads before Run() returns

**Status:** Accepted  
**Date:** 2026-12-01  
**Deciders:** Maintainer  
**Related:** ADR-002 (the main-thread wait it uses), ADR-003 (the same end of Run())

## Context

Loopers run on detached threads. The thread destroys its looper and signals `Finish()` to anyone waiting in
`WaitForLooperQuit()`, but only afterwards does it run its `thread_local` destructors, e.g. a view's cached
`shared_ptr<const ControlLook>`. Open question Q10 of the defect analysis: if `main()` returns meanwhile, those
destructors run concurrently with the destruction of static objects and with the `dlclose()` of look plugins,
which can crash at exit. Loopers the program never quits keep running into the same teardown.

Haiku has no such window: its loopers end with the team. `BApplication::Run()` there quits the windows only.

Options:

1. **BApplication waits for all:** at its end the application makes sure every looper thread is really gone.
2. **The program's job:** document that all loopers must be quit and awaited before `main()` returns.

## Decision

**BApplication waits for every looper thread** (option 1), at the end of `Run()` — after the windows are quit
and before the platform is released, where the main thread's platform work still runs (ADR-002) and the
platform still exists.

- `LooperThreads` (`src/LooperPort.h`) registers each looper thread before it starts. The first statement on
  the new thread creates a function-local `thread_local` guard; created first, it is destroyed last, after the
  thread's other `thread_local` objects, and only then deregisters the thread. The registry is never freed, so
  it stays valid during static destruction.
- `LooperThreads::QuitAll()` sends `kQuitNow` to every looper still running — also those the program never
  quit, and those started while it waits — and waits until their threads are gone. A looper still running after
  10 s is named on stderr, and `Run()` returns anyway.

Waiting only for loopers that were already quitting was rejected: it would leave exactly the loopers the program
forgot running into the teardown.

## Consequences

**Positive:**

- Programs need nothing extra before `main()` returns, as in Haiku; the regression test saw both loopers'
  `thread_local` cleanup finished (0 of 2 without the change).
- Plugin unloading and static destruction no longer race with looper threads.

**Negative:**

- **Behaviour change:** `Run()` now quits remaining loopers with threads of their own (`Quit()` without
  `QuitRequested()`); before, it quit the windows only. A looper that relied on running past `Run()` no longer
  does.
- `Run()` can take up to 10 s longer when a looper does not end, with a diagnostic.

**Neutral:**

- Loopers without a thread of their own (the application itself) are not affected.
- Implemented in PR #265, together with ADR-003.
