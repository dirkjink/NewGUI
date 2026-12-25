# ADR-159: Dark colors can be computed from the light ones

**Status:** Accepted  
**Date:** 2026-12-25  
**Deciders:** Maintainer  
**Related:** ADR-054 (system colors and following the system), ADR-107 (colors supplied by the look), ADR-140 (what
setters notify)

## Context

The dark colors are tables made by hand: Haiku's (`Palette::dark()`) or the look's own (`ControlLook::colors()`). The
question was whether dark mode could simply be the negation of light mode, and whether that could be chosen
independently of the look.

An application can compute such a palette and set it with `Palette::set_current()`, but the next change of look,
scheme or accent color overwrites it.

Alternatives for the computation:

1. Invert the finished picture. Icons and photos become negatives, and raised edges look sunken.
2. Invert each RGB component of the palette. The hues turn too: the yellow tab becomes blue, success magenta.
3. Invert the lightness of HSL. The hue stays, but lightness is not what the eye sees: Haiku's yellow tab has a
   lightness of 0.5 and stays bright, while its text turns white.
4. Invert the perceived brightness and keep the hue.

## Decision

**The application chooses where its dark colors come from**: `DarkColors` {`designed`, `inverted`}, set with
`Application::set_dark_colors()` or `NGUI_DARK_COLORS=designed|inverted`. The default is `designed`, the tables as
before.

- **`inverted` uses alternative 4** (`Palette::with_inverted_brightness()`): each color gets 255 minus its perceived
  brightness, the measure `Palette::is_dark()` uses, too.
- **Some roles keep their color:** shine and shadow, the desktop, success and failure, and the four roles that
  `Palette::with_accent()` sets.
- **It applies to every look.** In the dark scheme `details::apply_color_scheme()` asks the look for its light colors,
  or takes Haiku's, and inverts them. The accent color is in them already, and its roles are kept.

## Consequences

**Positive:**

- Every look, also one of an application's own, gets dark colors that follow its light ones.
- Existing applications and the reference snapshots of the dark scheme are unchanged.

**Negative:**

- Computed colors are not tuned. A look with carefully chosen dark colors looks better with `designed`.
- A look that draws text on an accent-colored selection gets the selection's roles inverted as well: they are not
  among the accent's four.

**Neutral:**

- A look is asked for its light colors although the application shows dark ones; it can tell from
  `Palette::is_dark()` of the palette it draws with.
