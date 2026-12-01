# ADR-094: Core without third-party dependencies, features as libraries

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-095 (the vcpkg manifest the features live in), ADR-016 (the replaceable defaults through which the
core reaches feature libraries), ADR-026 (backend isolation), ADR-075 (system libraries loaded at run time instead
of linked), ADR-096 (the overlaps the features bring)

## Context

A UI toolkit needs text shaping, a rasterizer, SVG icons, a windowing layer and, optionally, accessibility. Each
of these brings large third-party libraries (Skia alone with abseil, FreeType, expat, zlib, libpng). Not every
program needs all of them: a headless test, a tool that only exports SVG or an application that picks Blend2D
instead of Skia. The question is how much of this the core library `ngui` itself may depend on. The sources record
no alternatives.

## Decision

**The core library `ngui` has no third-party dependency; everything else is a vcpkg feature that builds a library
of its own**, "damit ein Programm nur mitnimmt, was es braucht" (feature overview 24.2).

- `vcpkg.json` lists `"dependencies": []` for the core. The core contains the canvas layer, messages, windows,
  views, controls, layout, looks and the headless platform, and links only system libraries (`CMAKE_DL_LIBS`; on
  Windows `ws2_32`, `bcrypt`, `advapi32` for the remote control).
- Features and their libraries:

  | Feature | Library | Content |
  |---|---|---|
  | `text` | `ngui_text` | HarfBuzz, libunibreak, SheenBidi, the bundled fonts |
  | `svg` | `ngui_svg` | vector icons with lunasvg |
  | `skia` | `ngui_skia` | the Skia backend, PDF export, printing |
  | `blend2d` | `ngui_blend2d` | the second backend |
  | `sdl3` | `ngui_sdl3` | real windows on Linux, Windows and macOS |
  | `accessibility` | in `ngui_sdl3` | screen readers through AccessKit |
  | `tests` | `ngui::testkit` | tests and the test kit |
  | `bench` | `ngui_bench` | benchmarks |

- The core defines the interfaces (`TextSystem`, `VectorIconRenderer`, `Backend`, the platform) and the feature
  libraries implement them; "Der Kern selbst bleibt ohne Abhängigkeiten" (PR #78, for the icon renderer). Third-party
  headers appear only in the sources of their feature library; the one public header that includes one is the
  test kit's GoogleTest adapter `ngui/test/GTest.h`.

## Consequences

**Positive:**

- A program links only what it uses; headless tests and the core build in every compiler job without Skia or SDL.
- The core's public headers carry no third-party types, so a backend or platform can be exchanged without
  touching the core.
- Test-only libraries (GoogleTest, libpng) stay out of the shipped SBOM.

**Negative:**

- A program with real windows needs at least `text`, `svg`, `skia` and `sdl3`, and must install the matching
  implementations, which is more set-up than one library.
- Every new capability that needs a library costs a new feature, option and target.

**Neutral:**

- The SVG export backend lives in the core because it needs no dependency (ADR-085).
- Recorded in the feature overview 24.2, `CONVENTIONS.md` 8.2, `vcpkg.json`, PR #2 (empty core dependencies, tests
  in a feature), PR #38 (`ngui_text`), PR #33 (`ngui_sdl3`) and PR #78 (`ngui_svg`).
