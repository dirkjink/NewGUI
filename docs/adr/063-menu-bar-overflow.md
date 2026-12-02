# ADR-063: Menu bar overflow »

**Status:** Accepted  
**Date:** 2026-11-29  
**Deciders:** Maintainer  
**Related:** ADR-058 (the tracking that holds the items while menus are open), ADR-062 (the layout that decides
which items fit)

## Context

When a `BMenuBar` is narrower than its items, Haiku simply cuts off the menus that do not fit ("Haiku schneidet
die überzähligen Menüs einfach ab", overview 8). Before this decision NewGUI's bar instead held its window at the
full width of all menus, because its minimum size was the width of every item.

Alternatives:

1. Clip the extra menus, as Haiku does.
2. Offer the menus that do not fit in an overflow menu at the end of the bar.

## Decision

A bar too narrow for its items shows a trailing **"»" item** that opens a menu with the items that do not fit,
including their submenus (option 2; "das geht über Haiku hinaus, wie entschieden", PR #178).

- The bar's items stay as they are: `CountItems()` and `ItemAt()` do not change. The "»" menu holds **proxies**:
  a proxy for an item with a submenu borrows that submenu (its `Superitem()` is the proxy meanwhile, the item's
  `Submenu()` stays the same); a proxy without a submenu calls the item's `Invoke()`. Label, enabled and marked
  state are copied before each opening.
- The bar's layout decides which items fit, also after `FrameResized()`. While menus are open the split stays
  as it is, because the tracking holds the items; afterwards the bar is arranged anew.
- The mouse hits "»"; the arrow keys reach it as the last title and skip hidden items; shortcuts apply to the
  visible items in the bar and to the proxies in the "»" menu; `StartMenuBar()` with the index of a hidden item
  opens "»" at its proxy.
- `OverflowItem()` (NewGUI) returns "»" while it is needed, otherwise `nullptr`.
- `MinSize()` of a bar is its first item plus "»".

## Consequences

**Positive:**

- A window with a menu bar can be made narrower than its menus, and every menu stays reachable.
- The public item list is unchanged, so code that walks the bar's items sees no difference.

**Negative:**

- More state in `BMenuBar`: submenus are lent to proxies and must come back; `RemoveItem()` always returns an item
  with its own submenu. The fuzz target `MenuBar` checks that every submenu is with its item or exactly its proxy.

**Neutral:**

- Listed in overview 25.1 among the places where NewGUI goes beyond Haiku.
- Recorded in PR #178 and overview section 8.
