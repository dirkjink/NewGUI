/*
 * Copyright 2006-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <functional>
#include <memory>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <libngui/export.hpp>
#include <libngui/widgets/list_view.hpp>

namespace ngui::widgets {

/*! A list view whose items form a tree (Haiku's BOutlineListView): each
    item has an outline level, the items below it with a deeper level are
    its subitems. An item with subitems shows a latch left of it; clicking
    it, or Right and Left on the selected item, expands and collapses it.
    Collapsing hides the subitems; a hidden selected item passes its
    selection to the collapsed one.

    The inherited methods work on the visible items (item_at(),
    current_selection(), select() ...); the FullList methods on all items.
    add_item(), remove_item() and add_list() take indices into the full list.

    Differences to Haiku:
    - The outline view owns its items: the visible ones in the list, the
      hidden ones itself.
    - remove_item() removes an item with its subitems also when it is
      hidden (Haiku: only a visible one) and destroys the subitems.
    - An item inserted before deeper items adopts them: their visibility
      and the latches are brought up to date (Haiku left them).
    - replace_item() puts the new item in the full list too, with the old
      one's level and expansion; move_item() is refused (Haiku moved the
      item only among the visible ones); sort_items() sorts the tree like
      full_list_sort_items() (Haiku: only the visible items, tearing the
      tree apart).
    - each_item_under() and full_list_do_for_each() take a std::function.
*/
class NGUI_EXPORT OutlineListView : public ListView {
 public:
  OutlineListView(gfx::Rect frame, std::string_view name,
                  ListViewType type = ListViewType::single_selection,
                  BResizingMode resizing_mode = kFollowLeftTop,
                  BViewFlags flags = BViewFlag::WillDraw |
                                     BViewFlag::FrameEvents |
                                     BViewFlag::Navigable);
  /*!< An outline list view at \a frame. */
  explicit OutlineListView(std::string_view name,
                           ListViewType type = ListViewType::single_selection,
                           BViewFlags flags = BViewFlag::WillDraw |
                                              BViewFlag::FrameEvents |
                                              BViewFlag::Navigable);
  /*!< An outline list view for a layout. */
  ~OutlineListView() override;
  /*!< Destroys the view and all its items. */

  void MouseDown(gfx::Point where) override;
  /*!< A click on a latch expands or collapses. */
  void KeyDown(std::string_view bytes) override;
  /*!< Right expands the selected item or selects its
       first subitem; Left collapses it or selects its
       superitem. */

  virtual bool add_under(std::unique_ptr<ListItem> item, ListItem* super_item);
  /*!< Adds \a item as the first subitem of \a super_item
       (at the top level without one). */
  bool add_item(std::unique_ptr<ListItem> item) override;
  /*!< Appends \a item to the full list. */
  bool add_item(std::unique_ptr<ListItem> item, int32 full_list_index) override;
  /*!< Inserts \a item at \a full_list_index; its level
       makes it a subitem of the item before. */
  bool add_list(std::vector<std::unique_ptr<ListItem>> items) override;
  /*!< Appends \a items. */
  bool add_list(std::vector<std::unique_ptr<ListItem>> items,
                int32 full_list_index) override;
  /*!< Inserts \a items at \a full_list_index. */
  std::unique_ptr<ListItem> remove_item(ListItem* item) override;
  /*!< Takes \a item out and gives it back; its subitems
       are destroyed. */
  std::unique_ptr<ListItem> remove_item(int32 full_list_index) override;
  /*!< Takes item \a full_list_index out with its
       subitems. */
  bool remove_items(int32 full_list_index, int32 count) override;
  /*!< Removes \a count items (with their subitems) at
       \a full_list_index; false if \a full_list_index is
       out of range or \a count negative. */

  ListItem* full_list_item_at(int32 full_list_index) const;
  /*!< Item \a full_list_index, or nullptr. */
  int32 full_list_index_of(gfx::Point where) const;
  /*!< The full list index of the item at \a where. */
  int32 full_list_index_of(const ListItem* item) const;
  /*!< The full list index of \a item, or -1. */
  ListItem* full_list_first_item() const;
  /*!< The first item, or nullptr. */
  ListItem* full_list_last_item() const;
  /*!< The last item, or nullptr. */
  bool full_list_has_item(const ListItem* item) const;
  /*!< Whether \a item is in the outline. */
  int32 full_list_count_items() const;
  /*!< The number of all items. */
  int32 full_list_current_selection(int32 index = 0) const;
  /*!< The full list index of the \a index-th selected
       item, or -1. */
  void make_empty() override;
  /*!< Destroys all items. */
  bool full_list_is_empty() const;
  /*!< Whether it has no items. */
  void full_list_do_for_each(
      const std::function<bool(ListItem* item)>& function);
  /*!< Calls \a function with each item until it returns
       true; \a function may add and remove items, the
       walk goes on at the next index. */

