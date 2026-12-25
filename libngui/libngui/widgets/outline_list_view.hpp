// SPDX-FileCopyrightText: 2006-2015 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief OutlineListView: a list view whose items form a tree.

#include <libngui/export.hpp>
#include <libngui/widgets/list_view.hpp>

#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string_view>
#include <vector>

namespace ngui::widgets {

/// A list view whose items form a tree (Haiku's BOutlineListView): each item
/// has an outline level, the items below it with a deeper level are its
/// subitems. An item with subitems shows a latch left of it; clicking it, or
/// Right and Left on the selected item, expands and collapses it. Collapsing
/// hides the subitems; a hidden selected item passes its selection to the
/// collapsed one.
///
/// The inherited methods work on the visible items (item_at(),
/// current_selection(), select() ...); the full_list_*() methods on all items.
/// add_item(), remove_item() and add_list() take indices into the full list.
///
/// Differences to Haiku:
/// - The outline view owns its items: the visible ones in the list, the
///   hidden ones itself.
/// - remove_item() removes an item with its subitems also when it is
///   hidden (Haiku: only a visible one) and destroys the subitems;
///   remove_subtree() gives them back instead.
/// - An item inserted before deeper items adopts them: their visibility
///   and the latches are brought up to date (Haiku left them).
/// - replace_item() puts the new item in the full list too, with the old
///   one's level and expansion; move_item() is refused (Haiku moved the
///   item only among the visible ones); swap_items() swaps only siblings of
///   the same level, each with its subitems; sort_items() sorts the tree like
///   full_list_sort_items() (Haiku: only the visible items, tearing the
///   tree apart).
/// - each_item_under() and full_list_do_for_each() take a std::function.
/// - add_item() and add_list() refuse an index out of range, as ListView's
///   do (Haiku clamped it); add_list() adds all items or none, and an
///   empty list succeeds.
class LIBNGUI_EXPORT OutlineListView : public ListView {
 public:
  /// An outline list view at \a frame.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param type Whether it selects one item or several.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  OutlineListView(gfx::Rect frame, std::string_view name,
                  ListViewType type = ListViewType::single_selection,
                  ResizingMode resizing_mode = follow_left_top,
                  ViewFlags flags = ViewFlag::will_draw |
                                    ViewFlag::frame_events |
                                    ViewFlag::navigable);
  /// An outline list view for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param type Whether it selects one item or several.
  /// \param flags What it asks of its window (flags()).
  explicit OutlineListView(std::string_view name,
                           ListViewType type = ListViewType::single_selection,
                           ViewFlags flags = ViewFlag::will_draw |
                                             ViewFlag::frame_events |
                                             ViewFlag::navigable);

  /// A click on a latch expands or collapses.
  /// \param where The mouse position, in the list view's coordinates; on an
  /// item, off its latch, the press goes to ListView::mouse_down(); off the
  /// items it only makes the list the focus.
  void mouse_down(gfx::Point where) override;
  /// Right expands the selected item or selects its first subitem; Left
  /// collapses it or selects its superitem.
  /// \param bytes The typed text, UTF-8; possibly empty. Other keys go to
  /// ListView::key_down().
  void key_down(std::string_view bytes) override;

