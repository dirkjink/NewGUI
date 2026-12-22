# ADR-004: BApplication ends all looper threads before Run() returns

**Status:** Accepted  
**Date:** 2026-12-01  
**Last updated:** 2026-12-19  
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

### The end of `run()` as one bounded wait (2026-12-19)

The decision above bounded only `quit_all()`. The step before it, which quits the windows that ran, still waited
for each window without a limit and without a diagnostic, so a window blocked in a hook held the end of the
process for good and the bounded wait was never reached. Since then the end of `Application::run()` is, in this
order:

1. **The windows that ran** are sent `quit_now`, one after the other, and each is waited for.
2. **Every other looper thread** is sent `quit_now` by `LooperThreads::quit_all()`, which waits until all looper
   threads have ended, the windows' included.
3. **The platform's callers** (ADR-003) are waited for, then the platform goes with the application.

Steps 1 and 2 share **one patience of 10 s**, counted from the end of the application's loop. A thread that has
not ended by then, a window's as any other's, is named on stderr by the one diagnostic of `quit_all()`, and
`run()` goes on and returns. Step 3 keeps its own wait without a limit, reported after 10 s (ADR-003).

The windows keep their turn before the other loopers, instead of leaving all the waiting to `quit_all()`: a window
may still need a looper of the program as it quits (a worker it asks to save), and that looper must not have been
quit already.

`Application::run()` carries this statement in the API reference; the class descriptions of `Application` and
`Looper` refer to it.

**Not part of the sequence: the timer thread of `SystemClock`.** It is owned by `SystemClock::instance()`, a
function-local static, whose destructor drops the pending timers and joins the thread when the static objects of
the process are destroyed, after `main()` returned. `run()` does not end it, because the clock is the process's
and not the application's: timers may be scheduled before an application exists and after it has gone. A timer
that fires in between sends to a looper that is gone, which fails with `not_found`.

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
- A window that takes the whole patience leaves none for the loopers after it: they are quit, and named with it
  unless they ended at once (2026-12-19).
- The guarantee "its `thread_local` objects destroyed" rests on the guard being destroyed last. Where one list per
  thread orders the destructors of all modules (the Itanium C++ ABI: Linux, macOS), that holds for every module.
  Where each module runs the destructors of its own `thread_local` objects, as MSVC's runtime does, the guard is
  last only within libngui: with a shared libngui, the `thread_local` objects of the program and of a look plugin
  are not ordered against the end of the count by this mechanism. Two tests check it on every platform, with MSVC also
  as DLLs (preset `shared-msvc`): `ApplicationTest.ItsEndWaitsForTheThreadsOfLoopers` for objects of the program and
  `ThreadModuleTest.TheObjectsOfAModuleAreGoneWhenTheApplicationEnds` for those of a module loaded at run time
  (2026-12-22).

**Neutral:**

- Loopers without a thread of their own (the application itself) are not affected.
- **Behavior change (2026-12-19):** a window that does not end no longer holds `run()` for ever; it is named and
  left running, as every other looper was since this decision.
- Implemented in PR #265, together with ADR-003.
