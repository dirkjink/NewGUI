# ADR-143: clang-format enforces the include order

**Status:** Accepted  
**Date:** 2026-12-18  
**Deciders:** Maintainer  
**Related:** ADR-097 (the format check is part of the required check "Build"), ADR-134 (what NewGUI takes over
from the template)

## Context

`CONVENTION.md` (section 3) orders the includes in five groups: the header the file implements, other headers of
the same package, other packages and third-party libraries, the C++ standard library, C and system headers. The
groups were kept by hand (`IncludeBlocks: Preserve`), and only review checked them. The comparison with the template
on 2026-12-18 found the order broken throughout:

- In 69 of 180 sources with an own header, that header was not alone in front. clang-format had sorted it in
  among the standard headers, as in `widgets/abstract_spinner.cpp`, between `<expected>` and `<memory>`.
- The standard library came before the package's own headers in about 190 files. About 100 files had two separate
  blocks of the package's headers.

The template (cmake-canonical#62) now has clang-format sort and group the includes. It needs clang-format 19 for
`MainIncludeChar`, the option that finds an own header among `<…>` includes. It also needs a `.clang-format` in
every package with the package's prefix (its rule CODE-38), because only the package knows which headers are its
own.

## Decision

**clang-format sorts and groups the includes, as in the template.**

- **The workspace root's `.clang-format`** sets `IncludeBlocks: Regroup`, `IncludeIsMainRegex: "$"` and
  `MainIncludeChar: AngleBracket`, and lists the groups. **Every package's `.clang-format`** (`libngui`,
  `ngui_bench`, `ngui_demo`, `ngui_hey`, `ngui_replay`) repeats the list with `'^<package/'` as priority 1. A child's
  `IncludeCategories` replaces the parent's, so the list is the same in all six files. The job "Format and
  spelling" fails a package without its prefix.
- **NewGUI's dependencies in the list:**
  - Third-party headers without a directory of their own (`<png.h>`, `<lunasvg.h>`, `<blend2d.h>`, `<hb.h>`,
    libunibreak's, `<accesskit.h>`, Wayland's) and Skia's `"include/…"` count as third-party libraries.
  - X11 and the macOS frameworks count as system headers. Xlib defines `Bool`, `Status` and `None` as macros, so
    X11 comes last, after NewGUI's headers, as those files already said.
  - Among the system headers, `<winsock2.h>` sorts first, then `<windows.h>`: `<afunix.h>` needs `<winsock2.h>`,
    and `<ole2.h>` and `<shellapi.h>` need `<windows.h>`.
  - The package's test helpers in quotes (`"support/…"`, `"fuzz_target.hpp"`) belong to the package.
- **Every category sets `SortPriority`.** With `BasedOnStyle: InheritParentConfig`, a category of a package's list
  takes every field it does not set from the root's category at the same position (tested with clang-format 20 on a
  two-file example). A `SortPriority` the root set for one entry landed on another entry of the package's list, and
  `<png.h>` landed after the standard library, in a group of its own.
- **`<sys/types.h>` for `pid_t`.** misc-include-cleaner attributes `pid_t` to the first header that declares it. With
  `<dbus/dbus.h>` now before the C headers, that is `<sys/types.h>`, which `dbus_notifications_test.cpp` now includes
  in place of `<time.h>`; `remote_control.cpp` already included it and drops `<time.h>`.
- **Between `#if` or `#define` lines**, clang-format sorts each section on its own and moves nothing across. In the
  12 files where that left the groups out of order, the unconditional includes moved into the first section by hand.
  The conditional ones, and the Windows headers that need `NOMINMAX` and `WIN32_LEAN_AND_MEAN` defined before them,
  stay after it.
- **clang-format 19 or newer**: 19.1.7, 20.1.2, 21.1.8 and 22.1.0 give identical output on all sources. 18.1.8
  stops on every file with "unknown key 'MainIncludeChar'".

## Consequences

**Positive:**

- The format check, part of the required check "Build", keeps the order, and review need not.
- The own header first proves again that each header is self-contained: 226 sources have their own header alone in
  front.

**Negative:**

- **Developers need clang-format 19 or newer.** Ubuntu 24.04's `clang-format` package is version 18;
  `clang-format-19` and `-20` are in its archive. An IDE's bundled clang-format must also be 19 or newer.
- **The list exists six times:** a new third-party header without a directory of its own, or a new framework,
  goes into all six files.
- **A file is matched to its own header by name only.** A source that includes another package's header of its own
  name would put that header first; NewGUI has no such file.

**Neutral:**

- The one-time reformatting changed only include and blank lines (and moved no `#if` section past code), in 623 files.
