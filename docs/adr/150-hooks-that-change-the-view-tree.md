# ADR-150: Hooks that change the view tree

**Status:** Accepted  
**Date:** 2026-12-21  
**Deciders:** Maintainer  
**Amended:** 2026-12-22 (hooks of the widgets, views added again), 2026-12-23 (the primitives as built, `invoke()`)  
**Related:** ADR-138 (the failure contract, which covers bad arguments, not hooks), ADR-149 (the file-size limit
whose refactoring this decision comes from), ADR-093 (the benchmarks)

## Context

A hook of a view runs synchronously on the window's thread, and Haiku's applications change the tree from inside
hooks: a `MessageReceived()` removes its own view, a `Draw()` opens a menu, a `LayoutInvalidated()` closes a popup.
NewGUI promises this in the class comment of `View` (`view.hpp`, "Hooks and the tree"): a hook that the tree is
walked with may add, remove and destroy views, its own view included; the walk goes on with the views that are
still there. No ADR records that promise or its limits. Finding 3 of the architecture review of 2026-12-20 counts
about 50 guard sites in `view.cpp` and `window.cpp`, and 17 of 40 commits on the two files since the earlier
review add one guard each.

The promise is kept walk by walk, with these helpers (uses in the library's sources on 2026-12-21):

| Helper | Question it answers | How | Uses |
|---|---|---|---:|
| `details::ViewWatch` | Was this one view destroyed, taken out of its parent or out of its window? | A thread-local stack of watches that `~View()`, `detach()` and `remove_child()` mark | 21 |
| `details::for_each_child_still_there()` | Is this child still a child of its parent? | A copy of the child list; each pointer looked up in the live list before its visit | 4 |
| `details::visit_pending_children()` | Which children are still to be attached or detached? | By index; starts over when the list moved | 2 |
| `Window::visit_views_that_stay()` | Is this view still in the window? | A list made before the first hook; after any detach (`views_detached_`) the rest is looked up among the window's views | 5 |
| `Window::to_listeners()` | Is this view still a listener? | A copy of the listener list; each pointer looked up in the live list | 5 |
| `Window::for_each_popup()` | Which popups are still open and not visited? | Handler tokens of the visited popups | 7 |
| `details::DispatchedMessage` | Did a hook take the message being dispatched? | The looper's current message compared after the hook | 4 |
| `Window::dispose_later()` | (The library's own views that end inside their own hook) | Destroyed at the end of the window's dispatch | 3 |

Four of them answer the same question, "is this view still in this collection", in four ways. Three of those
four compare addresses: a view that a hook destroyed and a view that a later hook created may share an address,
and the walk then visits the new view, which the promise says it does not. `for_each_popup()` compares handler
tokens, which the process never gives out twice; every `View` is a `Handler` and has one.

The options were:

1. **Keep the promise as it is and leave the helpers.** Each new walk picks one; a walk without one is a defect
   that only a fuzz target or an analysis finds.
2. **Narrow the promise:** a hook may remove views, but destroying a view during a dispatch is deferred to its
   end, as `dispose_later()` does for the library's own views. A removed view is the application's
   (`remove_child()` returns it as `std::unique_ptr`), so the library cannot defer its destruction without
   changing that API; Haiku's applications delete removed views at once.
3. **Keep the promise, record it per class of hook, and give every walk one of two primitives** that tell views
   apart by their tokens.

## Decision

We adopt option 3.

### The promise

- **Tree hooks** (the list in the class comment of `View`: `attached_to_window()` to `layout_changed()`, and in a
  window `pulse()`, `window_activated()` and `message_received()` for the messages every view hears) may add,
  remove and destroy views, their own included, and open and close popups. The walk goes on with the views that
  are still there: a destroyed view is not touched again, a removed one gets no further hook of that walk (but
  `all_detached()` if it was leaving its window), and a view added during the walk is not visited by it. The one
  exception stays: `attach()` and `detach()` visit children added meanwhile that are still to be attached or
  detached.
- **Event hooks** (mouse, keyboard, `message_received()` for one target, drag and drop) may do the same. What the
  dispatch needs of the message is read before the first hook (`DispatchedMessage`); after the hook the dispatch
  asks a `ViewWatch` before it touches the target again.
- **A view removed and added again** within a walk, before its turn, keeps its token and is visited: it is in the
  tree, and it had no hook of that walk yet. (Amended 2026-12-22.)
- **Hooks of the widgets** follow the event hooks: `ScrollBar::value_changed()`, `AbstractSpinner::value_changed()`,
  the tracking hook of a menu, `menus_ended()` and `make_focus(false)` of the view that loses the focus may remove
  and destroy views, the widget that calls them included. The widget touches nothing of itself after the hook
  without a `ViewWatch` (the menu tracker: its own sign of life). Two limits: `ScrollBar::value_changed()` does not
  destroy the bar's target, whose own scrolling may have called it; and menus that `menus_ended()` opens again while
  items leave the bar are closed once more. (Amended 2026-12-22.)
- **`invoke()` of a widget**, where a program overrides it, may remove and destroy views, the widget that invokes
  included, as a field that closes its editor on Enter; so may the `invoke_channel()` of a `ChannelSlider` and the
  `invoke()` of a menu item. The widget calls it last or asks a `ViewWatch` after it. Two limits: the modification
  message of a `TextField`, sent as its text is inserted or deleted, and the selection message of a list are sent
  in the middle of a change that goes on afterwards, and may not destroy the widget. (Amended 2026-12-23.)
- **Drawing hooks of the lists** (`draw_item()`, `draw_field()`, `draw_row_background()`, `draw_latch()` and
  `ListItem::update()`) run while the list walks its rows and may not change them: not add, remove or move, and not
  expand or collapse. They post a message instead. (Amended 2026-12-22.)
- **Destruction is immediate.** A view the application removes is the application's; the library does not
  defer it. `dispose_later()` stays an internal means for the library's own views that end inside their own hook
  (`PopUpMenu`, `ToolTip`).
- **Identity is the token.** "Still there" is decided by the view's handler token, never by its address.

### The primitives

- **Children of a view:** `visit_children()`, with `for_each_child_still_there()` on top of it. It
  takes the tokens of the children before the first hook and visits each child whose token is still among the
  live children; with a `pending` predicate (attach, detach) it also visits children added meanwhile.
- **Views of a window:** `Window::visit_views_still_there()`, which `visit_views_that_stay()` and `to_listeners()`
  call. It takes the tokens of the views (or of the listeners) before the first hook; once a view has left the
  window it looks the remaining tokens up among the views of the window, for the listeners before each visit in the
  live listener list.
- **Popups:** `for_each_popup()` as it is.

`ViewWatch` and `DispatchedMessage` stay: they answer a different question (one view, one message) at the sites
that go on after a single hook.

## Consequences

- A new walk is safe by construction: it uses the primitive of its collection.
- The three walks that compare addresses no longer visit a view created at the address of a destroyed one. That
  is a behavior change, the one this decision makes; no test shows it yet, the migration adds one per primitive.
- The migration is internal and comes in two pull requests (children, then views of a window); no public API
  changes. Looking a token up costs a search per visited view; `visit_views_that_stay()` already searches the
  window's views after each detach. The cost of the new form is measured before the second pull request with a
  benchmark of a message that every view of a large window hears, added to `ngui_bench` (ADR-093), which has none
  for the dispatch yet.
- The class comment of `View` points to this ADR for the promise.
- Not decided here: the layout pass loop (finding 16), the `alive_` checks of the menu tracker and the undo and
  composition checks of `TextView` (finding 6) keep their own form; they guard state of their own, not the tree.
