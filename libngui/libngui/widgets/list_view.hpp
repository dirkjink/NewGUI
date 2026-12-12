/*
 * Copyright 2002-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include <libngui/clock.hpp>
#include <libngui/export.hpp>
#include <libngui/invoker.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/list_item.hpp>

namespace ngui::widgets {

class ScrollView;

/*! Whether a list view selects one item or several (Haiku's
    list_view_type). */
enum class ListViewType : std::uint8_t {
  single_selection,  /*!< B_SINGLE_SELECTION_LIST */
  multiple_selection /*!< B_MULTIPLE_SELECTION_LIST */
};

/*! A list of items, one below the other (Haiku's BListView): selected
     with the mouse (Shift extends, Command toggles in a multiple selection
     list) and the arrow keys, Home and End; a double click, Enter or Space
     invokes it. Each change of the selection sends the selection message;
     invoking sends the invocation message, both with the selected indices
     ("index"). In a ScrollView it sets up the scroll bars.

     Differences to Haiku: the list owns its items (add_item() takes them as
     std::unique_ptr, remove_item() and replace_item() give them back,
     make_empty() destroys them); no archiving and scripting; the scroll range
   is the pixel count (Haiku's is one less). The selection stays right where
     Haiku's lost track: after selecting a range with a disabled end and
     after moving, swapping or replacing items.
*/
class LIBNGUI_EXPORT ListView : public View, public Invoker {
 public:
  ListView(gfx::Rect frame, std::string_view name,
           ListViewType type = ListViewType::single_selection,
           ResizingMode resizing_mode = follow_left_top,
           ViewFlags flags = ViewFlag::will_draw | ViewFlag::frame_events |
                             ViewFlag::navigable);
  /*!< A list view at \a frame. */
  explicit ListView(std::string_view name,
                    ListViewType type = ListViewType::single_selection,
                    ViewFlags flags = ViewFlag::will_draw |
                                      ViewFlag::frame_events |
                                      ViewFlag::navigable);
  /*!< A list view for a layout. */
  ~ListView() override;
  /*!< Destroys the view and its items. */

  void draw(look::DrawContext& context) override;
  /*!< Its items, one below the other; first the look's
       row backgrounds where it draws them
       (ControlLook::list_rows_by_look(), 18.17). */
  void attached_to_window() override;
  /*!< Measures the items; the window is the target if
       none is set. */
  void frame_resized(float new_width, float new_height) override;
  void set_font(const text::Font& font,
                text::FontModeFlags mode = text::font_all) override;
  /*!< As BView's; the items are measured anew in it
       (Haiku: while in a window; NewGUI: always). */
  void targeted_by_scroll_view(ScrollView* view) override;
  void key_down(std::string_view bytes) override;
  /*!< Up, Down, Home, End select; Page Up and Down
       scroll; Enter and Space invoke. */
  void mouse_down(gfx::Point where) override;
  /*!< Selects; a double click invokes. */
  void mouse_up(gfx::Point where) override;
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;
  /*!< In a single selection list, the selection follows
       the pressed mouse. */

  void get_preferred_size(float* width, float* height) override;
  /*!< As wide as the widest item, as high as all. */
  gfx::Size min_size() override;
  /*!< 10 × 10. */
  gfx::Size preferred_size() override;
  /*!< 100 × 50. */
  void make_focus(bool focused = true) override;
  /*!< Highlights the border of its scroll view; draws
       anew where the look shows the focus in the
       selected rows (18.17). */
  void window_activated(bool active) override;
  /*!< Draws anew where the look shows the focus in
       the selected rows (18.17). */

  virtual bool add_item(std::unique_ptr<ListItem> item);
  /*!< Appends \a item. */
  virtual bool add_item(std::unique_ptr<ListItem> item, std::int32_t at_index);
  /*!< Inserts \a item at \a at_index. */
  virtual bool add_list(std::vector<std::unique_ptr<ListItem>> items,
                        std::int32_t at_index);
  /*!< Inserts \a items at \a at_index. */
  virtual bool add_list(std::vector<std::unique_ptr<ListItem>> items);
  /*!< Appends \a items. */
  virtual std::unique_ptr<ListItem> remove_item(std::int32_t index);
  /*!< Takes item \a index out and gives it back. */
  virtual std::unique_ptr<ListItem> remove_item(ListItem* item);
  /*!< Takes \a item out and gives it back. */
  virtual bool remove_items(std::int32_t index, std::int32_t count);
  /*!< Takes \a count items out and destroys them. */

