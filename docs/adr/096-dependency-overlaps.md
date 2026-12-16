# ADR-096: Accepted overlaps between dependencies

**Status:** Accepted  
**Date:** 2026-11-30  
**Last updated:** 2026-12-16  
**Deciders:** Maintainer  
**Related:** ADR-094 (features as separate libraries), ADR-029 (Blend2D as second backend), ADR-068 and ADR-033
(icons with lunasvg/plutovg, always blended linearly), ADR-081 (AccessKit-C prebuilt), ADR-075 (system libraries
loaded at run time), ADR-099 (expat's advisories), ADR-136 (expat removed from the tree)

## Context

Every library NewGUI uses is complete in itself, so several bring capabilities another one has as well: rasterizers,
font readers, PNG and deflate codecs, a D-Bus client. Some of this duplication buys something, some is ballast,
and some could be avoided when the packages are set up. The feature overview (24.2, "Functional
overlaps") assesses each case. One alternative is recorded: rasterising icons with the active backend
instead of plutovg.

## Decision

**NewGUI accepts the following overlaps and avoids the others at package level.**

| Overlap | Who brings it | Assessment |
|---|---|---|
| Vector rasterizer | Skia, Blend2D and plutovg (under lunasvg, for icons) | wanted: icons look the same on every backend and always blend linearly; the price is a third rasterizer |
| Reading fonts, rastering glyphs | HarfBuzz, FreeType in Skia, Blend2D's font engine, stb_truetype in plutovg | unavoidable per backend; stb_truetype is ballast, Haiku's icons contain no text |
| PNG writing, deflate | libpng, Blend2D's own codec and deflate, stb in plutovg, SDL 3.4's PNG code | only libpng and Blend2D's codec are used |
| D-Bus client (Linux) | the system's libdbus (loaded by SDL and NewGUI) and zbus inside the static AccessKit library | real duplication with accessibility: two D-Bus stacks and two session-bus connections; "This cannot be avoided, because AccessKit comes prebuilt" |
| expat | a required dependency of Skia's vcpkg port and of libdbus | no use for NewGUI; avoided since ADR-136 (overlay ports without expat) |

Rasterising icons with the active backend instead of plutovg would save a rasterizer, but would cost backend
independence and the linear blending of icons, "that is why it is not planned".

**Avoided on purpose:** Skia without HarfBuzz, ICU and fontconfig (shaping, Unicode and font discovery belong to
the text subsystem alone); packages without default features (FreeType without brotli and bzip2, dbus without
systemd, SDL3 without audio and joysticks); small own implementations instead of large libraries (own `.mo`
reader instead of gettext, number and date formats from the C library or Windows instead of ICU, fontconfig loaded
at run time with self-declared functions).

## Consequences

**Positive:**

- Backends and the icon renderer stay exchangeable and self-contained; "That is the price of exchangeability".
- The costliest duplications (two shaping paths, two ways to find fonts) do not exist.

**Negative:**

- With accessibility on Linux a program holds two independent D-Bus stacks; only AccessKit could change that.
- expat was the largest ballast: it cost effort in assessing advisories (PRs #138, #140, #230), not performance.
  This ADR took it that only a Skia without expat could drop it, "which the vcpkg port does not offer"; Skia has the
  GN option `skia_use_expat` for it, and ADR-136 (2026-12-16) builds Skia and libdbus without expat.
- Binary size grows by the unused codecs and font readers.

**Neutral:**

- vcpkg builds libdbus for its headers (without `dbus-daemon` and expat since ADR-136); at run time the system's
  libdbus is used.
- The overview checked AccessKit's dependencies at the current upstream state, not at the 0.23.2 archive, and took
  the purpose of expat in Skia from the portfile without checking Skia's sources.
- Recorded in the feature overview 24.2 ("Functional overlaps", "Deliberately avoided", "Assessment"),
  introduced with PR #224.