  /// Adds \a item as the first subitem of \a super_item (appends it as
  /// add_item() does without one).
  /// \param item The item to add; the call gives it the level one deeper than
  /// \a super_item. Taken over by the outline view.
  /// \param super_item The item to add it under, in the outline; nullptr
  /// appends \a item to the full list at its own level.
  /// \return true if it was added; false if \a item is nullptr or \a super_item
  /// is not in the outline (then \a item is destroyed).
  virtual bool add_under(std::unique_ptr<ListItem> item, ListItem* super_item);
  /// Appends \a item to the full list.
  /// \param item The item to append, at its own outline level, taken over by
  /// the outline view.
  /// \return true if it was added, false if \a item is nullptr.
  bool add_item(std::unique_ptr<ListItem> item) override;
  /// Inserts \a item at \a full_list_index; its level makes it a subitem of the
  /// item before.
  /// \param item The item to insert, at its own outline level, taken over by
  /// the outline view.
  /// \param full_list_index Where to insert it in the full list, 0 to
  /// full_list_count_items().
  /// \return true if it was added, false if \a item is nullptr or the index is
  /// out of range (then \a item is destroyed).
  bool add_item(std::unique_ptr<ListItem> item,
                std::int32_t full_list_index) override;
  /// Appends \a items.
  /// \param items The items to append, in order; the outline view takes
  /// ownership.
  /// \return true if they were added, also none of an empty \a items; false,
  /// adding none, if \a items holds a nullptr.
  bool add_list(std::vector<std::unique_ptr<ListItem>> items) override;
  /// Inserts \a items at \a full_list_index.
  /// \param items The items to insert, in order; the outline view takes
  /// ownership.
  /// \param full_list_index Where to insert the first in the full list, 0 to
  /// full_list_count_items().
  /// \return true if they were added, also none of an empty \a items; false,
  /// adding none, if \a items holds a nullptr or the index is out of range.
  bool add_list(std::vector<std::unique_ptr<ListItem>> items,
                std::int32_t full_list_index) override;
  /// Takes \a item out and gives it back; its subitems are destroyed.
  /// \param item The item to take out, visible or hidden; nullptr or an item
  /// not in the outline does nothing.
  /// \return \a item, now owned by the caller, deselected and without subitems;
  /// nullptr if it is not in the outline.
  [[nodiscard]] std::unique_ptr<ListItem> remove_item(ListItem* item) override;
  /// Takes item \a full_list_index out with its subitems.
  /// \param full_list_index The item's index in the full list, from 0.
  /// \return The item, now owned by the caller, deselected and without subitems
  /// (which are destroyed); nullptr if \a full_list_index is out of range.
  [[nodiscard]] std::unique_ptr<ListItem> remove_item(
      std::int32_t full_list_index) override;
  /// Takes \a item out with its subitems and gives them all back, as
  /// ColumnListView::remove_row() gives a row back with its subrows (NewGUI).
  /// \param item The item to take out, visible or hidden.
  /// \return The item and its subitems in the order of the full list, \a item
  /// first, at their outline levels and deselected, now owned by the caller;
  /// add_list() adds them again as they were. Empty if \a item is nullptr or
  /// not in the outline.
  [[nodiscard]] std::vector<std::unique_ptr<ListItem>> remove_subtree(
      ListItem* item);
  /// Removes \a count items (with their subitems) at \a full_list_index; false
  /// if \a full_list_index is out of range or \a count negative. Each item
  /// leaves as with remove_item(): only the removed items are deselected, each
  /// with its own notification (ListView::remove_items() deselects all
  /// items).
  /// \param full_list_index The first item's index in the full list, from 0.
  /// \param count How many items to remove, each with its subitems; fewer if
  /// the list ends before.
  /// \return true if the items were removed, false if \a full_list_index is out
  /// of range or \a count is negative.
  bool remove_items(std::int32_t full_list_index, std::int32_t count) override;

