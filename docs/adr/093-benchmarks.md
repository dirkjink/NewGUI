# ADR-093: Benchmarks reported, not gated

**Status:** Accepted  
**Date:** 2026-11-28  
**Deciders:** Maintainer  
**Related:** ADR-034 (CPU by default and partial frames, decided from these measurements), ADR-029 (Blend2D's clip
fan-out, measured with them), ADR-103 (the documentation site that shows the results)

## Context

Specification point 24.12 asked from which window size, or which share of redrawn area, the GPU path (phase G)
becomes necessary; that had to be measured, not estimated. Measurements of the CPU path need a harness, a place
where they run regularly and a place where the results are visible. CI runs on shared GitHub runners, whose speed
varies from run to run. The sources record no alternative to reporting explicitly.

## Decision

**The CPU path is measured with Google Benchmark on every relevant change, and the results are published, not
checked against limits.**

- **Harness:** `ngui_bench/ngui_bench/FrameBench.cpp` (program package `ngui_bench`, program `ngui-bench`, vcpkg
  feature `bench` with `benchmark` and `libpng`, option `NEWGUI_BUILD_BENCHMARKS`, preset `bench` in Release with
  Skia and Blend2D) drives a typical window (form, list,
  text) on the headless platform at 640 × 480, 1920 × 1080 and 3840 × 2160 device pixels, each at scale 1 and 2.

  | Benchmark | What it measures |
  |---|---|
  | `Frame/Full` | all views invalid, until the frame is handed over |
  | `Frame/Small` | one checkbox toggled, until the frame is handed over |
  | `Raster/Skia`, `Raster/SkiaLinear`, `Raster/Blend2D` | rastering the recorded list only |
  | `Present` | the platform taking over the frame |

- **Where it runs:** the docs workflow builds and runs the benchmarks (three repetitions, aggregates only), keeps
  the JSON as artifact `benchmarks-cpu-path` and generates the page "Leistung des CPU-Pfads" with
  `.github/scripts/generate-benchmark-page.py`. The page names machine and date and is not checked in.
- **No thresholds:** "the numbers are reported, not checked against limits (shared runners)" (`docs.yml`).

## Consequences

**Positive:**

- Decisions rest on numbers: the first run showed that a small change cost as much as a full redraw, which led to
  rasterising only damaged regions (PR #159; a checkbox toggle at 4K, scale 1, went from 13.7 to 2.16 ms locally)
  and to keeping the CPU as default (spec 24.12, ADR-034). The clip fan-out benchmark settled spec point 24.7
  (ADR-029).
- Runner noise cannot turn a pull request red.

**Negative:**

- A performance regression does not fail any check; it shows up only to someone reading the page.
- `Present` on the headless platform measures only a copy of the pixels, not what a real window system costs.

**Neutral:**

- Benchmarks run in the docs workflow, so only for changes that touch its path filter (sources, tests, `ngui_bench/`,
  build files).
- Recorded in PR #158, PR #159, PR #160, specification 24.12 and the comment on the benchmark step in
  `.github/workflows/docs.yml`.
