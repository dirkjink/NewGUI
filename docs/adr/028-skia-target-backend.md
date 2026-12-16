# ADR-028: Skia as target backend

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-026 (the rules that keep Skia behind the backend interface), ADR-029 (the second backend),
ADR-034 (CPU raster and the opt-in GPU path), ADR-042 (the text stack that supplies fonts and shaping), ADR-095
(dependencies through vcpkg), ADR-099 (the expat CVE exceptions), ADR-136 (Skia
built without expat)

## Context

The Canvas needs a first backend that renders the Core profile: glyph runs by glyph ID, clip regions, rounded
rectangles with a radius per corner, rings, gradients with up to four stops, caps and joins. The backend also has to
be obtained and built on Linux and Windows.

Alternatives for the backend (specification section 1 and appendix A):

1. **Dear ImGui (`ImDrawList`)** as the first backend, planned in drafts 0.1 to 0.3.
2. **Skia**, CPU raster first, GPU later.

Alternatives for obtaining Skia (specification 13.5 and open point 24.6): the vcpkg port `skia`, JetBrains'
prebuilt `skia-pack`, the builds of Aseprite, or an own `gn`/`ninja` build.

## Decision

**Skia is the target backend** (draft 0.4); the ImGui backend is rejected and kept only as a non-normative appendix.

Skia comes from the **vcpkg port `skia`** (PR #19), milestone 148 through the `builtin-baseline` of `vcpkg.json`.
NewGUI's feature `skia` enables only what it needs:

```json
{ "name": "skia", "default-features": false, "features": ["png", "freetype", "gl", "pdf"] }
```

`freetype` is listed directly without default features, so brotli and bzip2 stay out. Left out are Skia's SVG and
Skottie, Vulkan, Metal, Direct3D, fontconfig, HarfBuzz and ICU. Each `SkTypeface` is created from the font file of
the text subsystem (`SkFontMgr_New_Custom_Empty()->makeFromData()` via `Backend::AddFont()`). The milestone is
updated only deliberately and only with a full run of the golden-image tests (13.5). `SkiaBackend` lives in its own
library `ngui_skia`.

Reasons recorded:

- ImGui would have had to build nearly everything listed above itself and would only have contributed tessellation
  with AA and the GPU binding: 2,700–4,200 lines that would have been thrown away after a switch to Skia, against
  900–1,500 lines for the Skia backend. ImGui's advantages (simple build, small binary, GPU from day one) pay off
  only if a target system must do without Skia.
- No fontconfig, HarfBuzz or ICU in Skia: finding fonts, shaping and Unicode belong to the text subsystem;
  otherwise there would be two ways to shape and two ways to find fonts (overview 24.2). Without fontconfig, gperf
  and the Autotools are no longer needed on the build machine.
- The sources record no reason for the vcpkg port over `skia-pack` or the Aseprite builds.

## Consequences

**Positive:**

- One backend covers CPU raster, OpenGL, linear blending, PDF and PNG; the dependency tree stays in the vcpkg
  manifest.

**Negative:**

- Build cost: Skia from source took 4.1 min locally and 9.4–15 min on a CI runner (PR #19, PR #20); `libskia.a` is
  22 MB in Release and 525 MB in Debug. The Windows Skia job started outside the required check (PR #21).
- The port pulls in expat and abseil without use. expat cost vulnerability triage: OSV exceptions were needed from
  the first Skia PR on (PR #19, later PR #138 and PR #140), until ADR-136 built Skia without expat.

**Neutral:**

- Re-evaluate ImGui for an embedded target, a required very small binary or a pure GPU environment without Skia;
  R1–R3 (ADR-026) allow adding such a backend later.
- Specification 13.5 listed the three package sources as options until PR #271 (2026-12-02) pointed it to the choice
  recorded in open point 24.6.
- Recorded in specification sections 1, 13 and 24.6 and appendix A, overview section 24.2, PR #19, PR #20, PR #21
  and PR #161.
