// SPDX-FileCopyrightText: 2002-2015 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief ListView: a list of items to select.

#include <libngui/clock.hpp>
#include <libngui/export.hpp>
#include <libngui/invoker.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/list_item.hpp>

#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ngui::widgets {

class ScrollView;

/// Whether a list view selects one item or several (Haiku's list_view_type).
enum class ListViewType : std::uint8_t {
  single_selection,   ///< B_SINGLE_SELECTION_LIST
  multiple_selection  ///< B_MULTIPLE_SELECTION_LIST
};

/// Compares two list items for ListView::sort_items(): less than 0 if the
/// first comes first, as strcmp().
using ListItemCompare = std::function<int(const ListItem*, const ListItem*)>;

/// A list of items, one below the other (Haiku's BListView): selected
/// with the mouse (Shift extends, Command toggles in a multiple selection
/// list) and the arrow keys, Home and End; a double click, Enter or Space
/// invokes what is selected, and nothing without a selection (Haiku sent the
/// message without an index). Each change of the selection calls
/// selection_changed() and then sends the selection message (ADR-140), also
/// while the selection follows the pressed mouse; invoking sends the invocation
/// message, both with the selected indices ("index"). In a ScrollView it sets
/// up the scroll bars.
///
/// Differences to Haiku: the list owns its items (add_item() takes them as
/// std::unique_ptr, remove_item() and replace_item() give them back,
/// make_empty() destroys them); no archiving; the scroll range is the pixel
/// count (Haiku's is one less). The selection stays right where Haiku's lost
/// track: after selecting a range with a disabled end and after moving,
/// swapping or replacing items.
class LIBNGUI_EXPORT ListView : public View, public Invoker {
 public:
  /// A list view at \a frame.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param type Whether it selects one item or several.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  ListView(gfx::Rect frame, std::string_view name,
           ListViewType type = ListViewType::single_selection,
           ResizingMode resizing_mode = follow_left_top,
           ViewFlags flags = ViewFlag::will_draw | ViewFlag::frame_events |
                             ViewFlag::navigable);
  /// A list view for a layout.
  /// \param name Its name, as find_view() and scripting look it up.
  /// \param type Whether it selects one item or several.
  /// \param flags What it asks of its window (flags()).
  explicit ListView(std::string_view name,
                    ListViewType type = ListViewType::single_selection,
                    ViewFlags flags = ViewFlag::will_draw |
                                      ViewFlag::frame_events |
                                      ViewFlag::navigable);

  /// Its items, one below the other; first the look's row backgrounds where it
  /// draws them (ControlLook::list_rows_by_look(), 18.17).
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  void draw(look::DrawContext& context) override;
  /// Measures the items; the window is the target if none is set.
  void attached_to_window() override;
  void frame_resized(float new_width, float new_height) override;
  /// As View's; the items are measured anew in it (Haiku: while in a window;
  /// NewGUI: always).
  /// \param font The font to take the parts from.
  /// \param mode Which parts of \a font to take; all by default.
  void set_font(const text::Font& font,
                text::FontModeFlags mode = text::font_all) override;
  /// NewGUI: a press ends here, as with a release; none reaches a view that
  /// left its window.
  void detached_from_window() override;
  void targeted_by_scroll_view(ScrollView* view) override;
  /// Up, Down, Home, End select; Page Up and Down scroll and leave the
  /// selection; Enter and Space invoke what is selected. As in Haiku;
  /// ColumnListView, which has a focus row, treats Page Up, Page Down and Space
  /// differently (ADR-066).
  /// \param bytes The typed text, UTF-8; possibly empty.
  void key_down(std::string_view bytes) override;
  /// Selects; a double click on a selected item invokes.
  /// \param where The mouse position, in the list view's coordinates.
  void mouse_down(gfx::Point where) override;
  /// In a single selection list: released on another item than the pressed
  /// one, that item is selected, if no move selected it before (a disabled one
  /// deselects all, as a click on it); released off the items, the pressed
  /// item is selected again. A change is notified, an unchanged selection is
  /// not (Haiku notified at every such release).
  /// \param where The mouse position, in the list view's coordinates.
  void mouse_up(gfx::Point where) override;
  /// In a single selection list, the selection follows the pressed mouse to
  /// each enabled item; every change is notified at once (hook, then message;
  /// ADR-140. Haiku moved the selection silently and notified at the release).
  /// \param where The mouse position, in the list view's coordinates.
  /// \param transit Whether the mouse entered, moved inside, left or moved
  /// outside the view.
  /// \param drag_message The dragged message, owned by the toolkit and valid
  /// during the call; nullptr if nothing is dragged.
  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag_message) override;

  /// As wide as the widest item, as high as all.
  /// \param width Receives the width of the widest item, in logical pixels; may
  /// be nullptr.
  /// \param height Receives the height of all items together, in logical
  /// pixels; may be nullptr.
  void get_preferred_size(float* width, float* height) override;
  /// 10 × 10.
  /// \return The minimum size, in logical pixels.
  gfx::Size min_size() override;
  /// 100 × 50.
  /// \return The preferred size, in logical pixels.
  gfx::Size preferred_size() override;
  /// Highlights the border of its scroll view; draws anew where the look shows
  /// the focus in the selected rows (18.17).
  /// \param focused true to take the keyboard focus, false to give it up.
  void make_focus(bool focused = true) override;
  /// Draws anew where the look shows the focus in the selected rows (18.17).
  /// \param active true if the window became active, false if inactive.
  void window_activated(bool active) override;

  /// Appends \a item.
  /// \param item The item to append, taken over by the list.
  /// \return true if it was added, false if \a item is nullptr (then it is
  /// destroyed).
  virtual bool add_item(std::unique_ptr<ListItem> item);
  /// Inserts \a item at \a at_index.
  /// \param item The item to insert, taken over by the list.
  /// \param at_index Where to insert it, from 0 to count_items().
  /// \return true if it was added, false if \a item is nullptr or \a at_index
  /// is out of range (then \a item is destroyed).
  virtual bool add_item(std::unique_ptr<ListItem> item, std::int32_t at_index);
  /// Inserts \a items at \a at_index.
  /// \param items The items to insert, in order, taken over by the list.
  /// \param at_index Where to insert them, from 0 to count_items().
  /// \return true if they were added, false if one of them is nullptr or
  /// \a at_index is out of range (then none is added and all are destroyed).
  virtual bool add_list(std::vector<std::unique_ptr<ListItem>> items,
                        std::int32_t at_index);
  /// Appends \a items.
  /// \param items The items to append, in order, taken over by the list.
  /// \return true if they were added, false if one of them is nullptr (then
  /// none is added and all are destroyed).
  virtual bool add_list(std::vector<std::unique_ptr<ListItem>> items);
  /// Takes item \a index out and gives it back. A selected item is deselected
  /// and the change notified (hook, then message) when it is out of the list
  /// (NewGUI: ADR-140; Haiku notifies first).
  /// \param index The item's index, from 0.
  /// \return The item, now owned by the caller and deselected; nullptr if
  /// \a index is out of range.
  [[nodiscard]] virtual std::unique_ptr<ListItem> remove_item(
      std::int32_t index);
  /// Takes \a item out and gives it back, as remove_item(std::int32_t) does.
  /// \param item The item to take out; nullptr or an item not in the list does
  /// nothing.
  /// \return \a item, now owned by the caller and deselected; nullptr if it is
  /// not in the list.
  [[nodiscard]] virtual std::unique_ptr<ListItem> remove_item(ListItem* item);
  /// Takes \a count items out and destroys them. Deselects all items,
  /// also those outside the range, and notifies if one was selected (hook,
  /// then message, when the items are out).
  /// \param index The first item's index, from 0.
  /// \param count How many items to destroy; fewer if the list ends before.
  /// \return true if the items were removed, false if \a index is out of range
  /// or \a count is negative.
  virtual bool remove_items(std::int32_t index, std::int32_t count);

  /// Sent when the selection changes.
  /// \param message The new selection message; the list owns it. nullptr for
  /// none.
  virtual void set_selection_message(std::unique_ptr<Message> message);
  /// Sent when it is invoked (Invoker's message).
  /// \param message The new invocation message; the list owns it. nullptr for
  /// none.
  virtual void set_invocation_message(std::unique_ptr<Message> message);
  /// The selection message, or nullptr.
  /// \return The selection message, owned by the list; nullptr if there is
  /// none.
  [[nodiscard]] Message* selection_message();
  /// As above, for a list that is only read (ADR-162).
  /// \return The selection message, owned by the list; nullptr if there is
  /// none.
  [[nodiscard]] const Message* selection_message() const;
  /// Its what, or 0.
  /// \return The what of the selection message; 0 if there is none.
  [[nodiscard]] std::uint32_t selection_command() const;
  /// The invocation message, or nullptr.
  /// \return The invocation message, owned by the list; nullptr if there is
  /// none.
  [[nodiscard]] Message* invocation_message();
  /// As above, for a list that is only read (ADR-162).
  /// \return The invocation message, owned by the list; nullptr if there is
  /// none.
  [[nodiscard]] const Message* invocation_message() const;
  /// Its what, or 0.
  /// \return The what of the invocation message; 0 if there is none.
  [[nodiscard]] std::uint32_t invocation_command() const;

  /// Single or multiple selection (NewGUI: Haiku's SetListType(), named as
  /// ColumnListView's).
  /// \param mode The new mode; from multiple to single selection only the
  /// first selected item stays selected.
  virtual void set_selection_mode(ListViewType mode);
  /// Single or multiple selection (NewGUI: list_type() before).
  /// \return Whether it selects one item or several.
  [[nodiscard]] ListViewType selection_mode() const;

  /// Item \a index, or nullptr.
  /// \param index The item's index, from 0.
  /// \return The item, owned by the list; nullptr if \a index is out of range.
  [[nodiscard]] ListItem* item_at(std::int32_t index);
  /// As above, for a list that is only read (ADR-162).
  /// \param index The item's index, from 0.
  /// \return The item, owned by the list; nullptr if \a index is out of range.
  [[nodiscard]] const ListItem* item_at(std::int32_t index) const;
  /// The item at \a point, or -1.
  /// \param point A point in the list view's coordinates; only its y counts.
  /// \return The index of the item at \a point, from 0; -1 if there is none.
  [[nodiscard]] std::int32_t index_of(gfx::Point point) const;
  /// The index of \a item, or -1.
  /// \param item The item to look for; may be nullptr.
  /// \return Its index, from 0; -1 if it is nullptr or not in the list.
  [[nodiscard]] std::int32_t index_of(const ListItem* item) const;
  /// The first item, or nullptr.
  /// \return The first item, owned by the list; nullptr for an empty list.
  [[nodiscard]] ListItem* first_item();
  /// As above, for a list that is only read (ADR-162).
  /// \return The first item, owned by the list; nullptr for an empty list.
  [[nodiscard]] const ListItem* first_item() const;
  /// The last item, or nullptr.
  /// \return The last item, owned by the list; nullptr for an empty list.
  [[nodiscard]] ListItem* last_item();
  /// As above, for a list that is only read (ADR-162).
  /// \return The last item, owned by the list; nullptr for an empty list.
  [[nodiscard]] const ListItem* last_item() const;
  /// Whether \a item is in the list.
  /// \param item The item to look for; may be nullptr.
  /// \return true if \a item is in the list, false otherwise.
  [[nodiscard]] bool has_item(const ListItem* item) const;
  /// The number of items.
  /// \return The number of items; 0 for an empty list.
  [[nodiscard]] std::int32_t count_items() const;
  /// All items in order (Haiku's Items(), the array of the list).
  /// \return The items, owned by the list; valid until the list changes.
  [[nodiscard]] std::span<ListItem* const> items();
  /// As above, for a list that is only read (ADR-162).
  /// \return The items, owned by the list; valid until the list changes.
  [[nodiscard]] std::span<const ListItem* const> items() const;
  /// Destroys all items. Deselects them first and notifies if one was
  /// selected (hook, then message, before the items leave).
  virtual void make_empty();
  /// Whether it has no items.
  /// \return true if the list has no items, false otherwise.
  [[nodiscard]] bool is_empty() const;
  /// Calls \a function with each item until it returns true; \a function may
  /// add and remove items, the walk goes on at the next index.
  /// \param function Called with each item, owned by the list; returns true to
  /// stop. An empty one is a programming error: it asserts and nothing
  /// happens (ADR-138).
  void do_for_each(const std::function<bool(ListItem* item)>& function);
  /// As above, for a list that is only read (ADR-162).
  /// \param function Called with each item, owned by the list; returns true to
  /// stop. An empty one is a programming error: it asserts and nothing
  /// happens (ADR-138).
  void do_for_each(
      const std::function<bool(const ListItem* item)>& function) const;

  /// Redraws the view, which NewGUI records whole (Haiku: item \a index only).
  /// \param index The item's index, from 0; NewGUI redraws the whole view.
  void invalidate_item(std::int32_t index);

  /// NewGUI (18.17): marks the list as a sidebar, a list of places or sources
  /// beside a window's content (macOS's source list), which the look may draw
  /// differently (ListKind::sidebar_list, sidebar_outline); redraws it. Not by
  /// default.
  /// \param sidebar true to mark the list as a sidebar, false for a normal
  /// list.
  void set_sidebar(bool sidebar);
  /// Whether the list is marked as a sidebar.
  /// \return true if the list is marked as a sidebar, false otherwise (the
  /// default).
  [[nodiscard]] bool is_sidebar() const;
  /// NewGUI (18.17): the kind of list the look draws it as: ListKind::list or
  /// ListKind::outline, as a sidebar ListKind::sidebar_list or
  /// ListKind::sidebar_outline.
  /// \return ListKind::list or ListKind::outline (for an OutlineListView);
  /// ListKind::sidebar_list or ListKind::sidebar_outline for one marked as a
  /// sidebar.
  [[nodiscard]] look::ListKind look_kind() const;
  using View::scroll_to;
  /// Scrolls so that item \a index is visible.
  /// \param index The item's index, from 0; clamped to the list. Nothing
  /// happens for an empty list.
  void scroll_to(std::int32_t index);
  /// Scrolls to the first selected item.
  void scroll_to_selection();

  /// Selects item \a index; without \a extend the others lose their selection.
  /// NewGUI: a single selection list ignores \a extend (Haiku did not). A
  /// disabled item is not selected, but without \a extend the others are
  /// deselected all the same, so that nothing is selected then (as in Haiku).
  /// A change is notified (hook, then message).
  /// \param index The item's index, from 0; out of range does nothing.
  /// \param extend true to keep the other selected items, false to deselect
  /// them.
  void select(std::int32_t index, bool extend = false);
  /// Selects the items \a start to \a finish; a single selection list selects
  /// the first of them only, without \a extend (NewGUI).
  /// \param start The first item's index, from 0; clamped to the list.
  /// \param finish The last item's index, included; clamped to the list.
  /// Nothing happens if it is less than \a start.
  /// \param extend true to keep the other selected items, false to deselect
  /// them.
  void select(std::int32_t start, std::int32_t finish, bool extend = false);
  /// Whether item \a index is selected.
  /// \param index The item's index, from 0.
  /// \return true if the item is selected, false if not or \a index is out of
  /// range.
  [[nodiscard]] bool is_item_selected(std::int32_t index) const;
  /// The \a index-th selected item, or -1.
  /// \param index Which of the selected items, from 0 for the first.
  /// \return The item's index in the list, from 0; -1 if fewer items are
  /// selected.
  [[nodiscard]] std::int32_t current_selection(std::int32_t index = 0) const;
  /// Sends \a message (or the invocation message) with "when", "source" and the
  /// selected "index"es: in a single selection list always one "index", -1 if
  /// nothing is selected; in a multiple selection list one per selected item,
  /// none if nothing is selected (as in Haiku).
  /// \param message The message to send a copy of, which stays the caller's;
  /// nullptr for the invocation message.
  /// \return Nothing on success; ErrorCode::invalid_argument if there is no
  /// message to send, or the error of Invoker::invoke().
  [[nodiscard]] std::expected<void, Error> invoke(
      const Message* message = nullptr) override;
  /// Scripting: counts "Item" and invokes items by index or range; counts,
  /// gets, sets and invokes the "Selection" (Haiku's properties); otherwise as
  /// View's. NewGUI: when the look changes, the items are measured anew
  /// (specification 18.7).
  /// \param message The message to handle; owned by the looper, not nullptr.
  void message_received(Message* message) override;
  /// Its scripting properties; otherwise as View's.
  /// \param message The scripting message being resolved.
  /// \param index The index of the current specifier in \a message.
  /// \param specifier The current specifier itself.
  /// \param form Its form, e.g. direct_specifier or index_specifier.
  /// \param property The property it names.
  /// \return This list view for "Item" and "Selection"; otherwise
  /// View::resolve_specifier()'s answer.
  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override;
  /// "suite/vnd.Be-list-view" and View's.
  /// \param data The message to add the "suites" and "messages" fields to.
  /// \return Nothing on success; ErrorCode::invalid_argument if \a data is
  /// nullptr, or the error of adding a field.
  [[nodiscard]] std::expected<void, Error> get_supported_suites(
      Message* data) override;

  /// Deselects all items.
  void deselect_all();
  /// Deselects all items but these.
  /// \param except_from The first item to keep selected, from 0.
  /// \param except_to The last item to keep selected, included. Nothing happens
  /// if either is negative or \a except_from is larger.
  void deselect_except(std::int32_t except_from, std::int32_t except_to);
  /// Deselects item \a index.
  /// \param index The item's index, from 0.
  void deselect(std::int32_t index);
  /// Hook: the selection changed. Each operation calls it as its last step,
  /// when the list is as the operation leaves it (ADR-140; Haiku calls it
  /// before it removes or sorts items). It may change the list and its
  /// selection. The hook may take the list
  /// out of its window but must not destroy it: the list sends its selection
  /// message and goes on after the hook. A list that is to go when an item is
  /// chosen is ended from the handler of that message.
  virtual void selection_changed();
  /// Hook: the mouse was pressed on item \a index at \a where (\a was_selected:
  /// it was selected before) and moved 5 pixels away. A list that drags its
  /// items starts the drag here (drag_message()) and returns true; the
  /// selection then stays as it is. Nothing by default (false), as in Haiku.
  /// \param where Where the mouse was pressed, in the list view's coordinates.
  /// \param index The index of the pressed item.
  /// \param was_selected Whether the item was selected before the press.
  /// \return true if a drag was started, false otherwise (the default).
  virtual bool initiate_drag(gfx::Point where, std::int32_t index,
                             bool was_selected);

  /// Sorts the items by \a compare (less than 0: the first comes first).
  /// Deselects all items and notifies if one was selected (hook, then message,
  /// after the sort).
  /// \param compare Compares two items: less than 0 if the first comes first.
  /// Equal items keep their order. Any callable (NewGUI: Haiku's SortItems()
  /// takes a function pointer, so no lambda with captures). An empty one is a
  /// programming error: it asserts and nothing happens (ADR-138).
  virtual void sort_items(const ListItemCompare& compare);
  /// Swaps two items; if one of them is selected and the other not, the
  /// selection changed and is notified (hook, then message).
  /// \param a The index of one item, from 0.
  /// \param b The index of the other item, from 0.
  /// \return true if the items were swapped (or \a a equals \a b), false if an
  /// index is out of range.
  bool swap_items(std::int32_t a, std::int32_t b);
  /// Moves an item; a selected one notifies the selection (hook, then
  /// message).
  /// \param from The item's index, from 0.
  /// \param to The index it gets, from 0 to count_items() - 1.
  /// \return true if the item was moved, false if an index is out of range.
  bool move_item(std::int32_t from, std::int32_t to);
  /// Puts \a item in place of item \a index and gives that back; nullptr if
  /// \a index is invalid.
  /// \param index The index of the item to replace, from 0.
  /// \param item The new item, taken over by the list.
  /// \return The old item, now owned by the caller and deselected; nullptr,
  /// destroying \a item, if \a index is out of range or \a item is nullptr
  /// (ADR-138, \ref ownership). A change of the selection is notified (hook,
  /// then message).
  [[nodiscard]] std::unique_ptr<ListItem> replace_item(
      std::int32_t index, std::unique_ptr<ListItem> item);
  /// Where item \a index is drawn.
  /// \param index The item's index, from 0.
  /// \return The item's frame, as wide as the view, in the list view's
  /// coordinates; an empty rectangle at y 0 if \a index is out of range.
  [[nodiscard]] gfx::Rect item_frame(std::int32_t index) const;

  // Accessibility

  /// Role list; focus.
  /// \param info Receives the description; nothing happens for nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// Its items: AccessibleRole::list_item, ListItem::accessible_name(),
  /// AccessibleState::selected, AccessibleState::disabled;
  /// AccessibleAction::click.
  /// \param items Receives the items, in their order; nothing happens for
  /// nullptr.
  void get_accessible_items(
      std::vector<accessibility::AccessibleItem>* items) const override;
  /// AccessibleAction::click selects the item (alone), as a click does.
  /// \param index The item's index, from 0.
  /// \param action The action asked for.
  /// \param data What the action needs; unused by AccessibleAction::click.
  /// \return Nothing on success; ErrorCode::not_found for an index out of
  /// range, ErrorCode::not_supported for a disabled item, or
  /// View::perform_accessible_item_action()'s answer for other actions.
  [[nodiscard]] std::expected<void, Error> perform_accessible_item_action(
      std::int32_t index, accessibility::AccessibleAction action,
      const Message& data) override;

 protected:
  /// swap_items(); OutlineListView changes what that means.
  /// \param a The index of the one item.
  /// \param b The index of the other.
  /// \return true if the items were swapped or \a a is \a b, false for an
  /// index out of range.
  virtual bool do_swap_items(std::int32_t a, std::int32_t b);
  /// move_item(); OutlineListView refuses it.
  /// \param from The item's index.
  /// \param to Its index afterwards.
  /// \return true if the item was moved, false for an index out of range.
  virtual bool do_move_item(std::int32_t from, std::int32_t to);
  /// replace_item(); OutlineListView replaces in its full list too.
  /// \param index The index of the item to replace.
  /// \param item The new item; destroyed if the replacement fails (ADR-138).
  /// \return The old item; nullptr for an index out of range or no item.
  [[nodiscard]] virtual std::unique_ptr<ListItem> do_replace_item(
      std::int32_t index, std::unique_ptr<ListItem> item);
  /// Draws \a item in its text color (ControlLook::list_item_text_color(),
  /// 18.17; dimmed when disabled). Called while the list walks its items, as
  /// ListItem::draw_item() and ListItem::update(): it must not add, remove or
  /// move items, nor expand or collapse one (a change is posted as a message
  /// instead).
  /// \param item The item to draw, owned by the list.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  /// \param item_rect The item's frame, in the list view's coordinates.
  /// \param complete true to draw the item's background too, as
  /// ListItem::draw_item() takes it.
  virtual void draw_item(ListItem* item, look::DrawContext& context,
                         gfx::Rect item_rect, bool complete = false);

 private:
  friend class OutlineListView;

  // Whether the look draws it as an outline (look_kind()); an
  // OutlineListView is one.
  [[nodiscard]] virtual bool is_outline() const;

  // What mouse_down() starts (Haiku's track_data).
  struct TrackData {
    gfx::Point drag_start{};
    // The serial of the pressed item, 0 for none: its index changes with the
    // list (pressed_index()).
    std::uint64_t item_serial{};
    std::uint32_t selected_click_count{};
    bool is_active{};
    bool was_selected{};
    std::optional<Clock::Time> last_click_time;
    bool try_drag{};
    bool is_dragging{};
  };

  [[nodiscard]] look::ControlStateFlags row_flags(const ListItem* item) const;
  [[nodiscard]] std::int32_t pressed_index() const;
  void init_object(ListViewType type);
  void end_press();
  // Takes \a item, which must not be nullptr, into owned_, and gives it back
  // (nullptr for an item the list does not own); list_ is the caller's.
  ListItem* own(std::unique_ptr<ListItem> item);
  [[nodiscard]] std::unique_ptr<ListItem> release(const ListItem* item);
  void take_from_list(std::int32_t index);
  void measure_anew();
  void fixup_scroll_bar();
  void update_items();
  bool do_select(std::int32_t index, bool extend);
  bool do_select(std::int32_t from, std::int32_t to, bool extend);
  bool do_deselect(std::int32_t index);
  bool deselect_all_except(std::int32_t except_from, std::int32_t except_to);
  [[nodiscard]] std::int32_t calc_first_selected(std::int32_t after) const;
  [[nodiscard]] std::int32_t calc_last_selected(std::int32_t before) const;
  void update_selection_range();
  void notify_selection();
  void recalc_item_tops(std::int32_t start, std::int32_t end = -1);
  void do_selection(std::int32_t index);
  void do_multiple_selection(std::int32_t index, const ListItem& item,
                             ModifierFlags modifiers);
  void select_first_enabled();
  void select_last_enabled();
  void on_up_arrow(bool extend);
  void on_down_arrow(bool extend);
  [[nodiscard]] std::expected<void, Error> execute_specified_items(
      const Message& specifier, std::uint32_t form);
  [[nodiscard]] std::expected<void, Error> set_specified_selection(
      const Message& message, const Message& specifier, std::uint32_t form);
  [[nodiscard]] std::expected<void, Error> set_whole_selection(
      const Message& message);

  // Every item of the list, those an OutlineListView hides, too. An item
  // enters as it is added and leaves as it is removed, replaced or the list
  // ends, at no other time.
  std::unordered_map<const ListItem*, std::unique_ptr<ListItem>> owned_;
  // The items shown, in order: each is in owned_.
  std::vector<ListItem*> list_;
  ListViewType selection_mode_ = ListViewType::single_selection;
  std::int32_t first_selected_ = -1;
  std::int32_t last_selected_ = -1;
  std::int32_t anchor_index_ = -1;
  std::unique_ptr<Message> select_message_;
  ScrollView* scroll_view_ = nullptr;
  TrackData track_;
  bool sidebar_ = false;
};

}  // namespace ngui::widgets
