# ADR-107: System colours supplied by the look

**Status:** Accepted  
**Date:** 2026-12-02  
**Deciders:** Maintainer  
**Related:** ADR-054 (Haiku's palettes, which stay the default), ADR-050 (the ControlLook interface the method
joins), ADR-052 (look plugins, which can now bring colours), ADR-106 (the window frame a look supplies the same way)

## Context

[ADR-054](054-system-colours.md) shows Haiku's light or dark palette, chosen by the system or the application, with
the system's accent colour derived by Haiku's Appearance formulas. `detail::ApplyColorScheme()` set these two
palettes and nothing else; specification L3 made the palette an axis independent of the look.

A macOS look (Liquid Glass) needs macOS's colours, light and dark: a white window background instead of Haiku's
grey, its own selection and text colours. An application could set them with `Palette::SetCurrent()`, but the next
light/dark switch or accent change of the system would overwrite them with Haiku's.

The options were:

1. The look supplies its palettes, and NewGUI uses those of the application's current look.
2. The application sets the light and dark palettes NewGUI switches between (`BApplication::SetPalettes()`).
3. No change in NewGUI: the application sets the palette itself and gives up following the system.

The fonts already follow the look (`LookInfo::fonts`, specification 24.9): choosing a look changes the text
system's role fonts.

## Decision

**The look supplies its colours (option 1),** as it names its fonts.

```cpp
class ControlLook {                   // interface version 4
    virtual std::optional<Palette> Colors(bool dark, const std::optional<gfx::Color>& accent) const;  // nullopt
};
```

- `detail::ApplyColorScheme()` asks the application's current look (`LookRegistry::Default().Current()`) for its
  colours, light or dark as before, with the system's accent colour when the application follows the system. A
  look without colours (`std::nullopt`, the default, all three built-in looks) gets Haiku's, as before.
- `LookRegistry::SetCurrent()` applies the colour scheme again when the default registry's look changes, before
  the windows hear `kLookChanged`; the palette reaches them as `kColorsUpdated`.
- The look applies the accent colour by its own rules (macOS uses the accent as it is, Haiku derives lighter and
  darker shades).
- A window's own look (`BWindow::SetControlLook()`) does not change the application's colours.

Recorded in specification 18.10 (rule L15), L3, 18.2 and section 24 point 9.

## Consequences

**Positive:**

- Choosing a look such as the macOS one brings its colours; light/dark and the accent still follow the system.
- Haiku's looks and every existing application are unchanged.

**Negative:**

- Plugins built for interface version 3 are refused (L12) and must be rebuilt.
- Look and palette are no longer fully independent: an application that wants Haiku's colours with a look that
  has its own must set the palette itself again after each change.

**Neutral:**

- The palette stays process-wide; a preview window in another look shows that look's controls in the
  application's colours.
