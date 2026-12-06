# ADR-054: System colours: Haiku palettes following the system

**Status:** Accepted  
**Date:** 2026-11-27  
**Last updated:** 2026-12-02  
**Deciders:** Maintainer  
**Related:** ADR-050 (the per-cycle snapshot the palette copies), ADR-075 (libdbus loaded at run time),
ADR-087 (the test environment that fixes the colours)

## Context

Haiku's UI colours are named roles (`ui_color()`), with light defaults and a dark table in
`headers/private/interface/DefaultColors.h`, and its Appearance preferences derive dependent colours from a chosen
one. Host systems offer a light/dark choice and often an accent colour. Specification section 24, point 9 asked:
take over Haiku's defaults, or read colours from the host (e.g. dark mode)? The answer was "both". SDL reports
light/dark but no accent colour.

The sources record no further alternatives and no reason beyond "both".

## Decision

**Palettes and roles.** NewGUI ships Haiku's light and dark default colours (`Palette::Dark()` =
`_kDefaultColorsDark`); a look may bring its own instead ([ADR-107](107-look-colours.md)). `Palette::SetCurrent()` sends `kColorsUpdated` (Haiku's `B_COLORS_UPDATED`) to every window,
which passes it to its views and popups and takes the palette per frame, as it takes the look. Views store colour
roles (`SetViewUIColor()`, `ViewUIColor()`, `AdoptParentColors()`), resolved while drawing; about 20 toolkit spots
moved from `Palette::Default()` to roles.

**Following the system.** `BColorScheme` {`System`, `Light`, `Dark`}, default `System`, set with
`BApplication::SetColorScheme()` or `NGUI_COLOR_SCHEME=light|dark|system`. Under SDL, `SDL_GetSystemTheme()` gives
the scheme and `SDL_EVENT_SYSTEM_THEME_CHANGED` becomes `kSystemColorsChanged`, live.

**Accent colour.** `Palette::WithAccent()` sets the accent as the progress-bar colour and derives highlight,
marking and keyboard-focus colours with Haiku's `ColorsView::_SetColor()` formulas (own `Hsl` with Haiku's
rounding). It applies only with `BColorScheme::System`, and only while the application takes the system's accent:
`BAccentColor` {`System`, `Look`, `Custom`}, default `System`, set with `BApplication::SetAccentColor()` or
`NGUI_ACCENT_COLOR=system|look|#rrggbb` (added 2026-12-06, so that a look's own accent colours can stay on any
desktop). `Custom` is the application's own colour (`SetAccentColor(gfx::Color)`), applied in every scheme.
NewGUI reads the accent itself, live:

| System | Source | Changes |
|---|---|---|
| Linux | desktop portal `org.freedesktop.appearance` / `accent-color` | `SettingChanged`, own session-bus connection |
| Windows | `HKCU\Software\Microsoft\Windows\DWM`, `AccentColor` | `RegNotifyChangeKeyValue` on its own thread |
| macOS | `NSColor.controlAccentColor` | `NSSystemColorsDidChangeNotification` |

## Consequences

**Positive:**

- Applications follow light/dark and the accent colour of the system without restart.
- The colours themselves stay Haiku's: its light and dark tables and its Appearance derivation formulas.

**Negative:**

- Three platform-specific accent readers, because SDL has none; the libdbus `dlopen` code was factored into
  `platform/sdl3/Dbus.{h,cpp}` and is shared with notifications.
- A desktop without an accent colour (GNOME before 47) yields none.

**Neutral:**

- `TestEnvironment` always selects Haiku's light colours, "so that tests and snapshots stay fixed".
- Recorded in PR #148, PR #149, PR #150, PR #157, specification section 24 point 9 and the overview section 12.
