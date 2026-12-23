# ADR-157: Directories that sort the core's sources

**Status:** Accepted  
**Date:** 2026-12-23  
**Deciders:** Maintainer  
**Related:** ADR-130 (namespaces by subject), ADR-149 (file size limit, which split `Window` and `View`), ADR-152
(order of the areas)

## Context

`libngui/libngui/` held 78 files. A subdirectory stands for a namespace there (`widgets/` for `ngui::widgets`), and
the core has none of its own, so everything of the core lay in the directory itself: 11 sources of the class
`Window` beside `window.cpp`, 4 of `View` beside `view.cpp`, and 8 sources whose header is in `private/`. The classes
of the API were hard to see among them.

Options:

1. **Leave it.**
2. **Merge sources.** They were split to stay below 1,000 lines of code (ADR-149).
3. **Directories that sort** for the parts of `Window` and `View`; internal sources beside their headers.
4. **Areas with a namespace of their own**, such as `messaging/`. The public headers move, and every program changes
   its `#include` lines and names.

## Decision

**Option 3.**

- `window/` and `view/` hold the sources `window_<topic>.cpp` and `view_<topic>.cpp` and the unit tests of these
  parts. They open no namespace: the code defines members of `ngui::Window` and `ngui::View`. `window.hpp`,
  `window.cpp`, `view.hpp` and `view.cpp` stay where they are.
- **No public header lies in such a directory**, so the path of an `#include` still names the namespace.
- A source whose header is in `private/` lies there as well, with its unit test. This holds for the core,
  for `widgets/` and for `gfx/`; the other areas follow when they are touched.
- **In `widgets/`** `text_view/` and `column_list_view/` hold the further sources of these two classes in the same way.
  Classes with one or two further sources, such as `ListView` and `Menu`, keep them beside the class.
- **In `gfx/`** `svg_export/` and `dump/` hold the sources, unit tests and fuzz targets of these two topics, as `skia/`
  and `blend2d/` do for the backends. Their public headers stay in `gfx/`.
- An internal header that only one area includes lies in the `private/` of that area. `window/private/` is that of
  `window.cpp` and `window/`: the headers of `Window` that others include, such as `window_list.hpp`, stay in the
  core's `private/`.
- **`private/foundation/`** holds the helpers that know no other area (UTF-8, files, the environment, symbols of system
  libraries), the internal part of the area `foundation` (ADR-152), with their sources and unit tests.
- **In `platform/sdl3/`** `linux/`, `macos/` and `windows/` hold what the platform does with the API of one system
  (X11, Wayland and D-Bus; Cocoa; Win32 and OLE), with their unit tests and their internal headers in a `private/` of
  their own. `null/` holds the empty stand-ins, which Windows and Linux both use where a part is missing. The common
  part and the interfaces that each system implements stay in `platform/sdl3/` and its `private/`.

## Consequences

**Positive:**

- 51 files are left in the directory, most of them the classes of the API; 95 of 116 in `widgets/`,
  52 of 66 in `gfx/`, 9 of 44 in `platform/sdl3/`.
- The core's `private/` went from 42 to 16 files, the ones that hold the core together.
- No `#include` changes in a program. In the library only those of the internal headers that moved.

**Negative:**

- A subdirectory alone no longer says that there is a namespace; `CONVENTION.md` (N1, N5.1) names the exceptions.
- Unit tests and fuzz targets that moved have a new program name (`libngui.window.window_snapshot.test`); the corpus of
  a fuzz target moves along, since its directory has that name.

**Neutral:**

- `git log --follow` and `git blame` follow the files; they moved without a change, except for the names of
  internal headers and, for three headers that changed their area, the namespace.
- `messaging/` (option 4) would take up to 26 more files out of the directory. It breaks every program and stays open
  until the include paths change for another reason.
