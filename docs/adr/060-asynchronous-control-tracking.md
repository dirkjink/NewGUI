# ADR-060: Controls track the mouse asynchronously

**Status:** Accepted  
**Date:** 2026-11-23  
**Deciders:** Maintainer  
**Related:** ADR-058 (menus are tracked the same way), ADR-088 (the clock that drives repeats), ADR-012 (how the
deviation is marked in ported code)

## Context

Haiku's controls offer two ways to follow the mouse while a button is held. Without the window flag
`B_ASYNCHRONOUS_CONTROLS`, `MouseDown()` runs a loop that polls `GetMouse()` until the button is released, and
some controls `snooze()` before invoking; with the flag, the control follows `MouseMoved()`/`MouseUp()` events.
A polling loop blocks the window's thread for as long as the user holds the button.

The sources name no alternative beyond Haiku's own two modes; keeping the synchronous mode as an option was not
taken.

## Decision

All controls **always** track the mouse as with `B_ASYNCHRONOUS_CONTROLS`: "der Fenster-Thread wartet nie in einer
Schleife". There is no `snooze()` before invoking.

- Introduced with `BControl`/`BButton` (PR #44) and `BCheckBox`/`BRadioButton` (PR #45); `BSlider` follows the
  mouse asynchronously (PR #46); `BChannelSlider` and `BPictureButton` carry the same marked deviation in code.
- Where Haiku used a thread or a sleep for repetition, NewGUI uses messages on the `Clock`: the scroll bar's
  repeat of a held arrow (300 ms, then every 25 ms, as Haiku's repeater thread) is a `BMessageRunner` (PR #48).
- The code marks each place `// NewGUI: always as with B_ASYNCHRONOUS_CONTROLS`, and the class documentation of
  the controls names the difference.

## Consequences

**Positive:**

- A held button never blocks the window's thread; other messages to the window keep flowing.
- Repeats and drags are testable with `ManualClock`, without threads.
- Consistent with the event-driven menu tracking.

**Negative:**

- Ported code that relies on a synchronous `MouseDown()` loop with `GetMouse()` must be rewritten around
  `MouseMoved()`/`MouseUp()`.
- `BSlider::SetSnoozeAmount()` is only stored; it has no effect (overview 25.2).

**Neutral:**

- Recorded in PR #44, PR #45, PR #46 and PR #48.

## Addendum: how a press ends (2026-12-23)

A press ends with the release, or when the control leaves its window: no release reaches a view that is in no window.
`Control::detached_from_window()` ends the tracking and calls the private hook `cancel_press()`, in which a control
takes back what the press shows; it sends no message. A control that is disabled during a press does not act on the
moves that follow.
