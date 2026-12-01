# ADR-005: Go() on a pop-up menu that has a supermenu

**Status:** Accepted  
**Date:** 2026-12-01  
**Deciders:** Maintainer

## Context

`BPopUpMenu::Go()` opens a menu at a point of the screen and tracks it asynchronously. A pop-up menu can also
sit inside another menu: the menu of a BMenuField is a BPopUpMenu whose supermenu is the field's menu bar.

Open question Q11 of the defect analysis: when window code called `Go()` on such a menu, `MenuTracker` — which
for a pop-up root has no bar — climbed past the menu it opened into the field's bar. The bar's item got selected
and stayed selected after the menu closed; releasing over the bar chose and invoked the bar's own item.

Haiku's `BMenu::_Track()` hands tracking back to the supermenu as soon as the mouse leaves the menu, so in Haiku
such a `Go()` simply ended.

Options:

1. **Supported:** tracking started by `Go()` stays in the menu `Go()` opened and its submenus.
2. **Refused:** `Go()` on a menu with a supermenu returns `ErrorCode::InvalidArgument`.

## Decision

`Go()` on a pop-up menu with a supermenu is **supported** (option 1). `MenuTracker` gets a private helper:

```cpp
// the supermenu of menu, none for the root
BMenu* MenuTracker::_Outer(const BMenu* menu) const
{
	return menu == fRoot ? nullptr : menu->Supermenu();
}
```

It replaces the climbing in the wheel handling, both loops of `_Evaluate()` and the Left-arrow key. Outside the
opened menu the rules of a stand-alone pop-up apply: nothing is selected in the field's bar, and releasing there
closes the menu without a choice. Menu bars are unchanged, since there the root is the bar.

## Consequences

**Positive:**

- Programs may open a field's menu by code, e.g. from a keyboard shortcut, without corrupting the field.
- The rule is local to the tracker; no public API changes.

**Negative:**

- A deliberate deviation from Haiku, where such a `Go()` ended as soon as the mouse left the menu; documented in
  `PopUpMenu.h`.

**Neutral:**

- Implemented in PR #262.
