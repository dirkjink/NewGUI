# ADR-026: Backend isolation rules and capability profiles

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-025 (the Canvas and DisplayList the rules protect), ADR-028 (Skia), ADR-029 (Blend2D, the proof of
exchangeability), ADR-038 (the Extended profile in use), ADR-039 (the one Core exception)

## Context

The renderer must be exchangeable while views and the ControlLook stay unchanged (specification section 1). That
only holds if no code above the backend depends on a render library, and if every backend can draw what the looks
need. Backends differ in what they can do beyond that: GPU surfaces, Bézier paths, transforms, blend modes.

The sources record no alternatives.

## Decision

Three binding rules (specification section 3):

- **R1:** above the backend interface, no type, header or macro of a render library (Skia, Blend2D …) is visible,
  including `SkPaint`, `SkRect`, `SkFont`, `BLContext`, `BLPath`.
- **R2:** views draw only through the Canvas; direct access to a backend is not allowed.
- **R3:** fallbacks for unsupported Extended operations belong in the Canvas frontend or the caller, never in the
  backend.

Two profiles:

- **Core:** every backend MUST implement it completely and pass the conformance tests (specification 21). The Core
  profile is cut so that the three Haiku looks (Be, Haiku, Flat) map onto it, with one documented exception,
  `B_OP_INVERT` (ADR-039). A backend MUST skip opcodes it does not know, by their `size`, without crashing.
- **Extended:** optional features reported through `gfx::Caps` (`gpuSurfaces`, `affineTransform`, `pathClip`,
  `bezierPaths`, `concavePolygons`, `radialGradient`, `conicGradient`, `blendModes`, `offscreenTargets`,
  `blurFilter`, later `linearBlending`; the seven flags that no backend ever reported were removed on 2026-12-22).
  An example of R3 is `Path::Flatten(tolerance)`, the frontend fallback for backends without `bezierPaths` (PR #79).

Each backend is its own library: `ngui_skia` with a public `SkiaBackend.h` that includes no Skia header (PR #20),
`ngui_blend2d` for Blend2D (PR #101). Where a backend lacks a capability, NewGUI falls back silently to what it can
do (overview 3.5): no GPU means CPU, no `linearBlending` means gamma-naive, Blend2D ignores
`Paint::antialias = false`.

Reported today (code): Skia `gpuSurfaces` (with GL), `bezierPaths`, `concavePolygons`, `linearBlending`; Blend2D
`bezierPaths`, `concavePolygons`; the SVG export backend `bezierPaths`, `concavePolygons`.

## Consequences

**Positive:**

- Views, looks and tests are unchanged when the backend changes; `NGUI_BACKEND=blend2d` is enough to switch.
- A new backend (for example the rejected ImGui one, ADR-028) can be added later without touching code above it.

**Negative:**

- Some features exist only with Skia: GPU drawing, linear blending, switching off antialiasing; PDF export and
  printing need the Skia library even when windows draw with Blend2D (overview 3.5).
- The fallback is silent: a program learns that it got less only by asking `Capabilities()`.

**Neutral:**

- Specification 14.3 first said Blend2D reports `affineTransform`, `radialGradient`, `conicGradient` and
  `offscreenTargets`; the code (`Blend2DBackend::Capabilities()`) reports only `bezierPaths` and `concavePolygons`,
  and PR #271 (2026-12-02) corrected 14.3 to match.
- Recorded in specification sections 3, 12 and 16, overview sections 3.2 and 3.5, PR #20, PR #79 and PR #101.