  /// Item \a full_list_index, or nullptr.
  /// \param full_list_index The item's index in the full list, from 0.
  /// \return The item, owned by the outline view; nullptr if \a full_list_index
  /// is out of range.
  [[nodiscard]] ListItem* full_list_item_at(std::int32_t full_list_index);
  /// As above, for a list that is only read (ADR-162).
  /// \param full_list_index The item's index in the full list, from 0.
  /// \return The item, owned by the outline view; nullptr if \a full_list_index
  /// is out of range.
  [[nodiscard]] const ListItem* full_list_item_at(
      std::int32_t full_list_index) const;
  /// The full list index of the item at \a where.
  /// \param where A point in the list view's coordinates; only its y counts.
  /// \return The full list index of the visible item at \a where; -1 if there
  /// is none.
  [[nodiscard]] std::int32_t full_list_index_of(gfx::Point where) const;
  /// The full list index of \a item, or -1.
  /// \param item The item to look for; may be nullptr.
  /// \return Its index in the full list, from 0; -1 if it is nullptr or not in
  /// the outline.
  [[nodiscard]] std::int32_t full_list_index_of(const ListItem* item) const;
  /// The first item, or nullptr.
  /// \return The first item of the full list, owned by the outline view;
  /// nullptr if it has no items.
  [[nodiscard]] ListItem* full_list_first_item();
  /// As above, for a list that is only read (ADR-162).
  /// \return The first item of the full list, owned by the outline view;
  /// nullptr if it has no items.
  [[nodiscard]] const ListItem* full_list_first_item() const;
  /// The last item, or nullptr.
  /// \return The last item of the full list, owned by the outline view; nullptr
  /// if it has no items.
  [[nodiscard]] ListItem* full_list_last_item();
  /// As above, for a list that is only read (ADR-162).
  /// \return The last item of the full list, owned by the outline view; nullptr
  /// if it has no items.
  [[nodiscard]] const ListItem* full_list_last_item() const;
  /// Whether \a item is in the outline.
  /// \param item The item to look for; may be nullptr.
  /// \return true if \a item is in the outline, visible or hidden; false
  /// otherwise.
  [[nodiscard]] bool full_list_has_item(const ListItem* item) const;
  /// The number of all items.
  /// \return The number of items, visible and hidden; 0 for none.
  [[nodiscard]] std::int32_t full_list_count_items() const;
  /// The full list index of the \a index-th selected item, or -1.
  /// \param index Which of the selected items, from 0 for the first.
  /// \return The item's index in the full list, from 0; -1 if fewer items are
  /// selected.
  [[nodiscard]] std::int32_t full_list_current_selection(
      std::int32_t index = 0) const;
  /// Destroys all items. The selection is notified when the outline is
  /// empty.
  void make_empty() override;
  /// Whether it has no items.
  /// \return true if the outline has no items, visible or hidden; false
  /// otherwise.
  [[nodiscard]] bool full_list_is_empty() const;
  /// Calls \a function with each item until it returns true; \a function may
  /// add and remove items, the walk goes on at the next index.
  /// \param function Called with each item of the full list in order, owned by
  /// the outline view; returns true to stop. An empty one is a programming
  /// error: it asserts and nothing happens (ADR-138).
  void full_list_do_for_each(
      const std::function<bool(ListItem* item)>& function);
  /// As above, for a list that is only read (ADR-162).
  /// \param function Called with each item of the full list in order, owned by
  /// the outline view; returns true to stop. An empty one is a programming
  /// error: it asserts and nothing happens (ADR-138).
  void full_list_do_for_each(
      const std::function<bool(const ListItem* item)>& function) const;

  /// The item \a item is a subitem of, or nullptr.
  /// \param item The item whose superitem is wanted.
  /// \return The nearest item before it with a smaller outline level, owned by
  /// the outline view; nullptr for an item at the top level or not in the
  /// outline.
  [[nodiscard]] ListItem* superitem(const ListItem* item);
  /// As above, for a list that is only read (ADR-162).
  /// \param item The item whose superitem is wanted.
  /// \return The nearest item before it with a smaller outline level, owned by
  /// the outline view; nullptr for an item at the top level or not in the
  /// outline.
  [[nodiscard]] const ListItem* superitem(const ListItem* item) const;
  /// Shows the subitems of \a item.
  /// \param item The item to expand; nullptr, an expanded item or one not in
  /// the outline does nothing. A hidden item is marked expanded, its subitems
  /// stay hidden.
  void expand(ListItem* item);
  /// Hides the subitems of \a item.
  /// \param item The item to collapse; nullptr, a collapsed item or one not in
  /// the outline does nothing. A selected subitem that is hidden passes its
  /// selection to \a item.
  void collapse(ListItem* item);
  /// Whether item \a full_list_index is expanded.
  /// \param full_list_index The item's index in the full list, from 0.
  /// \return true if the item is expanded; false if it is collapsed or
  /// \a full_list_index is out of range.
  [[nodiscard]] bool is_expanded(std::int32_t full_list_index) const;

  /// The widest item with its indentation and latch, as high as the visible
  /// items.
  /// \param width Receives the preferred width, in logical pixels; may be
  /// nullptr.
  /// \param height Receives the height of the visible items together, in
  /// logical pixels; may be nullptr. Without visible items, both are the
  /// current size.
  void get_preferred_size(float* width, float* height) override;

