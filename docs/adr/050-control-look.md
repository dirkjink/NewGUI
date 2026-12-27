# ADR-050: Immutable, exchangeable ControlLook

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-051 (the looks ported from Haiku), ADR-052 (looks loaded as plugins), ADR-053 (window frames that
follow the look), ADR-045 (the role fonts a look names), ADR-019 (each window draws on its own thread)

## Context

In Haiku, controls delegate all drawing and metrics to `be_control_look`, a global object that cannot be switched
at run time: as the comment in `_fini_interface_kit_()` says, other threads might still be executing methods of the
old object. NewGUI draws every window on its own thread, wants to switch looks at run time and per window, and has
no global font or palette. Look metrics (insets, spacing, scroll-bar width) affect layout, so a switch cannot just
repaint.

Alternatives recorded:

1. Haiku's fixed global look without a run-time switch.
2. For the first look port: reading `Palette::Default()` and assuming font size 12 inside the look (PR #23),
   replaced a PR later.
3. For L9: `Caps` reporting a conformance level; not taken, because C1/C2/G "describe how far a backend is tested,
   not what it reports".

## Decision

**Interface.** `ngui::ControlLook` has Haiku's 55 pure virtual `BControlLook` methods in the same order and with the
same overloads, translated mechanically (`BView*` → `DrawContext&`, inclusive `BRect&` → half-open `gfx::Rect&`,
`uint32 flags` → `ControlStateFlags` with Haiku's bit values). Dropped: `updateRect`, `SetBackgroundInfo`,
`_Reserved*`, `PrintToStream`. Methods that measure or derive colours take `const TextSystem&` / `const Palette&`
as parameters (`SliderBarColor`, `ScrollBarWidth`, later the insets): "there is no global font and no global
palette". New methods are added at the end with a default implementation (L8), bumping the interface version
(2 when this was decided; `ControlLook::interface_version` in the code holds the current number).

**Immutability (L4).** All methods are `const`; a look has no mutable state after construction. Haiku's desktop
label caches (`fCachedOutline`, `fCachedWorkspace`, `fBackgroundInfo`) are dropped.

**Registry** (`LookRegistry`): one factory per id; a look is created once and shared as
`std::shared_ptr<const ControlLook>`. `SetCurrent(id)` checks compatibility against the backend's `Caps` (L9:
C1/C2 need `caps.core`, Extended needs every `extendedCaps`) and returns `NotFound` / `NotSupported` otherwise.
`SelectAtStart(setting)` falls back to `be` with a warning.

**Switching (18.5).** Each window takes its look as `shared_ptr` at the start of every layout and draw cycle (L10).
`SetCurrent()` replaces the current look and sends `kLookChanged` to every window when it really changed; a window
then invalidates its layout and all views, open menus included (L11). The old object lives until no cycle holds
it. `BWindow::SetControlLook(id)` gives one window its own look (e.g. a live preview), checked against that
window's backend; an empty id returns to the global look.

## Consequences

**Positive:**

- Run-time and per-window look switches, which Haiku cannot do; a stress test switches 200 times while three
  windows draw, clean under ThreadSanitizer.
- Specification 18.7's switch test holds: after a switch a window looks as if started in the new look, and
  switching back is pixel-identical.

**Negative:**

- Haiku's desktop-label caching cannot be ported; the halo had to be rebuilt without it (ADR-056).
- Looks have no access to the view tree (the flat button uses its base colour instead of the parent's low colour).

**Neutral:**

- `std::atomic<std::shared_ptr>` is missing in libc++, so the current look sits behind a mutex since PR #125.
- `LookInfo::requires` is named `required` (C++20 keyword).
- Recorded in PR #17, PR #24, PR #26, PR #44, PR #99, PR #125, specification sections 18.1–18.5 and 18.7, and the
  overview section 11.3.

## Addendum: a control gives its state (interface version 25)

`ControlLook::flags(const Control&)`, Haiku's `BControlLook::Flags()`, read the state out of a control, so the looks
knew the widgets, which are above them ([ADR-152](152-order-of-the-areas.md)). No look answered differently: Haiku's
looks have the same code, and the macOS look passed the call on. Interface version 25 (2026-12-22) removes it.
`Control::look_state()` returns the same flags, and the controls pass them to the look as before. A look that overrode
the function drops it; a program calls `control.look_state()` instead of `look.flags(control)`. Plugins built for
version 24 are refused (L12).

## Addendum: one function for the overloads with radii (interface version 26)

Haiku's class has the frame and the background of a button and of a menu field, and the background of a button with a
pop-up marker, three times each: without a radius, with one and with four. That is a convenience for the caller, but
each overload was a pure virtual function, so every look had ten functions that only passed the call on, and no
control calls them. Interface version 26 (2026-12-23) keeps the overloads for callers as ordinary functions. They call
one protected virtual function with optional radii, `std::nullopt` standing for the look's own: `do_draw_button_frame()`,
`do_draw_button_background()`, `do_draw_button_with_pop_up_background()`, `do_draw_menu_field_frame()` and
`do_draw_menu_field_background()`. The menu field background that takes the sides to draw has no radii and is
`do_draw_plain_menu_field_background()`; a look may draw other sides without an indicator, as Flat does, so the two
stay apart. The class has 45 pure virtual functions instead of 55.

A look overrides the six functions instead of the sixteen overloads. Plugins built for version 25 are refused (L12).

## Addendum: parts that share a call or a place (interface version 28)

A look for a theme that is not Haiku's (Yaru, the GTK theme of Ubuntu) could not follow it in five places, because
Haiku has one call or one place for two things. Interface version 28 (2026-12-27) lets a look tell them apart:

- the open title of a menu bar from the selected item of a menu (`draw_menu_bar_item_background()`,
  `menu_bar_item_text_color()`),
- the content of a tab view from a box (`tab_background()`),
- a box's label above its surface or inside the frame (`group_label_insets()`),
- a spinner's buttons beside the field or inside its frame (`spinner_button_insets()`, `draw_spinner_button()`),
- a check box, radio button, switch, slider thumb or tab under the mouse from one at rest (`ControlState::hover`).

The two placements are insets and not a flag, since only the look knows how thick its frame and its focus ring are.
Every default is what was there before. The controls give the hover state to every look; Haiku's slider thumb ignores
it, the other parts of the built-in looks never read it. A look built outside NewGUI that reacts to the state in one of
these methods shows it from now on.

Not chosen: a flag of `ControlState` for a title in a menu bar. A look that does not know the flag would fill the title
all the same, but every look would have to ask for it in the method for menu items.

## Addendum: labels, text fields and the ring of a button (interface version 29)

A look after GNOME's Adwaita differed from the theme where the widget, not the look, had decided. Interface version 29
(2026-12-27) hands these decisions over:

- the background of the text in a text field and a spinner (`text_control_background()`), which was the one of
  documents and showed as a box in a field of another color,
- the font role of the labels of buttons, groups and columns (`button_font_role()`, `group_label_font_role()`,
  `column_title_font_role()`) and the color of column titles (`column_title_text_color()`),
- a focus ring outside a button (`button_focus_insets()`, `draw_button_focus_ring()`),
- whether the desktop's interface font is used (`LookInfo::system_fonts`, [ADR-045](045-font-facade-and-roles.md)).

A translucent `text_selection_background()` now lies over the text view's background; an opaque one is as before.
Every default is what was there before, and the snapshots of the built-in looks are unchanged. Plugins built for
version 28 are refused (L12).

The room for the ring depends on the default button and not on the focus. Not chosen: drawing the ring beyond the
view's bounds. A view is clipped to them, and its neighbor would draw over the ring.
