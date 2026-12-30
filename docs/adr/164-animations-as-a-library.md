# ADR-164: Animations are a library of their own

**Status:** Accepted  
**Date:** 2026-12-30  
**Deciders:** Maintainer  
**Related:** ADR-050 (immutable looks), ADR-052 (look plugins, which have a copy of the toolkit), ADR-088 (the clock
tests control), ADR-152 (order of the areas), ADR-154 (a library a program opts in to), ADR-163 (switches at run time
and in the system)

## Context

A look gets the state of a control, not the course of time, so every change shows at once. 45 of the looks in
NewGUI-Looks name this as a limit
([analysis of 2026-12-30](../assessment/LOOK_DIFFERENCES-2026-12-30T15-56-44.md), section 7). 17 miss transitions
between states, 28 a progress bar that moves while its end is not known.

Four things are wanted (maintainer, 2026-12-30):

- **The core runs without animations.** They must not make it more complex than needed.
- **Animations can be tested without the core**, without a window, a look or a message loop.
- **They can be extended later** without touching the core for each new curve or duration.
- **They can be switched off while a program runs**, and the desktop's setting to reduce motion comes first.

Options:

1. **In the core**, as the fading of overlay scroll bars is today. Each widget would hold its own times and curves.
2. **A library like `ngui::remote`**, written against the core. The core stays free of it, but its tests need the core.
3. **A library in two parts**: an engine that knows only the standard library, and a connection to the core.
4. **A build option** of the core. It makes two variants of the core that behave differently (rejected in ADR-154).

## Decision

**Animations are the library `ngui::animation`, in two parts** (option 3). A program links it and calls
`ngui::animation::install()` before it makes its `Application`. Without both, everything looks as it does today.

| Part | Where | Knows |
| --- | --- | --- |
| Engine | `ngui::animation` | the standard library only |
| Connection: `install()` and the switches | `ngui::animation` | the engine and the core |
| `AnimationServices`, the widgets, `ControlLook` | `ngui::ngui` | nothing of the library |

### The engine

It calculates and does nothing else: from a start, a target, a duration and a curve it gives the value at a moment.

- **Time is an argument** (`std::chrono`). The engine asks no clock, starts no thread and has no global state.
- **A transition can change its target on the way.** It goes on from the value it has, so a control the mouse leaves
  early turns back without a jump.
- **A cycle** gives a phase from 0 to 1 that repeats, for what has no end.

**Rule:** a file of the engine includes nothing of `libngui/` but the engine. **Enforced at:** the engine is an object
library that does not link `ngui::ngui`, its unit tests link only that, and `check-area-order.py` checks its includes.
It is not installed on its own; for a program there is one library.

### What the core has

- **An interface**, `details::AnimationServices`, empty without the library, as `details::RemoteServices` is. The core
  asks it for a running change of a kind (a state, a press, a cycle) and for the value at a time. The kind says what
  happens in the user interface; duration and curve belong to the library.
- **A few lines in each widget that takes part**: tell the change, ask for the value, ask for the next frame with
  `View::delayed_invalidate()`. The widget owns the change, so it ends with the widget.
- **`look::Motion`**, which carries the values to the look (next section).
- **One method of `ControlLook`** for a bar without a known end, with a default that draws its still picture (L8).
- **"End not known" as a state of `StatusBar`.** It says something about the task, not about movement, and exists
  without the library.

### What the look gets

The library calculates, the widget passes the values on, the look draws them. They travel together in the `DrawContext`,
as `font` and `materials` do, so the methods of `ControlLook` keep their parameters:

```cpp
struct Motion {
  // How far each state is reached, 0 to 1.
  float hover;
  float clicked;
  float activated;
  float focused;
  // For what has no end: 0 to 1, again and again.
  float phase;
  // The last press: where, in the view's coordinates, and how far what it started is.
  struct Press {
    gfx::Point where;
    float progress;
  };
  std::optional<Press> press;
};

struct DrawContext {
  // ...
  const Motion* motion = nullptr;  // nullptr: nothing moves, the flags say it all
};
```

