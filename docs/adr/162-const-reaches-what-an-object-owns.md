# ADR-162: `const` reaches what an object owns

**Status:** Accepted  
**Date:** 2026-12-25  
**Deciders:** Maintainer  
**Related:** ADR-015 (`std::expected` errors and `unique_ptr` ownership), ADR-137 (`[[nodiscard]]` on lookups), ADR-153
(the end of the compatibility layer)

## Context

NewGUI took over Haiku's lookups with their signatures: `View::child_at()`, `Window::find_view()`, `Menu::item_at()` and
others are `const` and return a pointer that is not. A text search over the library's headers on 2026-12-25 found about
120 `const` functions with such a result. A function that got a `const View&` could therefore change everything below
it:

```cpp
void inspect(const View& view) { view.child_at(0)->hide(); }  // compiled
```

Neither the compiler nor clang-tidy reports that: `const` on a member function covers the pointers an object holds, not
what they point to. Two places went further. `View::find_view()` cast `const` away from the view itself when its own
name matched, and `Clipboard::data()` handed out a changeable message of a `const` clipboard, for which the member was
`mutable`.

The options:

1. Leave it, as Haiku does.
2. Make the lookups non-`const`. Code that only reads could then no longer take a `const View&`.
3. Pairs: the function on an object returns `T*`, the function on a `const` object returns `const T*`.

## Decision

Option 3, for what an object owns.

- **What an object owns is as `const` as the object.** A lookup of a child, an item, a column, a part or a message the
  object owns is a pair: `T* f()` and `const T* f() const`.
- **The view tree counts as a whole.** `parent()`, `next_sibling()` and `previous_sibling()` are pairs too, although a
  view does not own its parent; otherwise `view.parent()->child_at(i)` would lead from a `const` view back to a
  changeable one. In a window, the focus view and the view under the mouse are parts of its tree.
- **A reference to something else stays as it is.** `View::window()`, `Handler::looper()` or `ScrollBar::target()` are
  `const` and return `T*`: the object only knows the other one.
- **No `const_cast` for a pair.** A longer search is one function template for both, a short one is written twice.
- **A function that changes nothing is `const`**, virtual ones included. Exceptions are the size queries
  (`min_size()`, `preferred_size()`, `LayoutItem::frame()` and their kind) and what asks them: overrides may compute
  their layout on demand, and `const` would ask for a `mutable` cache in each. `TextSystem::add_font()` stays `const`,
  which there means thread-safe, as its documentation says.

The view tree of `View` and `Window`, `Clipboard::data()`, menus, lists and layouts follow the rule. The default button
and the menu bar of a window, the messages of the controls and lists, and the parts of the remaining widgets
(`TabView::tab_at()`, `TextField::text_view()` and their kind) do not yet; until they do, their lookups are as before.

## Consequences

**Positive:**

- A `const View&`, `const Window&` or `const Clipboard&` in a signature says that the function changes nothing in it.
- `view.cpp` needs no `const_cast` and `Clipboard` no `mutable` message.

**Negative:**

- Code that changed a view through a `const` one no longer compiles. It takes the object without `const`.
- An override of `TextView::accepts_drop()` or `TextView::can_end_line()` has to be `const` as well.
- Each pair is documented twice.

**Neutral:**

- `const_view.window()->root_view()` still leads to changeable views, through a reference to the window.
- No check of the CI finds a new lookup that breaks the rule; that is left to the review.
