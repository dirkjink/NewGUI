# ADR-120: SDL hidden from applications

**Status:** Accepted  
**Date:** 2026-12-04  
**Last updated:** 2026-12-19  
**Deciders:** Maintainer  
**Related:** ADR-072 (SDL only in the platform layer), ADR-002 (the main thread serves platform work), ADR-095
(the vcpkg manifest that brings the static SDL)

## Context

SDL owns the main thread, the event queue and the windows of the SDL platform (ADR-072). An application that calls
SDL itself bypasses `BApplication` and `BWindow`:

- SDL calls from a looper thread break SDL's main-thread rule.
- `SDL_PollEvent` takes events away from the application.
- `SDL_SetWindow*` changes a window behind `BWindow`'s back.

The CI job `sdl-boundary` keeps SDL headers out of NewGUI's public headers, and `ngui_sdl3` links SDL `PRIVATE`.
That holds at compile time only. With the static libraries of vcpkg's default triplets, CMake still puts
`libSDL3.a` on every application's link line. An application that finds SDL's headers itself (they lie in the
same `vcpkg_installed`) or declares an SDL function by hand calls into NewGUI's SDL.

The options were:

1. **Convention only:** the rule in the documentation and NewGUI's own CI check.
2. **Make SDL's symbols local** in a static `ngui::sdl3`: merge the platform and SDL with `ld -r`, then localize
   SDL's symbols. Works with ELF and Mach-O; MSVC's static libraries have no equivalent.
3. **A shared `ngui_sdl3`** with SDL linked into it and not exported, on all platforms including Windows. It
   changes how NewGUI is shipped: export macros, ABI care, reproducibility of `.so` and `.dll`.

## Decision

**Option 2 for Linux, and for macOS once it works there, on top of option 1; Windows keeps the convention.**

- **Two targets:**
  - `ngui_sdl3_exposed` is the platform as compiled, beside a visible SDL. NewGUI's platform tests
    (`ngui_sdl3_tests`) use it, because they inspect SDL's windows and events themselves.
  - `ngui::sdl3`, the target for applications, is one object made from `ngui_sdl3_exposed` and the parts of the
    static SDL it needs. Every symbol that `libSDL3.a` defines is local in it, SDL's internal ones included.
- **The merge** is `libngui/cmake/NguiHideSdl.cmake`, run by a custom command:
  - **ELF:** `c++ -r --whole-archive`, then `objcopy --localize-symbols`.
  - **Mach-O:** `c++ -r -force_load` with `-unexported_symbols_list`. The listed symbols become private externs,
    which `-r` turns into local ones.

  The script fails the build if any symbol of SDL stays global or undefined in the object.
- **Links:** `ngui::sdl3` still links what the platform and SDL need (libm, threads, `dl`, frameworks, AccessKit),
  but no SDL target, so it passes on neither `libSDL3.a` nor SDL's include paths.
- **Option `LIBNGUI_HIDE_SDL`** (default `ON`, on macOS `OFF` for now): hiding applies with a static SDL
  (`SDL3::SDL3-static` and no shared SDL), GCC or Clang, and `objcopy` or Apple's linker. Otherwise `ngui::sdl3` is
  an alias of `ngui_sdl3_exposed`, and CMake says so.
- **Proof:** `SdlHiddenTest`, run where hiding applies:
  - An application runs on the hidden platform: SDL's offscreen driver, screens, a window shown and closed, and the
    quit.
  - The probe `ngui_sdl3_probe` uses `ngui::sdl3` and calls `SDL_Init()`, declared by hand. It must not link, and
    the test expects the linker's error for `SDL_Init`.

## Consequences

**Positive:**

- An application cannot call SDL by accident; the linker refuses `SDL_*` with an undefined symbol.
- An application that brings an SDL of its own (deliberately) does not clash with NewGUI's: the symbols do not
  collide, though the two SDL instances still do not share windows or events.
- Nothing changes for applications that only use NewGUI's API (checked for CapitalBe and Beezer, which call no SDL).

**Negative:**

- The build runs `ld -r` and `objcopy` over SDL on every change of the platform (about a third of a second
  locally) and keeps a second static library of about 10 MB.
- Windows with MSVC stays at compile-time protection.
- An application can still reach SDL through `dlsym()` on a shared SDL of its own, or through SDL's dynamic API
  (`SDL3_DYNAMIC_API`); the goal is that nothing happens by accident, not a sandbox.

**Neutral:**

- NewGUI's own platform tests link `ngui_sdl3_exposed`, so they test the same code before the merge; the merged
  object is tested by `SdlHiddenTest`.
- Recorded in the PR that introduced `NguiHideSdl.cmake` (2026-12-04) and in ADR-072.

## Implementation status

The decision is in effect since 2026-12-04 (the option is on by default wherever hiding applies); the status
above was corrected on 2026-12-19, and the option carries the package prefix since ADR-134.

- Linux (GCC, Clang): built and tested locally and in CI.
- macOS (Apple Clang): `LIBNGUI_HIDE_SDL` is `OFF` by default since 2026-12-04. With it `ON`, Apple's `ld -r`
  leaves two of SDL's symbols global (`_b_inModeTransition`, `_mach_base_info`), and `NguiHideSdl.cmake` stops
  the build. The suspected cause, C's tentative definitions (common symbols), is not confirmed; the new linker
  rejects `-d`, which would turn them into real definitions. Until it is solved, `ngui::sdl3` on macOS is
  `ngui_sdl3_exposed`, as before ADR-120.
- Windows: not hidden (`LIBNGUI_HIDE_SDL` has no effect).
