# ADR-047: View fonts as view state

**Status:** Accepted  
**Date:** 2026-11-30  
**Last updated:** 2026-12-23  
**Deciders:** Maintainer  
**Related:** ADR-045 (the BFont façade and the role fonts of a look), ADR-046 (spacing and false bold that the
mask can carry), ADR-050 (the looks that draw labels)

## Context

In Haiku every `BView` has a font (`SetFont()`, `GetFont()`, `StringWidth()`), and controls, list and menu items
measure and draw in it. NewGUI's controls first measured and drew in the role fonts of the text system only, and
several controls had private `StringWidth()` helpers. Without a view font, a ported program could not give a single
control a larger or different font, and the looks' `DrawLabel()` always drew in the plain role.

The stated scope: "introduce the font completely, in stages; without its own font a view follows the look". The
sources record no alternatives.

## Decision

`BView` gets Haiku's font API: **`SetFont(font, mask)`** (taking what the mask names: family and style, size, face,
spacing, false bold), **`GetFont()`, `SetFontSize()`, `GetFontHeight()`, `StringWidth()`**.

- **Default:** a view without `SetFont()` has the look's plain font and follows it; it measures exactly as before
  through the plain role, so all existing images stay pixel-identical.
- **Drawing:** `DrawContext::font` carries the view's font while recording; the three ported looks draw labels in it
  (until 2026-12-22 through the `CompatView` of the compatibility layer, which ADR-153 dissolved).
- **Coverage, in four PRs:** `BStringView`, buttons, check boxes and radio buttons; then the remaining controls
  (status bar, separator, spinners, box, text control label, sliders, menu field, tab view, option pop-up, colour
  control); then list and menu items; then `BColumnListView` and `BTextView`.
- **Kept as in Haiku:** scroll-bar width, `BAlert` icons and the `BScrollView` border scale with the system's plain
  font; `BBox` and `BSeparatorView` default to bold; `BTextView` takes the view font only at construction, and a
  later `SetFont()` does not change its text; row heights of `BColumnListView` stay as set.

## Consequences

**Positive:**

- Ported code that sets fonts on views works; all controls, items, tables and text fields follow their view's font.
- The private `StringWidth()` helpers in five controls are gone.

**Negative:**

- **API break:** `BListItem::Update(owner, text, font)` takes a third parameter; subclasses that override it must
  follow.
- Deviations from Haiku: `BListView::SetFont()` always re-measures its items (Haiku only inside a window); the
  `BColumnListView` header height follows its font (Haiku uses the plain font and would clip a large title).
- `SetFont()` always discards measured layout data, because `InvalidateLayout()` does nothing for a view that never
  reported its sizes.

**Neutral:**

- Recorded in PR #210, PR #211, PR #212, PR #213 and the overview section 5.5.
