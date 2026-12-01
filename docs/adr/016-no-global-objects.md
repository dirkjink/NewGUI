# ADR-016: No global objects; process-wide replaceable defaults

**Status:** Accepted  
**Date:** 2026-11-23  
**Deciders:** Maintainer  
**Related:** ADR-020 (the application on main, reached through AppMessenger()), ADR-045 (BFont's role fonts),
ADR-050 (looks without a global palette), ADR-088 (the controllable clock), ADR-094 (the core without
third-party dependencies)

## Context

Haiku programs reach shared objects through global pointers: `be_app`, `be_app_messenger`, `be_plain_font`,
`be_bold_font`, `be_fixed_font`, `be_control_look`. In NewGUI the application is an object on `main`'s stack
(ADR-020), and the toolkit must also run deterministically in tests (specification 20.3, rule T1: everything
time-dependent "MUST use the `Clock` interface and MUST NOT query the system clock") and keep its core free of
dependencies such as a text shaper or an SVG renderer.

For dropping the font globals the sources give no reason beyond the ownership rules of `CONVENTIONS.md` section 3
rule 4 (G4); for process-wide defaults they record no alternative.

## Decision

**Haiku's global objects do not exist** (overview 25.1, "Globale Objekte"). Their replacements are functions:

| Haiku | NewGUI |
|---|---|
| `be_app`, `be_app_messenger` | `AppMessenger()`, from any thread; invalid while there is no application (PR #31) |
| `be_plain_font`, `be_bold_font`, `be_fixed_font` | `BFont::Plain()`, `Bold()`, `Fixed()`, `OfRole()` |
| `be_app->SetCursor()` and the other cursor calls | static `BApplication::SetCursor()`, `HideCursor()` …, callable from any thread (PR #81) |
| `ui_color()` in a look | the palette of the `DrawContext` (PR #22) |

**Services the toolkit needs but does not implement itself are process-wide, replaceable defaults**: an interface
with `static Default()` and `static SetDefault()` (PR #30, PR #36, PR #78):

- `Clock`: the system clock unless replaced; tests install a `ManualClock` that stands still until advanced.
  Timers that Haiku runs in threads, loops or `Pulse()` become timers on the clock: `BMessageRunner`s for the
  scroll-bar repeat (PR #48) and the caret blink (PR #59), a clock timer for the menu navigation area (PR #53).
- `TextSystem`: a documented placeholder until the application installs the real one (12 px approximate metrics,
  shapes nothing, so no text is drawn).
- `VectorIconRenderer`: none by default, so that "the core itself stays without dependencies"; without one,
  `BIconUtils` reports `NotSupported` and `BAlert` shows no icon.

`SetDefault()` takes a pointer to an object the application keeps alive; `nullptr` restores the placeholder.

## Consequences

**Positive:**

- Time-dependent behaviour can be tested exactly without waiting (`ManualClock`, `NextTimer()` for the idle
  check).
- The core library links no shaper or SVG renderer; applications choose them.

**Negative:**

- An application must install its text system and icon renderer (README); forgetting it gives placeholder text
  and no icons rather than an error.
- The defaults are still process-wide state: one per process, set by the application, and the object passed to
  `SetDefault()` must outlive every use.

**Neutral:**

- The same `Default()` pattern is used for registries (`LookRegistry`, `ImageRegistry`, `BackendRegistry`,
  `PlatformRegistry`) and later services (`BPrintService`).
- A look plugin links its own static copy of the library and therefore cannot rely on toolkit globals anyway; it
  draws only through its `DrawContext` (specification 18.6).
- Recorded in the overview 25.1, `CONVENTIONS.md` section 3 rule 4, the specification 20.3 (T1), PR #30,
  PR #31, PR #36, PR #78 and PR #81.
