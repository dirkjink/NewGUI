# ADR-058: Event-driven menu tracking

**Status:** Accepted  
**Date:** 2026-11-24  
**Deciders:** Maintainer  
**Related:** ADR-057 (the popups the menus open in), ADR-059 (Go() never blocks), ADR-060 (controls track the
same way), ADR-005 (tracking a Go() menu that has a supermenu), ADR-088 (the clock the timers run on)

## Context

Haiku's `BMenuBar::_Track()` and `BMenu::_Track()` run a loop in a thread of their own that polls the mouse and
locks the menu windows; `BMenu::Track()` is public, and scrolling menus wait with `snooze(5000)`. In NewGUI a
window's thread must never wait in a loop, and the menus live in popups that belong to the window (ADR-057).

## Decision

Menus are tracked **event-driven on the window's thread** ("Tracking ereignisgesteuert statt Polling in einem
eigenen Thread", architecture decision for W3b).

- `MenuTracker` replaces Haiku's `_Track()` loops. While tracking runs, the window hands it every mouse event
  from every surface, in screen coordinates, plus the keys. It tracks any root menu: a bar or a standalone
  `BPopUpMenu`.
- Timers run on the `Clock`: the navigation area's time limit of 1 s, and the tick of a scrolling menu, which
  asks for a step every 5 ms instead of `snooze(5000)` (PR #66).
- Keys go to the deepest open menu, otherwise to the bar; in Haiku the app_server gave them to the frontmost
  menu window (PR #54).
- There is **no public `Track()`** (PR #190). A synchronous `Track()` would contradict "Go() is asynchronous",
  and an asynchronous one would duplicate `Go()`; both uses of Haiku's `Track()` (pop-up menus and the bar) exist
  already.
- `BMenu::SetTrackingHook(std::function<bool(BMenu*)>)` replaces Haiku's `menu_tracking_hook` with its `void*`
  state. It is asked while its menu is the deepest open one, after every event and additionally every 50 ms, so
  that a hook checking outside state still ends the tracking.
- `BMenu::AddDynamicItem()` gets `InitialAdd`, then `Processing` while it returns `true`, but never `Abort`: the
  items are added in one go, with no events in between.

## Consequences

**Positive:**

- No tracking thread and no locking of menu windows; the window thread never blocks.
- Tracking is deterministic in tests with `ManualClock` (navigation area, scroller ticks, the 50 ms hook poll).

**Negative:**

- Code that calls `BMenu::Track()` or expects `Abort` from a dynamic item must be changed when porting.
- A tracking hook is polled every 50 ms while menus are open, where Haiku asked it once per loop round.

**Neutral:**

- The navigation area's timestamp is kept as "not set" instead of 0, because a clock can show 0 (`ManualClock`).
- The class documentation of `BMenu` lists the differences.
- Recorded in PR #53, PR #54, PR #66 and PR #190.