  ListItem* superitem(const ListItem* item);
  /*!< The item \a item is a subitem of, or nullptr. */
  void expand(ListItem* item);
  /*!< Shows the subitems of \a item. */
  void collapse(ListItem* item);
  /*!< Hides the subitems of \a item. */
  bool is_expanded(int32 full_list_index);
  /*!< Whether item \a full_list_index is expanded. */

  void GetPreferredSize(float* width, float* height) override;
  /*!< The widest item with its indentation and latch,
       as high as the visible items. */

  void sort_items(int (*compare)(const ListItem*, const ListItem*)) override;
  /*!< Sorts the tree, as full_list_sort_items(). */
  void full_list_sort_items(int (*compare)(const ListItem* first,
                                           const ListItem* second));
  /*!< Sorts the items of each level among themselves,
       each with its subitems. */
  void sort_items_under(ListItem* super_item, bool one_level_only,
                        int (*compare)(const ListItem* first,
                                       const ListItem* second));
  /*!< Sorts the subitems of \a super_item (all items
       without one), only its direct subitems if
       \a one_level_only. */
  int32 count_items_under(ListItem* super_item, bool one_level_only) const;
  /*!< The number of subitems of \a super_item. */
  ListItem* each_item_under(
      ListItem* super_item, bool one_level_only,
      const std::function<ListItem*(ListItem* item)>& function);
  /*!< Calls \a function with each subitem until it
       returns an item, and returns that. */
  ListItem* item_under_at(ListItem* super_item, bool one_level_only,
                          int32 index) const;
  /*!< The \a index-th subitem of \a super_item. */

  // Accessibility

  void GetAccessibleInfo(accessibility::AccessibleInfo* info) const override;
  /*!< Role tree. */
  void GetAccessibleItems(
      std::vector<accessibility::AccessibleItem>* items) const override;
  /*!< Its shown items: tree_item with their level (from 1);
       Expanded or Collapsed, Expand or Collapse, if they have
       subitems. */
  std::expected<void, Error> PerformAccessibleItemAction(
      int32 index, accessibility::AccessibleAction action,
      const BMessage& data) override;
  /*!< Expand and Collapse as expand() and collapse(); the
       rest as ListView's. */

 protected:
  bool do_miscellaneous(MiscCode code, MiscData* data) override;
  /*!< Swaps items with their subitems, replaces in the
       full list too; refuses to move. */

  virtual void expand_or_collapse(ListItem* super_item, bool expand);
  /*!< Shows or hides the subitems of \a super_item. */
  virtual gfx::Rect latch_rect(gfx::Rect item_rect, int32 level) const;
  /*!< Where the latch of an item at \a level in
       \a item_rect is. */
  virtual void draw_latch(look::DrawContext& context, gfx::Rect item_rect,
                          int32 level, bool collapsed, bool highlighted,
                          bool mis_tracked);
  /*!< The look's latch (ControlLook::draw_disclosure(),
       18.17), by default an arrow pointing right
       (collapsed) or down. */
  void draw_item(ListItem* item, look::DrawContext& context,
                 gfx::Rect item_rect, bool complete = false) override;
  /*!< The latch, then the item right of it. */

 private:
  int32 to_full_list_index(int32 index) const;
  bool do_swap_items(int32 first, int32 second);
  int32 subtree_end(int32 full_list_index) const;
  void sort_range(int32 begin, int32 end, bool one_level_only,
                  int (*compare)(const ListItem*, const ListItem*));
  void restructure();
  void order_visible_items();
  std::unique_ptr<ListItem> take_item(ListItem* item, int32 full_list_index);
  ListItem* superitem_for_index(int32 full_list_index, uint32 level,
                                int32* super_index = nullptr) const;
  int32 find_previous_visible_index(int32 full_list_index) const;
  bool items_under_setup(ListItem* super_item, int32& start_index,
                         uint32& base_level) const;
  std::unique_ptr<ListItem> take_hidden(ListItem* item);

  std::vector<ListItem*> full_list_;
  std::unordered_map<ListItem*, std::unique_ptr<ListItem>> hidden_;
};

}  // namespace ngui::widgets
