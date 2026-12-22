# ADR-087: Headless platform and application test kit

**Status:** Accepted  
**Date:** 2026-11-22  
**Last updated:** 2026-12-22  
**Deciders:** Maintainer  
**Related:** ADR-088 (the controllable clock), ADR-072 (the SDL platform it stands in for), ADR-084 (replay),
ADR-089 (snapshot references), ADR-090 (snapshot API and layout checks), ADR-142 (versions)

## Context

Automated UI tests are notoriously painful: they need a screen, depend on fonts and the desktop, wait with fixed
pauses for animations and still fail at random (overview 21.1). CI machines have no screen. The specification
(chapter 20, 2026-11-22) sets the goals: tests run without screen, window system and GPU; they are deterministic;
input takes the same path as real input; there are no waits, synchronisation is by the toolkit's idle state. It
places the test kit deliberately in phase 1, because the toolkit needs headless operation, `WaitForIdle()`,
screenshots and layout snapshots for its own tests (spec 23.4), and it offers the kit to applications, not only to
the toolkit.

The sources record no alternatives.

## Decision

### Headless platform (PR #92)

- `HeadlessPlatform` is public in the core library: windows on a virtual screen of adjustable size and scale, each
  keeping its last frame; a virtual clipboard; file dialogs answered by a placeholder (cancelled unless
  `SetFileDialogAnswer()` says otherwise), later also notifications, system drags, stacking order, a dummy system
  menu bar and a simulated screen reader.
- It is chosen through the `PlatformRegistry` with priority −1, so **only by name** (`UsePlatform("headless")`,
  `NGUI_PLATFORM=headless`): a program without a screen should not silently run invisibly.

### Driver (PR #93)

- `ngui::test::Driver` (`<ngui/test/Driver.h>`, library `ngui::testkit`) runs the application headless on its own
  thread. `Click`, `ClickAt`, `Drag`, `Scroll`, `Type` and `Key` send **the same messages as `SdlEvents.cpp`**
  (rule T2), so target finding, focus, event masks and mouse tracking are tested too.
- **`WaitForIdle()`** (rule T3) returns when no looper has a message queued or in hand, the platform has no work and
  no timer of the clock is due; layout and drawing run as messages and are included. Idle counts only if an activity
  counter did not change during the whole check, otherwise a message travelling between loopers would be missed. On
  timeout, a report says which looper handles what.
- Queries (`Find<T>()`, `FindByLabel`, `FindByPath`, `Frame()`, `Value()` …) run on the window's thread through
  `RunOnLooper()`. `TestEnvironment` sets a `ManualClock`, English and light colours; `Advance()` moves the clock.

### Built on its own (PR #233)

CMake option `NGUI_BUILD_TESTKIT` builds `ngui::testkit` and `ngui::testkit_main` alone, defaulting to
`NGUI_BUILD_TESTS`; an application using `add_subdirectory()` no longer has to build NewGUI's whole test suite.

### What is promised (2026-12-22)

- `ngui::test` (`Driver`, its references, the snapshot macros) is API like the rest: ADR-142 applies.
- The calls of `HeadlessPlatform` and `HeadlessWindow` that inspect or simulate (those that override nothing of
  `platform::extension`) and the declarations of `private/` headers exported for the test kit are for the test kit
  of the same version. They may change with any minor version, also after 1.0. An application tests through
  `ngui::test`.

## Consequences

**Positive:**

- Tests of the toolkit and of applications run in CI without a display, deterministically and without sleeps.
- Every NewGUI application can run headless with `NGUI_PLATFORM=headless`.

**Negative:**

- Host dialogs are replaced by placeholders and not tested; GPU deviations are covered only by conformance stage G
  (spec 20.10).
- Menus and tooltips are reached only with `ClickAt()` on their popup windows; the search covers a window's view tree.
- SDL-specific behaviour still needs its own tests (offscreen driver, Xvfb).

**Neutral:**

- Spec 20.4 listed five idle conditions where PR #93 checks three (layout and drawing come as messages), and 20.9
  named a Catch2 adapter that does not exist; PR #271 (2026-12-02) corrected both.
- Recorded in spec chapter 20 and 23.4, overview chapters 14.3 and 21, PR #92, PR #93 and PR #233.
