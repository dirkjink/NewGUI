# ADR-034: CPU raster by default, GPU opt-in, partial frames

**Status:** Accepted  
**Date:** 2026-11-26  
**Last updated:** 2026-11-28  
**Deciders:** Maintainer  
**Related:** ADR-025 (lists recorded on window threads), ADR-028 (Skia), ADR-033 (linear blending and its cost),
ADR-035 (the frame cycle that collects the damage), ADR-072 (SDL3 as platform layer), ADR-093 (benchmarks reported,
not gated)

## Context

Skia starts with CPU raster surfaces; phase G adds the GPU. Open point 24.5 asked: Ganesh or Graphite, with GL,
Vulkan or Metal depending on the platform? SDL3 allows OpenGL only on the main thread, while every NewGUI window
records on its own thread. Open point 24.12 asked from which window size or share of redrawn area the GPU becomes
necessary.

The first benchmarks (PR #158) showed that **a small change cost as much as a full redraw**: a window rasterised its
whole surface every frame and only presented the changed areas (4K: 13–19 ms for one toggled checkbox).

Alternatives:

1. GPU variants: Graphite, Vulkan, Metal, Direct3D, or Ganesh with OpenGL.
2. Default renderer: make the GPU the default once proven (announced in PR #120), or keep the CPU as default.

## Decision

**GPU path (phase G):** Ganesh with OpenGL on all platforms (PR #119, PR #120).

- Skia gets the vcpkg feature `gl`. `SkiaBackend` wraps framebuffer 0 of a `GrDirectContext` as `SkSurface` (RGBA8,
  stencil 8, origin bottom left); `NativeWindow::glProcAddress` loads the GL functions of the current context.
- The SDL platform draws GPU windows **on the main thread**: windows keep recording their lists and hand them over
  with `PlatformWindow::PresentList()`; the main thread renders only the newest one, resizes the surface, passes new
  fonts and swaps buffers, without VSync, because the main thread also serves events. `ReadShownFrame()` serves
  `BWindow::CaptureFrame()`.
- **Opt-in:** `NGUI_RENDERER=gpu` or `SdlPlatform::SetGpuRendering()`. If any step fails, the platform cleans up,
  warns once on stderr and creates a CPU window. Popups always draw on the CPU, and so do transparent windows for
  window frames (PR #144).

**CPU stays the default** (open point 24.12, PR #160), with **partial frames** (PR #159):

- `Backend::BeginPartialFrame(surface, clear, damage)` clears and rasterises only the damaged areas, keeping the rest
  of the surface. Without an own implementation it does what `BeginFrame()` does, so a backend may always draw
  more. Skia clips to the damage region rounded outward to device pixels; Blend2D clips to the bounding rectangle.
  New or resized surfaces, a surface Skia recreates for the other blending, and non-finite areas draw everything.
- `BWindow` rasterises windows and popups only in the areas it presents anyway.

Reasons recorded: GL on the main thread because SDL3 allows it only there; after partial frames, a small change costs
under 0.6 ms at 1920 × 1080 and about 2 ms at 3840 × 2160 on the CI machine, a full redraw 5 ms and 13–18 ms. That
is enough for usual windows up to 4K; the GPU path stays opt-in because it depends on the drivers.

## Consequences

**Positive:**

- The default path is the same, deterministic CPU raster everywhere; a toggled checkbox at 4K dropped from 13.7 ms to
  2.16 ms (PR #159).
- GPU rendering is available where wanted, with a safe fallback.

**Negative:**

- On the GPU the main thread re-renders the whole window list every frame; only recording is limited to invalid
  views.
- The smallest invalid unit is a whole view: Haiku's `Invalidate(rect)` for part of a view is not offered, large
  partially changing views should be split, and `BViewFlag::FullUpdateOnResize` has no effect (overview 3.6, 25.2).
- The GPU path is tested in CI only under Mesa's llvmpipe; `opengl-registry` and `egl-registry` enter the SBOM.

**Neutral:**

- Graphite, Vulkan, Metal and Direct3D are not built in (open point 24.5).
- Recorded in specification sections 13.3 and 24 (points 5 and 12), overview sections 3.4 and 3.6, PR #119,
  PR #120, PR #144, PR #158, PR #159 and PR #160.

## History

- PR #120 (2026-11-26) announced a last PR that would make the GPU the default once it had proven itself. After the
  measurements, PR #160 (2026-11-28) decided that the CPU stays the default.
