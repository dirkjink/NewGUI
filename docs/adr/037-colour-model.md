# ADR-037: sRGB colours, not premultiplied; hard gradient stops

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-029 (Blend2D's gradient subdivision), ADR-030 (the other gfx base types), ADR-033 (how colours are
blended)

## Context

The Canvas needs one definition of colour and gradient that every backend renders the same way. Haiku's
`rgb_color` holds 8-bit sRGB values; its looks use linear gradients with offsets in `[0, 255]`, among them the
"glossy" pattern with stops at 132/136. Backends work internally with premultiplied alpha, and interpolating a
gradient premultiplied or not gives visibly different colours between stops of different opacity.

Alternatives for gradient interpolation (PR #20): non-premultiplied, or premultiplied, which over white gives
(128, 128, 255) instead of (191, 128, 191). Specification section 8 said nothing about two stops at the same offset
(PR #12).

## Decision

- **Colour** (specification 4.3, PR #10): `gfx::Color{r, g, b, a}` as `float` in `[0, 1]`, **sRGB-encoded and not
  premultiplied**; `FromRgba8()` converts `rgb_color`. Backends may premultiply internally. `PixelData` for images is
  RGBA8, not premultiplied, sRGB-encoded. Bitmaps with a colour key (`B_TRANSPARENT_COLOR`) are converted to alpha on
  import; there is no colour-key semantics at run time (specification 9).
- **Linear gradients only, 2 to 4 stops** (specification 8, PR #12): `LinearGradient::Create()` validates count,
  ascending offsets in `[0, 1]`, valid colours and finite points and returns `std::expected<LinearGradient, Error>`.
  `t = clamp(dot(q − p0, p1 − p0) / |p1 − p0|², 0, 1)`, piecewise linear between stops, **not premultiplied** in
  sRGB-encoded space; `p0 == p1` gives the last stop's colour. `HaikuGradientOffset()` converts with
  `offset / 255`.
- **Hard stops like CSS:** two stops at the same offset form an edge, and exactly on the edge the later stop wins.
  The decision was put to review in PR #12; Haiku's glossy stops are not a hard edge, so only self-built gradients
  are affected.
- **Where gradients apply:** with every fill and stroke operation except `DrawLines` (colour per line) and
  `DrawImage`; text is drawn in solid colour only, a gradient is ignored for `DrawGlyphRun` (specification 10).
- **Backends:** Skia uses `SkShaders::LinearGradient` with `InPremul::kNo` (PR #20); Blend2D subdivides stops of
  different opacity into 16 steps (ADR-029).

## Consequences

**Positive:**

- One colour type for the whole API, with the same sRGB encoding as Haiku's `rgb_color`.
- Gradients look the same on Skia and Blend2D.

**Negative:**

- Backends that interpolate premultiplied need emulation (Blend2D's 16 steps).
- No radial or conic gradients and no gradient text in the Core profile.
- Gradient pixel tests need a tolerance of 3/255 (PR #20).

**Neutral:**

- Fuzzing `ColorAt()` found that with all stops at offset 1 the colour beyond `p1` was the first stop's; the
  unclamped `t` now decides the ends (PR #12).
- Recorded in specification sections 4.3, 8, 9 and 10, PR #10, PR #12 and PR #20.
