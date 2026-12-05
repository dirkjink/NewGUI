# ADR-126: Outline row layout by the look

**Status:** Accepted  
**Date:** 2026-12-05  
**Deciders:** Maintainer  
**Related:** ADR-125 (sidebar lists), specification 18.17 (rows of lists)

## Context

`BOutlineListView` places a row's latch and its item as Haiku does: the latch a square as wide as the plain font's
size and one more, indented by the level times `DefaultItemSpacing()`, in the row's middle; the item from the latch's
right edge. A look could draw the latch (`DrawListLatch()`) and the text's inset (`ListRowTextInset()`), but not move
them.

macOS's outline views place them otherwise (measured for the macOS look in its screenshots
`listen-fokus-*.png`): the chevron's middle 18 to 19 points from the list's left edge and about 1 point below the
row's middle, the text of the top level from 28 points, each level 13 points further (12 in a source list). With 13
points of font size the macOS look drew the chevron 7 points in and the text after it.

## Decision

**The look lays out an outline row.**

```cpp
struct OutlineRowLayout {
    gfx::Rect latch;       // drawn there, a click toggles there (LatchRect())
    float     contentLeft; // the item's frame begins there
};

class ControlLook {                                                       // interface version 20
    virtual OutlineRowLayout OutlineRow(const TextSystem&, gfx::Rect row, std::int32_t level, ListKind) const;
};
```

- **One method for both:** the latch and the item depend on each other (the item follows the latch in Haiku, is
  independent of it on macOS); one answer keeps them consistent.
- **Every row:** with or without children, so that rows without a latch line up with those that have one.
- **The kind of list:** `Outline` or `SidebarOutline` (ADR-125), as macOS indents a source list less.
- **Default:** Haiku's formulas, moved from `BOutlineListView::LatchRect()` and `DrawItem()`, which now ask the look.

Recorded in specification 18.17.

## Consequences

**Positive:**

- A macOS look can place the chevron and the levels as macOS does.
- Haiku's looks are unchanged.

**Negative:**

- Plugins built for interface version 19 are refused (L12) and must be rebuilt.
- A subclass that overrides `LatchRect()` moves the latch's drawing and click, no longer the item; the item follows
  the look.

**Neutral:**

- `BColumnListView` places its latches itself (`_LatchRect()`); macOS's tables with outlines were not measured.
