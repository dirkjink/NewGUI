# ADR-029: Blend2D as permanent second backend

**Status:** Accepted  
**Date:** 2026-11-25  
**Deciders:** Maintainer  
**Related:** ADR-026 (the exchangeability it proves), ADR-028 (Skia, the default backend), ADR-031 (the
pixel-identity rule it is checked against), ADR-032 (the clip regions it fans out), ADR-089 (the rasterizer
equivalence criterion)

## Context

Specification section 14 plans a second, independent backend on Blend2D as **proof of exchangeability**
(conformance stage C1×: Skia and Blend2D pixel-identical for all axis-aligned primitives of the BeOS corpus) and as
a lean CPU reference, not as a production target. Without it, only the rules R1–R3 and the dump snapshots would
remain as proof (specification 23.4: "phase 2 is the actual proof of the architecture").

Blend2D clips only to a single rectangle, so a clip region of *n* rectangles is drawn by fan-out: each operation once
per rectangle (14.2).

Open questions and their alternatives:

1. **Open point 10:** keep Blend2D after phase 2, or remove it.
2. **Open point 7:** a limit for the clip fan-out (the ImGui draft had proposed clipping on the CPU above *n* > 8),
   or no limit.

## Decision

**Blend2D stays** (open point 10, decided 2026-11-25 in PR #102). It stays in CI (presets `skia` and `docs`) and
keeps securing exchangeability through `CrossBackendTest`.

- `gfx::Blend2DBackend` in its own library `ngui_blend2d`, vcpkg feature `blend2d`, option `NGUI_WITH_BLEND2D`;
  Blend2D 0.12 with JIT (AsmJit), zlib licence. `NGUI_BACKEND=blend2d` selects it at start (PR #101).
- Mapping as in the Skia backend: A1 edges rounded in device pixels and filled as integer rectangles, frames as four
  rectangles; text from the same font files (`BLFontFace`); paths natively; PNG through Blend2D's own codec.
- Gradients: Blend2D interpolates premultiplied; the backend subdivides stops of different opacity into 16 steps so
  that the result matches the non-premultiplied interpolation of the specification.
- `CrossBackendTest`: axis-aligned primitives pixel-identical at scales 1, 1.5 and 2; every draw call of the looks in
  every state pixel-identical, except antialiased shapes, which must look the same by `CompareRasterizers()` (mean
  channel difference ≤ 3/255, at most 0.5 % of pixels more than 64/255 apart).
- **No fan-out limit** (open point 7, PR #162, 2026-11-28). Measured with `Clip/<Backend>/<n>` (448 operations on
  512 × 512 pixels): Blend2D 0.58 ms at one rectangle, about 0.19 ms more per rectangle, 48.3 ms at 256; Skia stays
  near 2 ms. In the benchmark window 1848 of 1849 operations have one clip rectangle and one has three. Skia is the
  default backend, and Blend2D only secures exchangeability, so the fan-out stays unlimited.

## Consequences

**Positive:**

- Exchangeability is checked on every CI run, not only argued by the rules.
- With simple clips Blend2D is faster than Skia.

**Negative:**

- With Blend2D there is no GPU, no linear blending, and `Paint::antialias = false` has no effect (it always
  antialiases); PDF and printing still need the Skia library (overview 3.5).
- From about ten clip rectangles Blend2D is slower than Skia; partial frames clip to the bounding rectangle of the
  damage, so it may draw more than Skia (PR #159).
- A second rasterizer, font engine, PNG codec and deflate implementation in the dependency tree (overview 24.2).
- Antialiased edges and text differ slightly from Skia, so image snapshots are kept for Skia only and Blend2D is
  compared against Skia.

**Neutral:**

- Specification 14 called keeping Blend2D open point 10, and 14.4 said it is built from source with CMake, until
  PR #271 (2026-12-02) brought both in line with 24.10 and the code (vcpkg feature `blend2d`).
- Recorded in specification sections 14, 23.4 and 24 (points 7 and 10), overview section 3.5, PR #101, PR #102 and
  PR #162.
