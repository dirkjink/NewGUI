# ADR-088: Controllable clock

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-087 (the test kit that advances it), ADR-084 (timestamps and replay), ADR-016 (process-wide
replaceable defaults), ADR-024 (pulse)

## Context

Much in a user interface depends on time: the caret blinks, a tooltip appears after half a second, a held key
repeats, two clicks count as a double click, timers of loopers fire. Asked directly, the system clock makes such
behaviour impossible to test exactly and forces tests to wait real time. The test kit's goals (spec 20.1) are
deterministic tests without waits.

The sources record no alternatives.

## Decision

Rule **T1** (spec 20.3): everything in the toolkit that depends on time — caret blinking, tooltip delay, key repeat
rate, double-click detection, animations, looper timers — **must use the `Clock` interface and must not ask the
system clock**. In test mode the test controls the clock.

The interface (`<ngui/Clock.h>`, PR #30):

| Member | Meaning |
|---|---|
| `Now()`, `Schedule(when, action)`, `Cancel(id)` | times in microseconds, like Haiku's `bigtime_t`; actions never run under the clock's lock and should only send messages |
| `NextTimer()` | when the next timer is due, for the idle check of the test driver (T3) |
| `SystemClock` | real, monotonic time; actions run on a thread of their own |
| `ManualClock` | stands still until `Advance()`; due actions run in time order, each seeing `Now()` at its own time, so follow-up timers fall due correctly |
| `Clock::Default()` / `SetDefault()` | the clock of the process; the test environment installs a `ManualClock` |

`BMessageRunner` takes the clock as a parameter. Later users include `DelayedInvalidate()` on `Clock::Default()`
(PR #206), the window pulse (tested with the test clock, PR #197), `Driver::Advance()` (PR #93) and record and
replay, which timestamps events with the clock and replays on a `ManualClock` (PR #107).

## Consequences

**Positive:**

- Time-dependent behaviour is tested exactly and repeatably without a test waiting a second (overview 2.4).
- `WaitForIdle()` can tell a pending timer from a busy application.

**Negative:**

- Every time-dependent feature must be written against the clock and its scheduled actions, never against the
  system time, and the clock's actions should only send messages.

**Neutral:**

- Deadlines that bound real waits — lock waits in `LooperPort`, socket timeouts of remote control, the driver's
  timeouts — use `std::chrono::steady_clock` in the code; they do not shape what the user sees.
- Recorded in spec 20.3 (T1), overview 2.4 and PR #30.
