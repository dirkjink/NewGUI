# ADR-116: List rows drawn by the look

**Status:** Accepted  
**Date:** 2026-12-03  
**Deciders:** Maintainer  
**Related:** ADR-106 (the window frame a look supplies), ADR-110 (sizes and parts of controls the look names)

## Context

In Haiku, a list's items draw their own selection: `BStringItem` fills its frame with the selection color, and
`BOutlineListView` and `BColumnListView` draw their latches as arrows of their own. The look has no say. macOS shows a
selected row across the whole row, inset and rounded, in the accent while the list has the focus and grey without
it, and its outline views have a chevron instead of an arrow. An item cannot draw that: in an outline list its frame
begins after the latch, and it does not know the list's focus.

## Decision

**The look may draw the selected rows, through the list; it names their text color and draws the latches.**

```cpp
class ControlLook {                                                       // interface version 12
    virtual bool       ListRowsByLook() const;                            // false
    virtual void       DrawListRowBackground(DrawContext&, gfx::Rect row, const gfx::Color& base,
                                             ControlStateFlags) const;    // the selection colour
    virtual gfx::Color ListRowTextColor(const Palette&, ControlStateFlags) const;
    virtual void       DrawDisclosure(DrawContext&, gfx::Rect, const gfx::Color& base, bool expanded,
                                      ControlStateFlags) const;           // Haiku's arrow
};
```

- **Rows:** With `ListRowsByLook()`, `BListView` (also for `BOutlineListView`) and `BColumnListView` draw every
  visible row's background across the list's width before the row, with `Activated` for a selected row and
  `Focused` while the list has the focus in the active window. `BStringItem` no longer fills a selected frame, and
  `BColumnListView` leaves its own selection colors aside.
- **Text:** the lists take the rows' text colors from `ListRowTextColor()`.
- **Redrawing:** `BListView` redraws on focus changes and window activation for such a look.
- **Latches:** `BOutlineListView::DrawLatch()` and `BColumnListView::DrawLatch()` draw through `DrawDisclosure()`;
  its default is the arrow both drew before.

Recorded in specification 18.17.

## Consequences

**Positive:**

- A macOS look can draw inset, rounded selections that span the latch and depend on the focus, and chevrons.
- Haiku's looks draw lists unchanged: the defaults reproduce the former drawing, and the lists' snapshots stay the
  same.

**Negative:**

- Plugins built for interface version 11 are refused (L12) and must be rebuilt.
- An application's own list items that fill their selection themselves draw over the look's row; they keep Haiku's
  appearance.

**Neutral:**

- Row heights, the dividers between the rows of a column list and the column headers stay as they are; a look may
  get a say in them once they are measured (row heights and column headers: ADR-118).

## Addendum: the kind of list (interface version 13)

The measurements of macOS 26 (in the macOS look's repository) showed that macOS draws the selected row of a table
inset and rounded, but the rows of an outline view and of a table with column headers across the whole width,
square. `DrawListRowBackground()` does not say which list a row belongs to. Interface version 13 adds

```cpp
enum class ListKind : std::uint8_t { List, Outline, Columns };
class ControlLook {
    virtual void DrawListRow(DrawContext&, gfx::Rect row, const gfx::Color& base, ControlStateFlags,
                             ListKind) const;                             // DrawListRowBackground()
};
```

and the lists call it instead of `DrawListRowBackground()`. A new method rather than a changed signature, so that the
rule of interface versions holds (new virtual methods at the end, L8), and with its own name, so that a look that
overrides one does not hide the other. Plugins built for version 12 are refused (L12).

## Addendum: one method for each part (interface version 24)

Interface versions 13 and 19 (ADR-125) added `draw_list_row()`, `list_item_text_color()` and `draw_list_latch()`, which
know the kind of list. The three methods above, now named `draw_list_row_background()`, `list_row_text_color()` and
`draw_disclosure()`, were called by nothing but the defaults of the newer ones, and a look had two places for the same
decision. Interface version 24 (2026-12-22) removes them; the defaults moved into the newer methods and draw the same. A
look that overrode one of the three overrides the newer method instead and leaves the kind unused. Plugins built for
version 23 are refused (L12).
