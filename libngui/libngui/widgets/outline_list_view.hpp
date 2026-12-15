/*
 * Copyright 2006-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief OutlineListView: a list view whose items form a tree.

#include <functional>
#include <memory>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <libngui/export.hpp>
#include <libngui/widgets/list_view.hpp>

namespace ngui::widgets {

/// A list view whose items form a tree (Haiku's BOutlineListView): each item
/// has an outline level, the items below it with a deeper level are its
/// subitems. An item with subitems shows a latch left of it; clicking it, or
/// Right and Left on the selected item, expands and collapses it. Collapsing
/// hides the subitems; a hidden selected item passes its selection to the
/// collapsed one.
///
/// The inherited methods work on the visible items (item_at(),
/// current_selection(), select() ...); the FullList methods on all items.
/// add_item(), remove_item() and add_list() take indices into the full list.
///
/// Differences to Haiku:
/// - The outline view owns its items: the visible ones in the list, the
///   hidden ones itself.
/// - remove_item() removes an item with its subitems also when it is
///   hidden (Haiku: only a visible one) and destroys the subitems.
/// - An item inserted before deeper items adopts them: their visibility
///   and the latches are brought up to date (Haiku left them).
/// - replace_item() puts the new item in the full list too, with the old
///   one's level and expansion; move_item() is refused (Haiku moved the
///   item only among the visible ones); sort_items() sorts the tree like
///   full_list_sort_items() (Haiku: only the visible items, tearing the
///   tree apart).
/// - each_item_under() and full_list_do_for_each() take a std::function.
class LIBNGUI_EXPORT OutlineListView : public ListView {
 public:
  /// An outline list view at \a frame.
  OutlineListView(gfx::Rect frame, std::string_view name,
                  ListViewType type = ListViewType::single_selection,
                  ResizingMode resizing_mode = follow_left_top,
                  ViewFlags flags = ViewFlag::will_draw |
                                    ViewFlag::frame_events |
                                    ViewFlag::navigable);
  /// An outline list view for a layout.
  explicit OutlineListView(std::string_view name,
                           ListViewType type = ListViewType::single_selection,
                           ViewFlags flags = ViewFlag::will_draw |
                                             ViewFlag::frame_events |
                                             ViewFlag::navigable);

  /// A click on a latch expands or collapses.
  void mouse_down(gfx::Point where) override;
  /// Right expands the selected item or selects its first subitem; Left
  /// collapses it or selects its superitem.
  void key_down(std::string_view bytes) override;

  /// Adds \a item as the first subitem of \a super_item (at the top level
  /// without one).
  virtual bool add_under(std::unique_ptr<ListItem> item, ListItem* super_item);
  /// Appends \a item to the full list.
  bool add_item(std::unique_ptr<ListItem> item) override;
  /// Inserts \a item at \a full_list_index; its level makes it a subitem of the
  /// item before.
  bool add_item(std::unique_ptr<ListItem> item,
                std::int32_t full_list_index) override;
  /// Appends \a items.
  bool add_list(std::vector<std::unique_ptr<ListItem>> items) override;
  /// Inserts \a items at \a full_list_index.
  bool add_list(std::vector<std::unique_ptr<ListItem>> items,
                std::int32_t full_list_index) override;
  /// Takes \a item out and gives it back; its subitems are destroyed.
  std::unique_ptr<ListItem> remove_item(ListItem* item) override;
  /// Takes item \a full_list_index out with its subitems.
  std::unique_ptr<ListItem> remove_item(std::int32_t full_list_index) override;
  /// Removes \a count items (with their subitems) at \a full_list_index; false
  /// if \a full_list_index is out of range or \a count negative.
  bool remove_items(std::int32_t full_list_index, std::int32_t count) override;

  /// Item \a full_list_index, or nullptr.
  ListItem* full_list_item_at(std::int32_t full_list_index) const;
  /// The full list index of the item at \a where.
  std::int32_t full_list_index_of(gfx::Point where) const;
  /// The full list index of \a item, or -1.
  std::int32_t full_list_index_of(const ListItem* item) const;
  /// The first item, or nullptr.
  ListItem* full_list_first_item() const;
  /// The last item, or nullptr.
  ListItem* full_list_last_item() const;
  /// Whether \a item is in the outline.
  bool full_list_has_item(const ListItem* item) const;
  /// The number of all items.
  std::int32_t full_list_count_items() const;
  /// The full list index of the \a index-th selected item, or -1.
  std::int32_t full_list_current_selection(std::int32_t index = 0) const;
  /// Destroys all items.
  void make_empty() override;
  /// Whether it has no items.
  bool full_list_is_empty() const;
  /// Calls \a function with each item until it returns true; \a function may
  /// add and remove items, the walk goes on at the next index.
  void full_list_do_for_each(
      const std::function<bool(ListItem* item)>& function) const;

  /// The item \a item is a subitem of, or nullptr.
  ListItem* superitem(const ListItem* item);
  /// Shows the subitems of \a item.
  void expand(ListItem* item);
  /// Hides the subitems of \a item.
  void collapse(ListItem* item);
  /// Whether item \a full_list_index is expanded.
  bool is_expanded(std::int32_t full_list_index) const;

  /// The widest item with its indentation and latch, as high as the visible
  /// items.
  void get_preferred_size(float* width, float* height) override;

  /// Sorts the tree, as full_list_sort_items().
  void sort_items(int (*compare)(const ListItem*, const ListItem*)) override;
  /// Sorts the items of each level among themselves, each with its subitems.
  void full_list_sort_items(int (*compare)(const ListItem* first,
                                           const ListItem* second));
  /// Sorts the subitems of \a super_item (all items without one), only its
  /// direct subitems if \a one_level_only.
  void sort_items_under(ListItem* super_item, bool one_level_only,
                        int (*compare)(const ListItem* first,
                                       const ListItem* second));
  /// The number of subitems of \a super_item.
  std::int32_t count_items_under(ListItem* super_item,
                                 bool one_level_only) const;
  /// Calls \a function with each subitem until it returns an item, and returns
  /// that.
  ListItem* each_item_under(
      ListItem* super_item, bool one_level_only,
      const std::function<ListItem*(ListItem* item)>& function);
  /// The \a index-th subitem of \a super_item.
  ListItem* item_under_at(ListItem* super_item, bool one_level_only,
                          std::int32_t index) const;

  // Accessibility

  /// Role tree.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// Its shown items: tree_item with their level (from 1); Expanded or
  /// Collapsed, Expand or Collapse, if they have subitems.
  void get_accessible_items(
      std::vector<accessibility::AccessibleItem>* items) const override;
  /// Expand and Collapse as expand() and collapse(); the rest as ListView's.
  std::expected<void, Error> perform_accessible_item_action(
      std::int32_t index, accessibility::AccessibleAction action,
      const Message& data) override;

 protected:
  /// Swaps items with their subitems, replaces in the full list too; refuses to
  /// move.
  bool do_miscellaneous(MiscCode code, MiscData* data) override;

  /// Shows or hides the subitems of \a super_item.
  virtual void expand_or_collapse(ListItem* super_item, bool expand);
  /// Where the latch of an item at \a level in \a item_rect is.
  virtual gfx::Rect latch_rect(gfx::Rect item_rect, std::int32_t level) const;
  /// The look's latch (ControlLook::draw_disclosure(), 18.17), by default an
  /// arrow pointing right (collapsed) or down.
  virtual void draw_latch(look::DrawContext& context, gfx::Rect item_rect,
                          std::int32_t level, bool collapsed, bool highlighted,
                          bool mis_tracked);
  /// The latch, then the item right of it.
  void draw_item(ListItem* item, look::DrawContext& context,
                 gfx::Rect item_rect, bool complete = false) override;

 private:
  std::int32_t to_full_list_index(std::int32_t index) const;
  bool do_swap_items(std::int32_t first, std::int32_t second);
  std::int32_t subtree_end(std::int32_t full_list_index) const;
  void sort_range(std::int32_t begin, std::int32_t end, bool one_level_only,
                  int (*compare)(const ListItem*, const ListItem*));
  void restructure();
  void order_visible_items();
  std::unique_ptr<ListItem> take_item(ListItem* item,
                                      std::int32_t full_list_index);
  ListItem* superitem_for_index(std::int32_t full_list_index,
                                std::uint32_t level,
                                std::int32_t* super_index = nullptr) const;
  std::int32_t find_previous_visible_index(std::int32_t full_list_index) const;
  bool items_under_setup(ListItem* super_item, std::int32_t& start_index,
                         std::uint32_t& base_level) const;
  std::unique_ptr<ListItem> take_hidden(ListItem* item);
  void on_right_arrow(std::int32_t current_sel);
  void on_left_arrow(std::int32_t current_sel);
  void show_subitems(ListItem* item, std::int32_t full_list_index,
                     std::int32_t end);
  void hide_subitems(ListItem* item, std::uint32_t level);

  std::vector<ListItem*> full_list_;
  std::unordered_map<ListItem*, std::unique_ptr<ListItem>> hidden_;
};

}  // namespace ngui::widgets