- **A look that ignores `motion`** draws the end state from its flags, as today.
- **One value for each state**, not one progress from an old state to a new one: the mouse can enter a control while its
  focus still fades in, and each goes on for itself.
- **The point of the press is there from the start**, although no look measured so far needs it: the waves of Materia's
  GTK theme start in the middle of a control and need the progress only. A look with waves from the point of the press
  then needs no change to the core.

**Rule:** the look never asks the library. A look plugin has its own copy of the toolkit, in which nothing is installed
(ADR-052).

### Switching it off

As for sounds (ADR-163), something moves only if nobody says no:

| Who | How |
| --- | --- |
| The developer | does not link or install the library |
| The user, in the program | `animation::set_enabled(false)`, which the program puts behind its own setting |
| The user, from outside | the environment variable `NGUI_ANIMATION=0` |
| The user, in the desktop | the setting to reduce motion; `set_enabled(true)` does not override it |

- **At any time, from any thread.** A change takes effect while the program runs: what is moving goes to its end state,
  a bar without a known end stands still, and no further frame is asked for. Switched on again, the next change moves.
- **Where the desktop's setting cannot be read**, it counts as not set.
- **Reading it is the platform's task**, not the engine's: "Animation effects" on Windows
  (`SPI_GETCLIENTAREAANIMATION`), "Reduce motion" on macOS (`accessibilityDisplayShouldReduceMotion`), on Linux the
  settings portal, which the accent color comes from. Which key desktops offer there has to be checked when it is built.

### How it is tested

| What | Needs | How |
| --- | --- | --- |
| Engine: curves, turning back, cycles, extreme times | the engine only | unit tests that pass the time |
| Widgets and looks at a given progress | the core only | a stand-in for `AnimationServices` that returns fixed values |
| Both together, with each switch | core and library | functional tests with `ManualClock` |
| Nothing changes without the library | the core only | the existing tests and snapshots |

## Consequences

**Positive:**

- A program that does not opt in has no movement, no timers for it and nothing to switch off.
- Mistakes in the calculation show in tests that need neither a window nor a font.
- New curves and durations change the library only. A new effect that gets by with the values of `Motion`, such as a
  glow, a sliding thumb or a wave, changes only the look that draws it.
- A look plugin takes part without linking the library.

**Negative:**

- The core is not free of the subject: the interface, the calls in the widgets and `Motion` stay there. An effect that
  needs a value `Motion` does not have, such as the path of the mouse during a press, still changes the core and the
  version of the look interface. So does a widget that has not taken part before.
- Widgets keep the point of the last press, also for looks that do not use it.
- The saving in size will be small, since the engine is.
- Three places have to fit together (engine, connection, core), where option 1 would have one.
- Each frame of a transition records its view anew. For large views on the CPU backend this has to be measured.

**Neutral:**

- The library has no third-party code. It is always built and needs no option and no vcpkg feature.
- The fading of overlay scroll bars stays in the core. Programs without the library would lose it otherwise. The
  switches above do not concern it.
- A bar without a known end shows an even pattern over its whole length while nothing moves, so that it cannot be taken
  for an empty or a full one. A look may draw it otherwise.

## Implementation notes

Steps that can be merged one by one:

1. "End not known" in `StatusBar`, with its still picture and what assistive technology is told. No library needed.
2. The engine with its unit tests, the interface, `Motion` in the `DrawContext`, `install()` and the switches. Plugins
   have to be rebuilt once for it (L12).
3. The moving progress bar, the first use of both.
4. Transitions of `Button` as a trial, with a measurement in `ngui_bench`. The other controls are decided after it.

## What this ADR does not decide

- Which durations and curves are used, and whether a look may choose them.
- How a look turns the values into colors and shapes, and whether NewGUI offers it helpers for that. The trial with
  `Button` shows what is needed.
- Animations of layout, windows and menus, and an API with which programs animate their own views.
