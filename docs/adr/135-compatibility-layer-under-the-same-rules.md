# ADR-135: The compatibility layer under the project's rules

**Status:** Superseded by ADR-153 (2026-12-22)  
**Date:** 2026-12-13  
**Last updated:** 2026-12-22  
**Deciders:** Maintainer  
**Related:** ADR-011 (the compatibility layer this renames), ADR-134 (whose exception for the layer this ends),
ADR-018 (names describe the effect), ADR-012 (the deviations the ports mark)

## Context

ADR-134 kept an exception for the internal compatibility layer `ngui::compat` (ADR-011) and for the 1:1 ports of
Haiku's ControlLooks over it. Those 27 files kept the names of Haiku's coding guidelines (`BRect`, `InsetBy()`,
`fMember`, `_PrivateMethod()`, `B_` constants, `int32`). Their files turned off the clang-tidy checks that would
change that style: `readability-*`, `modernize-*`, `misc-const-correctness` and
`bugprone-reserved-identifier`. The reason was to keep them comparable with Haiku's text, so that a diff against
Haiku shows only real changes and Haiku's fixes are easy to take over.

That made the files an island with its own rules. With the template's clang-tidy stages (CONVENTION.md,
section N1), every new check group would have needed a further exception there. The layer also repeated what NewGUI
already has: the control states, borders, arrows, frame and background types, hash marks, colors, tints,
alignments and orientations each existed twice, as a Haiku constant and as a NewGUI enum, joined by conversion
functions in the adapter `PortedLook`.

Options:

1. **Keep the exception** and add the new check groups to it.
2. **One rule set for all code:** the layer and the ported looks follow every rule of CONVENTION.md, names
   included.

## Decision

**The compatibility layer and the ported ControlLooks follow the same rules as all other code** (option 2). Their
files have no `NOLINTBEGIN` exemption. Like any other code, a single line may keep a `NOLINTNEXTLINE` with its
reason.

### Names

| Haiku | Now |
| --- | --- |
| Classes with `B` (`BRect`, `BControlLook`, `BFont`) | without `B`, in `ngui::compat` (`compat::Rect`, `compat::ControlLook`, `compat::Font`) |
| `BView` (an alias) | `compat::CompatView`, the class it stood for |
| `rgb_color`, `font_height` | `compat::RgbColor`, `compat::FontHeight` |
| `int32` … `uint64` | `std::int32_t` … `std::uint64_t`; `support_defs.hpp` is gone |
| Methods `InsetBy()`, private `_DrawFrame()` | `inset_by()`, `draw_frame()` |
| Members `fState`, constants `kHoverTintFactor`, output parameters `_left` | `state_`, `hover_tint_factor`, `left` |
| Locals and parameters `updateRect` | `update_rect` |

Where a new name would collide with another one, it gets a name that says how it differs: the private
`_DrawButtonFrame()` becomes `draw_button_frame_with_radii()` next to the public `draw_button_frame()`, and the Flat
look's `kRadius` becomes `default_radius` next to parameters named `radius`.

### Haiku's constants

**Haiku's `B_` constants are enums.**

- **NewGUI's own enum where one exists.** The control states, borders, arrows, knobs, frame and background types
  are `look::ControlState` (with `look::ControlStateFlags`), `look::Border` (`look::BorderFlags`),
  `look::ArrowDirection`, `look::KnobStyle`, `look::FrameType` and `look::BackgroundType`. The hash marks are
  `HashMarkLocation` and the colors `look::ColorRole`. Orientation, alignment and border style use the enums of
  `layout` and `ngui`. The tab sides use `look::Border`, line caps and joins `gfx::Paint::Cap` and `Join`, truncation
  `text::TruncationMode`, and the font mask `text::FontModeFlags`. The aliases and the conversions in `PortedLook`
  are gone.
- **A scoped enum of the layer otherwise:** `compat::Pattern`, `compat::DrawingMode`, `compat::SourceAlpha`,
  `compat::AlphaFunction`, and the flag enum `compat::CompatViewFlag` for `B_SUBPIXEL_PRECISE`.
- **Values that are not integers** (tints, `B_SIZE_UNSET`, `B_SIZE_UNLIMITED`) use NewGUI's constants
  (`look::no_tint`, `layout::size_unset` …); an enum cannot hold a float.

Comments keep Haiku's names where they point to the original (`Ported from Haiku: BControlLook::DrawLabel()`).

## Consequences

**Positive:**

- One rule set: every clang-tidy stage applies to the whole code base without exceptions to maintain.
- The ported looks read like the rest of NewGUI. Their flags are type-safe (`flags.has(...)` instead of
  `flags & B_FOCUSED`), and the adapter passes NewGUI's enums straight through.

**Negative:**

- A diff against Haiku's text no longer lines up name by name. Taking over a fix from Haiku means translating its
  names, which is the price of option 2.
- One large renaming change to the layer, the three looks and the code that uses them.

**Neutral:**

- The drawing stays the same: the snapshot tests compare the pixels before and after.
- ADR-011's mapping rules (inclusive rectangles, pixel centers, `PushState()` as `Save()`) are unchanged; only the
  names changed.
- Since 2026-12-22 the layer is gone (ADR-153). That ported code follows every rule holds on (CONVENTION.md, section N3).
