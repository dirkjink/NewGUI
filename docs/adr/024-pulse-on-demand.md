# ADR-024: Pulse only while a view needs it

**Status:** Accepted  
**Date:** 2026-11-29  
**Deciders:** Maintainer  
**Related:** ADR-016 (the clock that times the pulse), ADR-020 (the application's own pulse)

## Context

Haiku sends `B_PULSE` to a window's views at a pulse rate (500 ms by default) once a view with
`B_PULSE_NEEDED` is attached; `BTextView` carries that flag by default because its caret blinks in `Pulse()`.

In NewGUI, `BViewFlag::PulseNeeded` was documented but had no effect until PR #197, and `BTextView` blinks its
caret with its own `BMessageRunner` (PR #59) and does not override `Pulse()`. PR #197 noted the consequence of
copying Haiku's default: every window with a text field would get a pulse twice a second that does nothing, and
asked whether to drop the flag from `BTextView`, which "would deviate from Haiku's default".

## Decision

**A window pulses only while one of its views needs it** (PR #197):

- `BWindow::SetPulseRate()`/`PulseRate()` with `BView::Pulse()`, 500 ms by default as in Haiku; 0 stops it.
- As in Haiku, the pulse starts when a view with `BViewFlag::PulseNeeded` is attached or gets the flag.
- Unlike Haiku, it **stops again as soon as no view has the flag**: "so a window does not wake up for nothing".
- The window's popups get the pulse too.

**`BTextView` does not set `PulseNeeded`** (PR #199): the default flags of both constructors are only `WillDraw`.
A subclass that needs `Pulse()` sets the flag itself, like any other view. The class documentation states the
deviation.

## Consequences

**Positive:**

- Windows without a pulsing view, including every window that only has text fields, do not wake up periodically.
  The test `WindowPlacementTest.TextViewsNeedNoPulse` shows no pulse in 2 s, and 2 pulses in 1 s once the flag
  is set.

**Negative:**

- Two documented deviations from Haiku: the window pulse stops when no view needs it, and a ported `BTextView`
  subclass that relied on `Pulse()` must set the flag itself.

**Neutral:**

- The application's own pulse is not affected: `BApplication` still pulses every 0.5 s from `ReadyToRun()` on,
  as in Haiku, until `SetPulseRate(0)` (PR #31).
- Recorded in PR #197 and PR #199.