  /// Sorts the tree, as full_list_sort_items(). Unlike ListView::sort_items()
  /// it keeps the selection: the selected items stay selected, at their new
  /// indices (sort_items_under() says when one is not and when the change is
  /// notified).
  /// \param compare Compares two items: less than 0 if the first comes first.
  /// An empty one is a programming error, here and in the two functions that
  /// follow: it asserts and nothing happens (ADR-138).
  void sort_items(const ListItemCompare& compare) override;
  /// Sorts the items of each level among themselves, each with its subitems.
  /// \param compare Compares two items of the same level: less than 0 if
  /// the first comes first.
  void full_list_sort_items(const ListItemCompare& compare);
  /// Sorts the subitems of \a super_item (all items without one), only its
  /// direct subitems if \a one_level_only. The selected items stay selected;
  /// one that the sort moves below a collapsed item is hidden and deselected.
  /// If that happens or a selected item gets another index, the selection is
  /// notified once, as the last step (hook, then message; Haiku did not).
  /// \param super_item The item whose subitems are sorted; nullptr for all
  /// items. An item not in the outline does nothing.
  /// \param one_level_only true to sort only the direct subitems, false to sort
  /// every level below \a super_item.
  /// \param compare Compares two items of the same level: less than 0 if
  /// the first comes first.
  void sort_items_under(ListItem* super_item, bool one_level_only,
                        const ListItemCompare& compare);
  /// The number of subitems of \a super_item.
  /// \param super_item The item whose subitems are counted; nullptr for the
  /// whole outline.
  /// \param one_level_only true to count only the direct subitems (the top
  /// level for nullptr), false to count all.
  /// \return The number of subitems; 0 if \a super_item is not in the outline.
  [[nodiscard]] std::int32_t count_items_under(const ListItem* super_item,
                                               bool one_level_only) const;
  /// Calls \a function with each subitem until it returns an item, and returns
  /// that.
  /// \param super_item The item whose subitems are visited, in full list order;
  /// nullptr for the whole outline.
  /// \param one_level_only true to visit only the direct subitems (the top
  /// level for nullptr), false to visit all.
  /// \param function Called with each subitem; returns nullptr to go on or an
  /// item to stop. An empty one is a programming error: it asserts and
  /// nullptr is returned (ADR-138).
  /// \return The item \a function returned; nullptr if it never returned one or
  /// \a super_item is not in the outline.
  ListItem* each_item_under(
      ListItem* super_item, bool one_level_only,
      const std::function<ListItem*(ListItem* item)>& function);
  /// The \a index-th subitem of \a super_item.
  /// \param super_item The item whose subitems are counted; nullptr for the
  /// whole outline.
  /// \param one_level_only true to count only the direct subitems (the top
  /// level for nullptr), false to count all.
  /// \param index Which subitem, from 0, in full list order.
  /// \return The subitem, owned by the outline view; nullptr if there are fewer
  /// or \a super_item is not in the outline.
  [[nodiscard]] ListItem* item_under_at(const ListItem* super_item,
                                        bool one_level_only,
                                        std::int32_t index);
  /// As above, for a list that is only read (ADR-162).
  /// \param super_item The item whose subitems are counted; nullptr for the
  /// whole outline.
  /// \param one_level_only true to count only the direct subitems (the top
  /// level for nullptr), false to count all.
  /// \param index Which subitem, from 0, in full list order.
  /// \return The subitem, owned by the outline view; nullptr if there are fewer
  /// or \a super_item is not in the outline.
  [[nodiscard]] const ListItem* item_under_at(const ListItem* super_item,
                                              bool one_level_only,
                                              std::int32_t index) const;

  // Accessibility

  /// Role tree.
  /// \param info Receives the description; nothing happens for nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// Its shown items: AccessibleRole::tree_item with their level (from 1);
  /// AccessibleState::expanded with AccessibleAction::collapse, or
  /// AccessibleState::collapsed with AccessibleAction::expand, if they have
  /// subitems.
  /// \param items Receives the visible items, in their order, appended; nothing
  /// happens for nullptr.
  void get_accessible_items(
      std::vector<accessibility::AccessibleItem>* items) const override;
  /// AccessibleAction::expand and AccessibleAction::collapse as expand() and
  /// collapse(); the rest as ListView's.
  /// \param index The index of the visible item, from 0.
  /// \param action The action asked for; others than expand and collapse go to
  /// ListView::perform_accessible_item_action().
  /// \param data What the action needs; unused by expand and collapse.
  /// \return Nothing on success; for expand and collapse ErrorCode::not_found
  /// for an index out of range and ErrorCode::not_supported for an item without
  /// subitems; otherwise ListView's answer.
  [[nodiscard]] std::expected<void, Error> perform_accessible_item_action(
      std::int32_t index, accessibility::AccessibleAction action,
      const Message& data) override;

