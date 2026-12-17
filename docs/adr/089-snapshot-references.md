# ADR-089: Snapshot tests: references, tolerances, equivalence

**Status:** Accepted  
**Date:** 2026-11-23  
**Deciders:** Maintainer  
**Related:** ADR-055 (no Haiku references; NewGUI makes its own), ADR-029 (Blend2D compared against Skia),
ADR-034 (stage G, GPU against CPU), ADR-090 (the snapshot API that feeds these comparisons), ADR-087 (the test
kit they belong to)

## Context

Looks, controls and later whole applications have to be checked against reference files (specification 20.5,
21.1). Rasterizers differ in antialiasing, so an exact pixel comparison only works for some primitives. Open
questions were: how PNG files are read and written, how much deviation is allowed per kind of primitive, how two
backends (or CPU and GPU) are compared, who produces the references, and where the files live once the matrix of
look × backend × scale grows. For storage the specification listed the alternatives (point 24.16):

1. Everything in the main repository.
2. Git LFS.
3. A separate reference repository.
4. Only SVG and layout snapshots in the main repository.

For PNG I/O the alternative to libpng was Skia's codecs (PR #25).

## Decision

The test kit (`ngui::testkit`, `include/ngui/test/`) compares images and text against checked-in references.

- **PNG via libpng's simplified API**, not Skia's codecs, with limits of 16384 px per side and 16 M pixels, so
  that a forged header yields `OutOfRange` instead of a huge allocation. DisplayList snapshots are text from the
  Dump backend (numbers to three decimals with `std::format`, independent of the locale).
- **Named tolerances** from specification 21.2:

  | Primitive class | Tolerance |
  |---|---|
  | axis-aligned primitives without AA | `Tolerance::Exact()`, pixel-identical |
  | AA geometry | `AntiAliased()`: ≤ 1 % deviating pixels, max channel difference ≤ 32/255 |
  | gradients | `Gradient()`: max channel difference ≤ 3/255 |
  | text | `Text()`: ≤ 3 % deviating pixels in the bounding box |
  | two rasterizers on the same scene | `CompareRasterizers()`: mean channel difference ≤ 3/255, at most 0.5 % of pixels more than 64/255 apart |

  The rasterizer criterion, first local to the Blend2D comparison, was made shared in PR #119 and is calibrated
  with Skia against Blend2D and Skia on Mesa's llvmpipe against Skia's CPU raster.
- **Files** in `tests/snapshots/<Look>/<Scheme>/` named `<Suite>_<Name>.<Look>.<Scheme>.<Backend>.<Scale>x.<ext>`
  (one directory per look since PR #427, one per color scheme, `light` or `dark`, in it since 2026-12-17);
  snapshots without a look in `tests/snapshots/none/` without a scheme. A snapshot of a look is drawn in every look
  and both color schemes, so each scheme directory holds the same references. `--update-snapshots` or
  `NGUI_UPDATE_SNAPSHOTS=1` writes new references, but **a reference within tolerance is not rewritten**, so
  antialiasing noise produces no changes. A failing comparison writes an
  HTML report (reference, result, difference image or line diff), uploaded in CI as `snapshot-report-<Job>`. A
  changed reference is reviewed like code.
- **Storage in the main repository, without LFS** (option 1): PNG references for Skia at scales 1 and 2; Blend2D is
  checked against Skia by `CrossBackendTest` instead of having images of its own; SVG and text snapshots lie
  alongside. "If the directory grows considerably, the question is to be asked again" (spec 24.16). Asked again on
  2026-12-17, when every look in both schemes nearly quadrupled the directory: it stays in the main repository.
- **Conformance stages** (spec 21.4): C1 (core without gradients, Skia CPU, BeOS look), C1× (Skia and Blend2D
  pixel-identical for all axis-aligned primitives of the BeOS corpus), C2 (with gradients, Haiku look), G (GPU
  surface within the 21.2 tolerances of the CPU reference).

## Consequences

**Positive:**

- Comparisons and DisplayList snapshots run without Skia, in every compiler job; libpng sits in the vcpkg feature
  `tests` and stays out of the shipped SBOM.
- One shared, calibrated criterion for every backend-against-backend and GPU-against-CPU test.
- No extra tooling to clone or update references; reference changes are visible in the pull request diff.

**Negative:**

- Every look × backend × scale combination needs its own reference set (spec 21.3), and the repository grows with
  it (about 0.8 MB when 24.16 was recorded, just under 1 MB on 2026-12-01, 1.4 MB in 251 files before and 4.8 MB in
  986 files after the color schemes on 2026-12-17).
- The tolerances are "starting values, to be calibrated"; a tolerance that is too loose hides regressions.

**Neutral:**

- Not quite only Skia: three icon references (`IconUtilsTest_HaikuIcons*.none.lunasvg.1x.png`) are PNGs of the
  lunasvg renderer.
- `CONVENTIONS.md` 8.3 named Haiku screenshots as the references of 1:1 ports, and spec 21.4 stage C1 said
  "pixel-identical to the Haiku reference", until PR #271 (2026-12-02) aligned both with spec 24.11 (ADR-055).
- Recorded in PR #25, PR #15 (Dump backend), PR #119, PR #161, specification 21.2–21.4 and 24.16, and
  `CONVENTIONS.md` 8.3.

## History

- PR #25 (2026-11-23) gave only the pressed button of the BeOS look a self-generated reference, "because it
  replaces Haiku's inversion"; the other states were to get Haiku screenshots in M15. Spec 24.11 (2026-11-28) dropped
  Haiku references altogether; NewGUI generates all references itself (ADR-055).
- The gallery of controls, a reference since the Haiku look (2026-11-25) and shared with the Flat look (2026-11-26),
  was not given to the BeOS look, which was older. PR #426 (2026-12-17) added `BeLookSkiaTest_Gallery.be.skia` at
  scales 1 and 2, with the anti-aliasing tolerance, since the gallery's radio buttons, check marks and scroll arrows
  are not axis-aligned.
- Until 2026-12-17 the snapshots of the controls, the states, the pressed button and the window frames were drawn
  in the BeOS look only, and only in the light colors; the dark colors had two references. Since then every snapshot
  of a look is drawn in the looks `be`, `haiku` and `flat`, each in the light and the dark scheme, at scales 1 and 2
  (no scale 1.5). The galleries, states and pressed buttons of the three looks moved into one suite,
  `LookSkiaTest`. The Haiku look's `TextSkiaTest_LabelHalo` reference had been drawn with the BeOS look's fonts,
  because the look was not current; it was drawn anew.