  virtual void set_selection_message(std::unique_ptr<Message> message);
  /*!< Sent when the selection changes. */
  virtual void set_invocation_message(std::unique_ptr<Message> message);
  /*!< Sent when it is invoked (Invoker's message). */
  Message* selection_message() const;
  /*!< The selection message, or nullptr. */
  std::uint32_t selection_command() const;
  /*!< Its what, or 0. */
  Message* invocation_message() const;
  /*!< The invocation message, or nullptr. */
  std::uint32_t invocation_command() const;
  /*!< Its what, or 0. */

  virtual void set_list_type(ListViewType type);
  /*!< Single or multiple selection. */
  ListViewType list_type() const;
  /*!< Single or multiple selection. */

  ListItem* item_at(std::int32_t index) const;
  /*!< Item \a index, or nullptr. */
  std::int32_t index_of(gfx::Point point) const;
  /*!< The item at \a point, or -1. */
  std::int32_t index_of(const ListItem* item) const;
  /*!< The index of \a item, or -1. */
  ListItem* first_item() const;
  /*!< The first item, or nullptr. */
  ListItem* last_item() const;
  /*!< The last item, or nullptr. */
  bool has_item(const ListItem* item) const;
  /*!< Whether \a item is in the list. */
  std::int32_t count_items() const;
  /*!< The number of items. */
  std::span<const std::unique_ptr<ListItem>> items() const;
  /*!< All items in order (Haiku's Items(), the array of
       the list). */
  virtual void make_empty();
  /*!< Destroys all items. */
  bool is_empty() const;
  /*!< Whether it has no items. */
  void do_for_each(const std::function<bool(ListItem* item)>& function);
  /*!< Calls \a function with each item until it returns
       true; \a function may add and remove items, the
       walk goes on at the next index. */

  void invalidate_item(std::int32_t index);
  /*!< Redraws item \a index. */

  void set_sidebar(bool sidebar);
  /*!< NewGUI (18.17): marks the list as a sidebar, a
       list of places or sources beside a window's
       content (macOS's source list), which the look
       may draw differently (ListKind::sidebar_list,
       sidebar_outline); redraws it. Not by default. */
  bool is_sidebar() const;
  /*!< Whether the list is marked as a sidebar. */
  look::ListKind look_kind() const;
  /*!< NewGUI (18.17): the kind of list the look draws
       it as: ListKind::list or Outline, as a sidebar
       sidebar_list or sidebar_outline. */
  using View::scroll_to;
  void scroll_to(std::int32_t index);
  /*!< Scrolls so that item \a index is visible. */
  void scroll_to_selection();
  /*!< Scrolls to the first selected item. */

  void select(std::int32_t index, bool extend = false);
  /*!< Selects item \a index; without \a extend the others
       lose their selection. */
  void select(std::int32_t from, std::int32_t to, bool extend = false);
  /*!< Selects the items \a from to \a to. */
  bool is_item_selected(std::int32_t index) const;
  /*!< Whether item \a index is selected. */
  std::int32_t current_selection(std::int32_t index = 0) const;
  /*!< The \a index-th selected item, or -1. */
  std::expected<void, Error> invoke(const Message* message = nullptr) override;
  /*!< Sends \a message (or the invocation message) with
       "when", "source" and the selected "index"es. */
  void message_received(Message* message) override;
  /*!< Scripting: counts "Item" and invokes items by
       index or range; counts, gets, sets and invokes the
       "Selection" (Haiku's properties); otherwise as
       BView's. */
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  /*!< Its scripting properties; otherwise as BView's. */
  std::expected<void, Error> get_supported_suites(Message* data) override;
  /*!< "suite/vnd.Be-list-view" and BView's. */

  void deselect_all();
  /*!< Deselects all items. */
  void deselect_except(std::int32_t except_from, std::int32_t except_to);
  /*!< Deselects all items but these. */
  void deselect(std::int32_t index);
  /*!< Deselects item \a index. */
  virtual void selection_changed();
  /*!< Hook: the selection changed. It may change the
       list; remove_item() then still takes out the item
       it was called for (nullptr if the hook took it
       out). Should the hook select that item again, it
       still leaves, deselected, and the hook is called
       once more. */
  virtual bool initiate_drag(gfx::Point where, std::int32_t index,
                             bool was_selected);
  /*!< Hook: the mouse was pressed on item \a index at
       \a where (\a was_selected: it was selected before)
       and moved 5 pixels away. A list that drags its items
       starts the drag here (drag_message()) and returns
       true; the selection then stays as it is. Nothing by
       default (false), as in Haiku. */