 protected:
  /// Swaps items with their subitems.
  /// \param first The index of the one item, among the visible ones.
  /// \param second The index of the other.
  /// \return true if they were swapped; false for an index out of range or
  /// two items that are not siblings of the same level.
  bool do_swap_items(std::int32_t first, std::int32_t second) override;
  /// Refused: moving among the visible items would tear the tree.
  /// \param from Not used.
  /// \param to Not used.
  /// \return false.
  bool do_move_item(std::int32_t from, std::int32_t to) override;
  /// Replaces in the full list too; the new item takes the old one's place in
  /// the outline.
  /// \param index The index of the item to replace, among the visible ones.
  /// \param item The new item; destroyed if the replacement fails (ADR-138).
  /// \return The old item; nullptr for an index out of range or no item.
  [[nodiscard]] std::unique_ptr<ListItem> do_replace_item(
      std::int32_t index, std::unique_ptr<ListItem> item) override;

  /// Shows or hides the subitems of \a super_item.
  /// \param super_item The item to expand or collapse; nullptr, an item already
  /// so or one not in the outline does nothing.
  /// \param expand true to show the subitems, false to hide them.
  virtual void expand_or_collapse(ListItem* super_item, bool expand);
  /// Where the latch of an item at \a level in \a item_rect is.
  /// \param item_rect The item's frame, in the list view's coordinates.
  /// \param level The item's outline level, 0 for the top level.
  /// \return The latch's rectangle as the look places it, in the list view's
  /// coordinates.
  [[nodiscard]] virtual gfx::Rect latch_rect(gfx::Rect item_rect,
                                             std::int32_t level) const;
  /// The look's latch (ControlLook::draw_list_latch(), 18.17), by default an
  /// arrow pointing right (collapsed) or down. Called while the list walks
  /// its items, as draw_item(): it must not add, remove or move items.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  /// \param item_rect The item's frame, in the list view's coordinates.
  /// \param level The item's outline level, 0 for the top level.
  /// \param collapsed true for a collapsed item, false for an expanded one.
  /// \param highlighted Whether the item is selected or drawn completely; not
  /// used by default.
  /// \param mis_tracked Haiku's latch tracking state; not used by default.
  virtual void draw_latch(look::DrawContext& context, gfx::Rect item_rect,
                          std::int32_t level, bool collapsed, bool highlighted,
                          bool mis_tracked);
  /// The latch, then the item right of it.
  /// \param item The item to draw, owned by the list.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  /// \param item_rect The item's frame, in the list view's coordinates; the
  /// item itself is drawn from where the look begins its content.
  /// \param complete true to draw the background as well, also where the item
  /// is not selected.
  void draw_item(ListItem* item, look::DrawContext& context,
                 gfx::Rect item_rect, bool complete = false) override;

 private:
  [[nodiscard]] bool is_outline() const override;
  [[nodiscard]] std::int32_t to_full_list_index(std::int32_t index) const;
  [[nodiscard]] std::int32_t subtree_end(std::int32_t full_list_index) const;
  void sort_range(std::int32_t begin, std::int32_t end, bool one_level_only,
                  const ListItemCompare& compare);
  [[nodiscard]] std::vector<std::int32_t> selected_visible_indices() const;
  // \a selected_before: the selected visible indices before a change; the
  // selection is notified if they differ afterwards
  void restructure(const std::vector<std::int32_t>* selected_before = nullptr);
  [[nodiscard]] std::unique_ptr<ListItem> take_item(
      ListItem* item, std::int32_t full_list_index);
  [[nodiscard]] std::vector<std::unique_ptr<ListItem>> take_subtree(
      ListItem* item, std::int32_t full_list_index);
  [[nodiscard]] ListItem* superitem_for_index(
      std::int32_t full_list_index, std::uint32_t level,
      std::int32_t* super_index = nullptr) const;
  [[nodiscard]] std::int32_t find_previous_visible_index(
      std::int32_t full_list_index) const;
  [[nodiscard]] std::int32_t index_under(const ListItem* super_item,
                                         bool one_level_only,
                                         std::int32_t index) const;
  bool items_under_setup(const ListItem* super_item, std::int32_t& start_index,
                         std::uint32_t& base_level) const;
  void on_right_arrow(std::int32_t current_sel);
  void on_left_arrow(std::int32_t current_sel);
  void show_subitems(ListItem* item, std::int32_t full_list_index,
                     std::int32_t end);
  [[nodiscard]] bool hide_subitems(ListItem* item, std::uint32_t level);

  // All items in the order of the outline, the hidden ones, too; the ListView
  // owns them and has those that are visible in the same order.
  std::vector<ListItem*> full_list_;
};

}  // namespace ngui::widgets
