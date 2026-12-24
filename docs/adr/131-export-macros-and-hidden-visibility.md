# ADR-131: Export macros and hidden visibility

**Status:** Accepted  
**Date:** 2026-12-07  
**Last updated:** 2026-12-23  
**Deciders:** Maintainer  
**Related:** ADR-097 (the required check the new Windows build belongs to), ADR-120 (the SDL3 platform, which stays
static), ADR-129 (the header check that compiles every public header), ADR-052 (look plugins, which need the same
compiler on both sides), template cmake-canonical (whose library does the same)

## Context

The libraries of `libngui` build static or shared, as `BUILD_SHARED_LIBS` says. A shared build worked on Linux and
macOS only because GCC and Clang give every symbol default visibility: the shared library exported everything,
internals included. A Windows DLL exports nothing that is not marked `__declspec(dllexport)`, and a program needs
`__declspec(dllimport)` on the other side. NewGUI had no such marks, so on Windows it built only static libraries
(presets `ci-msvc`, `skia-msvc`). ADR-120 names export macros as one of the costs of shipping NewGUI as shared
libraries.

The options were:

1. **`WINDOWS_EXPORT_ALL_SYMBOLS`:** CMake exports every function of a DLL. No marks in the code, but no data
   either (static data members need `dllimport`), every internal function becomes part of the DLL, and the
   number of exports runs into the limit of 65535 of a DLL as the library grows.
2. **Export macros for Windows only:** GCC and Clang keep the default visibility. A missing mark then shows only in
   a Windows DLL build.
3. **Export macros and hidden visibility on every platform,** as the template's library does: only what is marked
   leaves a shared library, on Linux and macOS as on Windows.

## Decision

**Option 3.**

### One macro per library

`GenerateExportHeader` writes the macro of each library into the build directory. The header is installed with
the library (file set `generated`). A static build defines `NGUI_<NAME>_STATIC_DEFINE` for everyone who links it,
and the macro is empty.

| Library | Macro | Header |
| --- | --- | --- |
| `ngui::ngui` | `NGUI_EXPORT` | `<libngui/Export.hpp>` |
| `ngui::skia` | `NGUI_SKIA_EXPORT` | `<libngui/ExportSkia.hpp>` |
| `ngui::blend2d` | `NGUI_BLEND2D_EXPORT` | `<libngui/ExportBlend2D.hpp>` |
| `ngui::text` | `NGUI_TEXT_EXPORT` | `<libngui/ExportText.hpp>` |
| `ngui::svg` | `NGUI_SVG_EXPORT` | `<libngui/ExportSvg.hpp>` |
| `ngui::testkit` | `NGUI_TESTKIT_EXPORT` | `<libngui/ExportTestkit.hpp>` |

`ngui::testkit_main` holds `main()` and stays static: a DLL cannot provide a program's `main()`. `ngui::sdl3` stays
static as ADR-120 decides. Every library is compiled with `CXX_VISIBILITY_PRESET hidden` and
`VISIBILITY_INLINES_HIDDEN`.

### What is marked

- **A class** in a public header, when it has members defined in a source file or virtual functions: the whole
  class, `class NGUI_EXPORT BButton : public BControl`. A nested class with members in a source file is marked
  itself, since MSVC does not export it with its enclosing class.
- **A free function** in a public header that is defined in a source file. The macro stands on a line of its own
  above the declaration, so that the tabular layout of `CONVENTIONS.md` 4.5 stays as it is:

  ```cpp
  NGUI_EXPORT
  std::string						DumpText(const DisplayList& list);
  ```

  The place of the macro is a rule, not only the look of the example (2026-12-23). With `[[nodiscard]]` the
  attribute comes first and the macro follows on the same line, `[[nodiscard]] LIBNGUI_EXPORT T name();`: an
  attribute of the declaration has to lead it, before the `__declspec` or `__attribute__` of the macro. Without
  an attribute the macro has a line of its own.

- **Not marked:** templates, inline functions, enumerations and classes defined entirely in the header.
- **Internals used by another library of the package** (the test kit, the text system, the SDL3 platform) are
  marked in their private header, with a comment naming the user. They stay internal: the header is not
  installed, and nothing in it is API.

### Checks

- **Linux:** the preset `shared` (job "Preset shared") builds the core, text, SVG, remote and test kit libraries
  shared with hidden visibility. A missing mark fails the link of a test that uses the function. Skia and Blend2D
  support are not built shared here, so a mark missing there goes unnoticed (corrected 2026-12-24); SDL3 support is
  always static.
- **Windows:** the new preset `shared-msvc` builds the libraries as DLLs, with warnings as errors, and runs the
  functional tests. It runs in the job "Windows" next to `ci-msvc` and is part of the required check. It turns off
  C4251 ("needs to have dll-interface"), which MSVC reports for every member of an exported class whose type is
  not exported, such as `std::string`. The warning protects a DLL used with another compiler or standard library;
  NewGUI's C++ API requires the same compiler on both sides anyway, as its look plugins do (ADR-052). Programs and
  DLLs go to `bin/` of the build directory, where Windows finds the DLLs.
- **The header check of ADR-129** compiles every public header, also those of a library that is not built; its
  export macro is then empty.

## Consequences

**Positive:**

- NewGUI builds as DLLs on Windows, and the required check proves it.
- What a shared library exports is decided in its headers. Internals no longer leave it by accident, and the
  table of dynamic symbols shrinks.
- A missing mark fails in the same way on Linux and Windows.

**Negative:**

- Every new public class or function defined in a source file needs its macro. Only the shared builds (`shared`,
  `shared-msvc`) notice a missing one, the daily preset `dev` does not.
- C4251 is off in the DLL build. A program built with another compiler or standard library than the DLL is not
  warned about.
- A few internal functions are exported for the test kit and the SDL3 platform. They are visible symbols of the
  shared library, even though they are no API.

**Neutral:**

- Static builds do not change: the macros are empty.
- The rename of ADR-134 gives the macros the package prefix (`NGUI_EXPORT` → `LIBNGUI_EXPORT`). A renamed class
  keeps its mark.
- A test that uses Skia directly links Skia itself when `ngui::skia` is shared, since the shared library keeps
  Skia's symbols to itself.