  virtual void sort_items(int (*compare)(const ListItem*, const ListItem*));
  /*!< Sorts the items by \a compare (less than 0: the
       first comes first); deselects all. */
  bool swap_items(std::int32_t a, std::int32_t b);
  /*!< Swaps two items. */
  bool move_item(std::int32_t from, std::int32_t to);
  /*!< Moves an item. */
  std::unique_ptr<ListItem> replace_item(std::int32_t index,
                                         std::unique_ptr<ListItem> item);
  /*!< Puts \a item in place of item \a index and gives
       that back; nullptr if \a index is invalid. */
  gfx::Rect item_frame(std::int32_t index);
  /*!< Where item \a index is drawn. */

  // Accessibility

  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /*!< Role list; focus. */
  void get_accessible_items(
      std::vector<accessibility::AccessibleItem>* items) const override;
  /*!< Its items: list_item, the text of a StringItem as name,
       Selected, Disabled; Click. */
  std::expected<void, Error> perform_accessible_item_action(
      std::int32_t index, accessibility::AccessibleAction action,
      const Message& data) override;
  /*!< Click selects the item (alone), as a click does. */

 protected:
  /*! What do_miscellaneous() is asked to do. */
  enum class MiscCode : std::uint8_t {
    no_op,   /*!< B_NO_OP */
    replace, /*!< B_REPLACE_OP */
    move,    /*!< B_MOVE_OP */
    swap     /*!< B_SWAP_OP */
  };

  /*! Its arguments (Haiku's MiscData, without the union). */
  struct MiscData {
    std::int32_t a; /*!< Index (replace), from (move), a (swap). */
    std::int32_t b; /*!< to (move), b (swap). */
    std::unique_ptr<ListItem> item;
    /*!< The new item (replace); the old one afterwards. */
  };

  virtual bool do_miscellaneous(MiscCode code, MiscData* data);
  /*!< Replaces, moves or swaps items; OutlineListView
       changes what that means. */
  virtual void draw_item(ListItem* item, look::DrawContext& context,
                         gfx::Rect item_rect, bool complete = false);
  /*!< Draws \a item in its text color
       (ControlLook::list_item_text_color(), 18.17; dimmed
       when disabled). */

 private:
  friend class OutlineListView;

  // What mouse_down() starts (Haiku's track_data).
  struct TrackData {
    gfx::Point drag_start;
    std::int32_t item_index;
    std::uint32_t selected_click_count;
    bool is_active;
    bool was_selected;
    std::optional<Clock::Time> last_click_time;
    bool try_drag;
    bool is_dragging;
  };

  look::ControlStateFlags row_flags(const ListItem* item) const;
  void init_object(ListViewType type);
  void fixup_scroll_bar();
  void invalidate_from(std::int32_t index);
  void update_items();
  bool do_select(std::int32_t index, bool extend);
  bool do_select(std::int32_t from, std::int32_t to, bool extend);
  bool do_deselect(std::int32_t index);
  bool deselect_all_except(std::int32_t except_from, std::int32_t except_to);
  std::int32_t calc_first_selected(std::int32_t after);
  std::int32_t calc_last_selected(std::int32_t before);
  void update_selection_range();
  void notify_selection();
  bool do_swap_items(std::int32_t a, std::int32_t b);
  bool do_move_item(std::int32_t from, std::int32_t to);
  std::unique_ptr<ListItem> do_replace_item(std::int32_t index,
                                            std::unique_ptr<ListItem> item);
  void recalc_item_tops(std::int32_t start, std::int32_t end = -1);
  void do_selection(std::int32_t index);
  ModifierFlags modifiers() const;

  std::vector<std::unique_ptr<ListItem>> list_;
  ListViewType list_type_ = ListViewType::single_selection;
  std::int32_t first_selected_ = -1;
  std::int32_t last_selected_ = -1;
  std::int32_t anchor_index_ = -1;
  std::unique_ptr<Message> select_message_;
  ScrollView* scroll_view_ = nullptr;
  TrackData track_;
  bool sidebar_ = false;
};

}  // namespace ngui::widgets
