# ADR-152: A fixed order of the library's areas

**Status:** Accepted  
**Date:** 2026-12-22  
**Deciders:** Maintainer  
**Related:** ADR-074 (Haiku's window API), ADR-083 and ADR-084 (remote control and recording, started by the
application), ADR-153 (the end of the compatibility layer), ADR-072 (the boundary of SDL, checked the same way)

## Context

The library consists of areas such as `gfx`, `look` and `widgets`. They were directories and namespaces without a rule
which may use which (architecture review of 2026-12-19, finding 7). So nobody could say whether a new include is right,
and no check could reject a wrong one. The worst result: the message loop calls the recorder, the recorder knows
`Window`, and a program that only creates a `Message` links the whole toolkit
([concept](../remote-control-and-core-boundaries.md)).

## Decision

**The areas have a fixed order. An area uses only itself and areas before it.**

1. foundation: errors, flags, clock, UTF-8, environment, process
2. `gfx`, and the file types, whose icons it draws
3. messaging: `Message`, `Messenger`, `Handler`, `Looper`, `Locker`
4. `locale`
5. `text`
6. `svg`
7. `look`
8. `accessibility`
9. `platform`
10. toolkit: `View`, `Window`, `Application`, `layout`, clipboard, cursor, notifications. These know each other: a
    layout arranges views, a view has a layout, a window belongs to the application.
11. `widgets`
12. `print`, and the exporters to SVG and PDF, which draw text
13. `remote`
14. `test`

**Where the code runs against the order, one of two things holds:**

- **the direction is turned round**, by a hook, a virtual function or by moving the file, or
- **the exception is justified**, in one sentence on the list of exceptions.

Convenience is no justification. "It is Haiku's public API" and "the user must be able to start it without code" are.

`.github/scripts/check-area-order.py` checks the includes of the tracked sources, as `check-sdl-boundary.py` does for
SDL, and runs in the Build workflow. It holds which file belongs to which area and the list of exceptions; an
exception that no include needs any more is an error, so the list only shrinks. It also holds the files that still
include the compatibility layer (ADR-153). Unit tests are not checked.

## Consequences

**Positive:**

- A wrong include is rejected when it is written, not found by a review months later.
- Messaging can be used, tested and linked without the toolkit.

**Negative:**

- Some calls become a hook or a virtual function, which is one step more to follow when reading.
- The script starts with a list of exceptions that has to be worked off.

**Neutral:**

- The order is about includes. A shared library contains all areas in any case.
- State on 2026-12-22: 123 of about 2,150 includes between the areas ran against the order when this was decided; 57
  were left with the first version of the script, 55 since the message loop does not call the recorder any more. The
  concept gives the intended answer for each group.
  The compatibility layer is not counted, since it goes (ADR-153); 180 more includes lead into it.
