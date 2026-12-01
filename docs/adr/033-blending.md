# ADR-033: Gamma-naive blending by default, linear for icons

**Status:** Accepted  
**Date:** 2026-11-28  
**Deciders:** Maintainer  
**Related:** ADR-026 (the `linearBlending` capability), ADR-034 (CPU and GPU paths, cost of linear blending),
ADR-037 (the colour model), ADR-068 (icons drawn with lunasvg)

## Context

Where something semi-transparent is drawn, two colours are mixed. Mixing the stored sRGB values (gamma-naive) makes
transitions slightly too dark; mixing in linear light looks more natural (overview 3.8). Haiku does both: its
app_server draws gamma-naively, while its icon renderer (`src/libs/icon/IconRenderer.cpp`) sends colours through a
2.2 gamma table (`GammaTable::dir()`), blends in 8 bits and converts the pixels back (`apply_gamma_inv()`). lunasvg
blends in sRGB, so semi-transparent shadows and antialiased edges of Haiku's icons came out darker than in Haiku
(PR #154).

Open point 24.1 asked: gamma-naive like Haiku (default), or linear like modern Skia?

## Decision

**Both, as in Haiku** (open point 24.1, decided 2026-11-28):

- **Canvas, default gamma-naive:** `gfx::Blending::Encoded`, like Haiku's app_server.
  `BApplication::SetBlending(gfx::Blending::Linear)` or `NGUI_BLENDING=linear|encoded` switches all windows to
  linear light (PR #155). A change sends `kBlendingChanged` to every window; windows and their popups redraw
  everything.
- **Skia, CPU and GPU:** with `Linear`, Skia draws into `kSRGBA_8888` with linear sRGB; pixels stay 8-bit sRGB, and
  colour values keep their meaning (0.5 stays 128). `Pixels()` converts to the CPU presenter's format (premultiplied
  in encoded values). A GPU surface draws into such a target and copies it at the end of the frame into a
  framebuffer bound as sRGB.
- **Capability:** `Caps::linearBlending` and `Backend::SetBlending()`. Backends without it (Blend2D, dump, export)
  stay `Encoded`.
- **Icons always linear** (PR #154): `svg::detail::IconGamma` is Haiku's table (`agg::gamma_lut<int8u, int8u>(2.2)`
  with AGG's rounding). `LinearizeColors()` passes the colours of an SVG (`fill`, `stroke`, `stop-color`,
  `flood-color`, `lighting-color`, `color`) through `dir()` before lunasvg draws, and `LunaSvgRenderer` converts the
  pixels back through `inv()`; alpha is unchanged.

## Consequences

**Positive:**

- Icons appear as bright as under Haiku: half black on white gives 186, as in Haiku, instead of 128.
- The default keeps Haiku's look and the existing reference images; linear light is one switch away.

**Negative:**

- Linear blending on the CPU costs about eight times as much (over 100 ms per full frame at 3840 × 2160, PR #158).
- Only Skia blends linearly; with Blend2D the switch has no effect (icons still blend linearly, since lunasvg does it
  independently of the backend).
- The canvas in linear light gives 188 for half black on white, Haiku's 8-bit icon table gives 186; the two linear
  paths are not bit-identical.

**Neutral:**

- The icon snapshots and the alert snapshots were regenerated with the change (PR #154).
- Recorded in specification sections 4.3 and 24 (point 1), overview sections 3.8 and 12.4, PR #154, PR #155 and
  PR #157.

## History

- Specification draft of 2026-11-22, section 4.3: one blend mode (SrcOver), mixed in sRGB-encoded space like Haiku
  and Skia without a colour space; linear blending listed as open. Section 4.3 still carries that sentence; open
  point 24.1 records the decision above.
