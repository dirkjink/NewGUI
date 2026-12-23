# ADR-129: Public headers and the platform's macros

**Status:** Accepted  
**Date:** 2026-12-06  
**Deciders:** Maintainer  
**Related:** [ADR-014](014-language-and-toolchain.md) (headers rather than modules), [ADR-072](072-sdl3-platform.md)
(the platform interface), [ADR-120](120-sdl-hidden-from-applications.md) (the SDL boundary check)

## Context

A program on Windows or X11 may include the window system's headers before NewGUI's, and those headers define
macros with plain names. A NewGUI header that uses such a name as an identifier then breaks, or worse, means
something else in the program than in the library. NewGUI's own sources avoid this by defining `NOMINMAX` and
`WIN32_LEAN_AND_MEAN` and by `#undef`, so nothing in the build noticed.

Checked on 2026-12-06 by compiling every public header after `<X11/Xlib.h>` and `<X11/Xutil.h>` (GCC) and after
`<windows.h>` (MinGW, MSVC's macros `min` and `max` from the Windows SDK):

| Macro | Where | Effect |
|---|---|---|
| `CreateWindow` (Windows) | `platform::Platform::CreateWindow()` | `CreateWindowA`/`W` takes eleven arguments: `Platform.h` fails to compile, and with it `Window.h` |
| `min`, `max` (Windows, without `NOMINMAX`) | `gfx::Rect`'s `&` and `\|`, `BMessenger::kInfiniteTimeout`, `BLocker` | `std::max(a, b)` and `microseconds::max()` fail to compile |
| `None` (X11) | values of ten enumerations (`BBorderStyle`, `BViewBitmapTiling`, `AccessibleRole` …) | fails to compile |
| `Bool`, `Success`, `CursorShape` (X11) | `BTypeCode::Bool`, `BColorWhich::Success`, `platform::CursorShape` | fails to compile |
| `SendMessage`, `PostMessage`, `DispatchMessage`, `DrawText` (Windows) | `BMessenger::SendMessage()`, `BLooper::PostMessage()` and `DispatchMessage()` (overridden by `BWindow`, `BApplication`), `BSlider::DrawText()` | compiles, as `SendMessageW` … in that program only: calls fail to link, an override does not override |

## Decision

### Public identifiers are no macro names of the platforms

A name in a public header is never a macro of `<windows.h>` (without `WIN32_LEAN_AND_MEAN` and `NOMINMAX`) or of
Xlib (`CONVENTIONS.md` 4.2). Calls of `std::min` and `std::max` and of a `max()` member in public headers are
written in parentheses, `(std::max)(a, b)`, which a function-like macro does not expand.

- Fixed now: `Platform::CreateWindow()` is **`CreatePlatformWindow()`** (extension API, implemented by the platforms
  and called by `BWindow`); the `min`/`max` calls are parenthesised.
- The X11 names `None`, `Bool`, `Success` and `CursorShape` get other names when the naming convention is switched
  over (prefix-free names in sub-namespaces); they are part of that renaming rather than an API break of their own.
  Until then the check below lists them as known exceptions.

### Exception: Haiku's message methods on Windows

`SendMessage`, `PostMessage`, `DispatchMessage` and `DrawText` keep their names: they are the core of the messaging
API, and the header still compiles. The API reference documents the trap ("NewGUI and the platform's headers"): a
file that includes `<windows.h>` `#undef`s these names after it and calls the Windows functions by their full names
(`SendMessageW` …), or keeps the Windows code in files of its own, as NewGUI's platform layer does. Including
`<windows.h>` after NewGUI does not help, since the macros rename every call that follows.

### A build check

`tests/platform_macros` compiles every public header after the system headers, all in one source, with the warnings of
the project:

- on Linux after `<X11/Xlib.h>`, `<X11/Xutil.h>` and `<X11/Xatom.h>` (`X11PlatformMacros.h`), where the X11 headers
  are installed; every Linux job of the build installs them (`libx11-dev`), so each compiler of the matrix checks;
- on Windows after `<windows.h>` without `WIN32_LEAN_AND_MEAN` and `NOMINMAX` (`WindowsPlatformMacros.h`).

The object library `ngui_platform_macro_check` is built with the tests, so the Linux and Windows jobs of the
required build fail on a new clash. `X11PlatformMacros.h` `#undef`s the four known X11 names; each leaves the list
with its rename, and none is added. `test/GTest.h` is compiled after `<gtest/gtest.h>`, since GoogleTest's own names
(`testing::Bool()`) are not NewGUI's to keep free. macOS is not checked: its system headers put few macros of plain
names into a C++ program.

**Addendum (2026-12-23):** the check first had one source per header. A clash shows as well when all headers follow the
system's in one source, and 151 sources took about 14 % of the compile effort of a build and were compiled again after
every change of a central header. What only the separate form finds is a public header that does not compile on its own;
the option `LIBNGUI_CHECK_EACH_HEADER` keeps it, and the CI job "Default options" turns it on.

## Consequences

**Positive:**

- A program may include the window system's headers in any order and still compile NewGUI's headers (apart from the
  documented method names).
- A new clash fails the build where it is introduced, as the SDL boundary check does for SDL.

**Negative:**

- `Platform::CreateWindow()` is renamed; platforms outside the repository have to follow (there are none known).
- Until the naming convention is switched over, a program with Xlib before NewGUI still fails on the four listed
  names.
- A Windows file that includes `<windows.h>` must `#undef` Haiku's four message methods before it uses them.

**Neutral:**

- C++ modules would make the macros of a program harmless altogether (ADR-014's addendum); the check stays useful
  for the headers either way.
