# ADR-125: Sidebar lists

**Status:** Accepted  
**Date:** 2026-12-05  
**Deciders:** Maintainer  
**Related:** ADR-124 (text selection by the look), specification 18.17 (rows of lists)

## Context

macOS draws the list beside a window's content, its sidebar (`NSOutlineView` and `NSTableView` in the style
`.sourceList`, as in the Finder and Mail), unlike its other lists (measured for the macOS look,
`docs/mac-look-masse.md` section 6 there):

- a tinted background over the whole list (#E4E5E4, dark #494B4A) instead of the window's;
- the selected row 10 pt in from the sides and rounded, in another blue (#006DF2, dark #259FFF); without the focus
  grey with the text in the accent color, where a table keeps the text's color;
- darker latches (#656565 instead of #7F7F7F).

Haiku has no such list. Through interface version 18 a look knows a list only by its class (`ListKind::List`,
`Outline`, `Columns`); nothing tells it that a list is a sidebar, and the text color and the latch do not even get
the kind.

## Decision

**The application marks a list as a sidebar; the look gets the sidebar as a kind of list of its own.**

```cpp
class BListView {                                    // NewGUI
    void     SetSidebar(bool sidebar);               // not marked by default
    bool     IsSidebar() const;
    ListKind LookKind() const;                       // List, Outline, SidebarList, SidebarOutline
};

enum class ListKind { List, Outline, Columns, SidebarList, SidebarOutline };

class ControlLook {                                                                        // interface version 19
    virtual std::optional<gfx::Color> ListBackground(const Palette&, ListKind) const;     // nullopt
    virtual gfx::Color ListItemTextColor(const Palette&, ControlStateFlags, ListKind) const; // ListRowTextColor()
    virtual void       DrawListLatch(DrawContext&, gfx::Rect, const gfx::Color& base, bool expanded,
                                     ControlStateFlags, ListKind) const;                  // DrawDisclosure()
};
```

- **Mark:** an application property, as the application knows the list's role; a `BOutlineListView` is marked the
  same way (it is a `BListView`). Changing it recomputes the rows (the look may give them another height or text
  inset) and redraws.
- **Two kinds:** `SidebarList` and `SidebarOutline`, not a flag beside the kind, so that every hook that already takes
  the kind (`DrawListRow()`, `ListRowTextInset()`) sees it, and a sidebar outline still differs from a flat sidebar
  (its text follows the latches).
- **Background:** with a color, the list fills its whole area with it before the rows, also when it is empty, and
  the rows and latches are drawn on it (`base`).
- **New names, not overloads:** `ListItemTextColor()` and `DrawListLatch()` take the kind; overloads of
  `ListRowTextColor()` and `DrawDisclosure()` would hide the older ones in a look that overrides only one
  (`-Woverloaded-virtual`). The lists, the column list too, call only the new ones; their defaults call the old ones,
  so looks that override only those draw as before.

Recorded in specification 18.17.

## Consequences

**Positive:**

- A macOS look can draw a source list; other looks may draw sidebars as their platform does.
- Haiku's looks are unchanged: a sidebar in them is drawn as any list.

**Negative:**

- Plugins built for interface version 18 are refused (L12) and must be rebuilt.
- An application must mark its sidebars; Haiku code ported unchanged has none.

**Neutral:**

- The scroll view around a sidebar keeps its border; macOS's has none, which the application chooses with
  `B_NO_BORDER`.
