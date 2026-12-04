# ADR-118: Row heights and column titles by the look

**Status:** Accepted  
**Date:** 2026-12-03  
**Last updated:** 2026-12-04  
**Deciders:** Maintainer  
**Related:** ADR-116 (list rows drawn by the look), ADR-110 (sizes and parts of controls the look names)

## Context

With ADR-116 a look draws the selected rows of lists. The measurements of macOS 26 (in the macOS look's repository)
show what it still lacks:

- **Height:** macOS' rows are 24 points high, NewGUI's a line of text and 4 pixels (about 16). A macOS selection,
  inset and with a radius of 8.5, becomes a capsule around the text.
- **Text:** in a macOS table the text begins 19 points from the left, inside the selection inset by 10; NewGUI's
  items begin at the label spacing, outside it.
- **Column titles:** macOS' table header is a plain bar, 28 points high, with short lines between the titles, a line
  below, a chevron for the sort order and the sorted title in a heavier weight. `BColumnListView` draws button
  backgrounds, lines across the whole height and Haiku's arrow, all in its own code.

## Decision

**The look names the rows' height and text inset and draws the column titles' parts; the lists keep the layout.**

```cpp
class ControlLook {                                                       // interface version 14
    virtual float     ListRowHeight(float height) const;                  // height
    virtual float     ListRowTextInset(const TextSystem&, ListKind) const; // DefaultLabelSpacing()
    virtual float     ColumnTitleHeight(float height) const;              // height
    virtual void      DrawColumnTitleBackground(DrawContext&, gfx::Rect, const gfx::Color& base,
                                                ControlStateFlags) const; // DrawButtonBackground()
    virtual void      DrawColumnTitleSeparator(DrawContext&, gfx::Rect, const gfx::Color& line,
                                               const gfx::Color& light, BOrientation) const;
    virtual gfx::Rect SortIndicatorFrame(gfx::Rect title) const;           // 7 px, 4 from the right
    virtual void      DrawSortIndicator(DrawContext&, gfx::Rect, const gfx::Color& base, bool ascending,
                                        bool primary) const;               // Haiku's arrow
    virtual bool      BoldSortedColumnTitle() const;                       // false
};
```

- **Height as a function of the content's:** the look gets the height Haiku's measuring gives and returns the row's,
  so that a look can set a minimum (macOS) without knowing the font, and larger fonts still grow the rows. The items
  apply it in `Update()`; `BStringItem` centers its text in what is added. `BColumnListView` applies it to every row
  when laying them out and keeps `BRow::Height()` as asked; it lays them out anew when attached, since the window's
  look may differ from the default.
- **Text inset by the kind of list:** an outline list's text follows its latch and is not inset like a table's.
- **Column titles in parts:** background, lines and sort indicator are separate calls in Haiku's drawing order, so
  that the defaults reproduce it exactly; the title text stays the column's (`BColumn::DrawTitle()`), in the bold
  face when the look asks for it.

Recorded in specification 18.17.

## Consequences

**Positive:**

- A macOS look can give rows of 24 points with the text inside the selection, and a macOS table header.
- Haiku's looks draw lists unchanged: the defaults reproduce the former drawing, and the snapshots stay the same.

**Negative:**

- Plugins built for interface version 13 are refused (L12) and must be rebuilt.
- Items of the application that measure themselves without calling the base `Update()` keep their own height.

**Neutral:**

- The text inset of a column list's fields stays Haiku's (`BTitledColumn::kTextMargin`, which applications'
  own columns use too).
- Since interface version 17 a look may leave out the dividers between the rows of a column list
  (`ColumnRowDividers()`, default true), as macOS's tables have none.
