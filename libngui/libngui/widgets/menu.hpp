// SPDX-FileCopyrightText: 2007-2025 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief Menu: a list of menu items.

#include <libngui/export.hpp>
#include <libngui/gfx/insets.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/messenger.hpp>
#include <libngui/view.hpp>

#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

namespace ngui::widgets::details {
class MenuTracker;
class MenuFieldBar;
class MenuFrame;
}  // namespace ngui::widgets::details

namespace ngui::widgets {

class MenuItem;

/// How a menu arranges its items (Haiku's menu_layout).
enum class MenuLayout : std::uint8_t {
  in_row,     ///< B_ITEMS_IN_ROW: side by side, as in a menu bar.
  in_column,  ///< B_ITEMS_IN_COLUMN: one below the other.
  in_matrix   ///< B_ITEMS_IN_MATRIX: where they are put.
};

/// Compares two menu items for Menu::sort_items(): less than 0 if the first
/// comes first, as strcmp().
using MenuItemCompare = std::function<int(const MenuItem*, const MenuItem*)>;

/// A list of menu items (Haiku's BMenu): in a column, in a row or at given
/// frames; with check marks (one of them in radio mode), shortcuts, triggers
/// and submenus. It sizes itself to its items.
///
/// A submenu opens in a popup of the window its menu bar is in (popups
/// belong to the window); the menu bar tracks the mouse and the keyboard. The
/// shortcuts of its items work in that window while it is attached.
///
/// A menu may make its items when it opens (add_dynamic_item()) and may end the
/// tracking when it wants (set_tracking_hook()).
///
/// Differences to Haiku: the menu owns its items (add_item() takes them as
/// std::unique_ptr, remove_item() gives them back); no scripting. Sizes are
/// pixel counts, one more than Haiku's. No Track(): menus are tracked on the
/// window's thread by events, a pop-up menu with PopUpMenu::go()
/// (asynchronous), a menu bar's with MenuBar; Haiku's Track() served those two.
/// add_dynamic_item() never gets Abort (Haiku: when the mouse left the item
/// while the items were being added; NewGUI adds them in one go).
class LIBNGUI_EXPORT Menu : public View {
 public:
  /// A menu named \a name (the label of its superitem).
  /// \param name Its name, also the label of the item that opens it.
  /// \param layout How it arranges its items.
  explicit Menu(std::string_view name,
                MenuLayout layout = MenuLayout::in_column);
  /// A matrix menu; \a width and \a height are ignored, as in Haiku: its size
  /// comes from the items' frames.
  /// \param name Its name, also the label of the item that opens it.
  /// \param width The width, in pixels; unused, the size comes from the items'
  /// frames.
  /// \param height The height, in pixels; unused, the size comes from the
  /// items' frames.
  Menu(std::string_view name, float width, float height);
  /// Destroys the menu and its items.
  ~Menu() override;
  Menu(const Menu&) = delete;
  Menu& operator=(const Menu&) = delete;
  Menu(Menu&&) = delete;
  Menu& operator=(Menu&&) = delete;

  /// Installs the items in the window and lays them out.
  void attached_to_window() override;
  /// Uninstalls the items.
  void detached_from_window() override;
  /// Background and items.
  /// \param context The canvas, look and environment to draw with, valid for
  /// this call only.
  void draw(look::DrawContext& context) override;

  /// The size of its items.
  /// \return The size of its items, in logical pixels; the explicit minimum
  /// where set.
  gfx::Size min_size() override;
  /// The size of its items.
  /// \return The size of its items, in logical pixels; the explicit maximum
  /// where set.
  gfx::Size max_size() override;
  /// The size of its items.
  /// \return The size of its items, in logical pixels; the explicit preferred
  /// size where set.
  gfx::Size preferred_size() override;
  /// The size of its items.
  /// \param width Receives the preferred width, in logical pixels; may be
  /// nullptr.
  /// \param height Receives the preferred height, in logical pixels; may be
  /// nullptr.
  void get_preferred_size(float* width, float* height) override;
  /// As View's; the items are laid out anew in it, as Haiku's.
  /// \param font The font to take the parts from.
  /// \param mode Which parts of \a font to take; all by default.
  void set_font(const text::Font& font,
                text::FontModeFlags mode = text::font_all) override;

  /// Adds \a item at the end (not in a matrix).
  /// \param item The item, taken over by the menu.
  /// \return true if it was added; false for nullptr or a matrix menu (\a item
  /// is then destroyed).
  bool add_item(std::unique_ptr<MenuItem> item);
  /// Adds \a item at \a index (not in a matrix).
  /// \param item The item, taken over by the menu.
  /// \param index Its position, from 0 to count_items().
  /// \return true if it was added; false for nullptr, an index out of range or
  /// a matrix menu (\a item is then destroyed).
  bool add_item(std::unique_ptr<MenuItem> item, std::int32_t index);
  /// Adds \a item at \a frame (only in a matrix).
  /// \param item The item, taken over by the menu.
  /// \param frame Its frame, in the menu's coordinates.
  /// \return true if it was added; false for nullptr or a menu that is no
  /// matrix (\a item is then destroyed).
  bool add_item(std::unique_ptr<MenuItem> item, gfx::Rect frame);
  /// Adds an item that opens \a submenu.
  /// \param submenu The submenu, taken over by the new item.
  /// \return true if it was added; false for nullptr or a matrix menu
  /// (\a submenu is then destroyed).
  bool add_item(std::unique_ptr<Menu> submenu);
  /// Adds an item that opens \a submenu at \a index.
  /// \param submenu The submenu, taken over by the new item.
  /// \param index The item's position, from 0 to count_items().
  /// \return true if it was added; false for nullptr, an index out of range or
  /// a matrix menu (\a submenu is then destroyed).
  bool add_item(std::unique_ptr<Menu> submenu, std::int32_t index);
  /// Adds an item that opens \a submenu at \a frame.
  /// \param submenu The submenu, taken over by the new item.
  /// \param frame The item's frame, in the menu's coordinates.
  /// \return true if it was added; false for nullptr or a menu that is no
  /// matrix (\a submenu is then destroyed).
  bool add_item(std::unique_ptr<Menu> submenu, gfx::Rect frame);
  /// Adds a separator at the end.
  /// \return true if it was added, false in a matrix menu.
  bool add_separator_item();
  /// Inserts \a items at \a index, in order (Haiku's AddList() of a BList);
  /// all or none (NewGUI: Haiku stopped at the first that failed).
  /// \param items The items, taken over by the menu.
  /// \param index The position of the first, from 0 to count_items().
  /// \return true if all were added, also none of an empty \a items; false,
  /// adding none and destroying all, if one is nullptr, \a index is out of
  /// range or the menu lays out its items in a matrix.
  bool add_list(std::vector<std::unique_ptr<MenuItem>> items,
                std::int32_t index);
  /// Appends \a items, in order; all or none (NewGUI: as ListView's).
  /// \param items The items, taken over by the menu.
  /// \return true if all were added, also none of an empty \a items; false,
  /// adding none and destroying all, if one is nullptr or the menu lays out
  /// its items in a matrix.
  bool add_list(std::vector<std::unique_ptr<MenuItem>> items);
  /// Puts \a item in place of item \a index and gives that back (NewGUI: as
  /// ListView::replace_item()). In a matrix,
  /// \a item takes the old item's frame. If closing a menu bar's menus moved
  /// the old item, \a item goes where that was then.
  /// \param index The index of the item to replace, from 0.
  /// \param item The new item, taken over by the menu.
  /// \return The old item, now owned by the caller; nullptr, destroying
  /// \a item, if \a index is out of range, \a item is nullptr or the old
  /// item could not leave (a menu bar that its closing menus changed).
  [[nodiscard]] std::unique_ptr<MenuItem> replace_item(
      std::int32_t index, std::unique_ptr<MenuItem> item);
  /// Takes \a item out; nullptr if it is not here.
  /// \param item The item to remove.
  /// \return The item, now owned by the caller; nullptr if it is not in this
  /// menu.
  [[nodiscard]] std::unique_ptr<MenuItem> remove_item(MenuItem* item);
  /// Takes item \a index out.
  /// \param index The item's index, from 0.
  /// \return The item, now owned by the caller; nullptr if \a index is out of
  /// range.
  [[nodiscard]] std::unique_ptr<MenuItem> remove_item(std::int32_t index);
  /// Removes and destroys \a count items from \a index, as
  /// ListView::remove_items() (NewGUI: Haiku clamped a negative index).
  /// \param index The index of the first item, from 0.
  /// \param count How many, 0 or more; a range past the end stops at the
  /// last item.
  /// \return true if the items were removed, false if \a index is out of
  /// range or \a count is negative.
  bool remove_items(std::int32_t index, std::int32_t count);
  /// Removes and destroys all items (NewGUI: as ListView::make_empty()).
  void make_empty();
  /// Takes the item of \a submenu out.
  /// \param submenu The submenu whose item to remove.
  /// \return The item with \a submenu, now owned by the caller; nullptr if no
  /// item here opens it.
  [[nodiscard]] std::unique_ptr<MenuItem> remove_item(Menu* submenu);

  /// The number of items.
  /// \return The number of items, separators included.
  [[nodiscard]] std::int32_t count_items() const;
  /// Whether \a item is in this menu, not counting submenus (NewGUI: as
  /// ListView's).
  /// \param item The item to look for; may be nullptr.
  /// \return true if \a item is one of this menu's items, false otherwise.
  [[nodiscard]] bool has_item(const MenuItem* item) const;
  /// Item \a index, or nullptr.
  /// \param index The item's index, from 0.
  /// \return The item, owned by the menu; nullptr if \a index is out of range.
  [[nodiscard]] MenuItem* item_at(std::int32_t index);
  /// As above, for a menu that is only read (ADR-162).
  /// \param index The item's index, from 0.
  /// \return The item, owned by the menu; nullptr if \a index is out of range.
  [[nodiscard]] const MenuItem* item_at(std::int32_t index) const;
  /// The submenu of item \a index, or nullptr.
  /// \param index The item's index, from 0.
  /// \return The submenu, owned by its item; nullptr if \a index is out of
  /// range or the item has none.
  [[nodiscard]] Menu* submenu_at(std::int32_t index);
  /// As above, for a menu that is only read (ADR-162).
  /// \param index The item's index, from 0.
  /// \return The submenu, owned by its item; nullptr if \a index is out of
  /// range or the item has none.
  [[nodiscard]] const Menu* submenu_at(std::int32_t index) const;
  /// The index of \a item, or -1.
  /// \param item The item to look for.
  /// \return Its index, from 0; -1 if it is not in this menu.
  [[nodiscard]] std::int32_t index_of(const MenuItem* item) const;
  /// The index of the item of \a submenu, or -1.
  /// \param submenu The submenu to look for.
  /// \return The index of its item, from 0; -1 if no item here opens it.
  [[nodiscard]] std::int32_t index_of(const Menu* submenu) const;
  /// The item labeled \a label, also in submenus.
  /// \param label The label, compared exactly.
  /// \return The first item with \a label, depth first; nullptr if there is
  /// none.
  [[nodiscard]] MenuItem* find_item(std::string_view label);
  /// As above, for a menu that is only read (ADR-162).
  /// \param label The label, compared exactly.
  /// \return The first item with \a label, depth first; nullptr if there is
  /// none.
  [[nodiscard]] const MenuItem* find_item(std::string_view label) const;
  /// The item whose message is \a command, also in submenus.
  /// \param command The `what` of the item's message.
  /// \return The first item whose message has \a command, depth first; nullptr
  /// if there is none.
  [[nodiscard]] MenuItem* find_item(std::uint32_t command);
  /// As above, for a menu that is only read (ADR-162).
  /// \param command The `what` of the item's message.
  /// \return The first item whose message has \a command, depth first; nullptr
  /// if there is none.
  [[nodiscard]] const MenuItem* find_item(std::uint32_t command) const;

  /// Sends the messages of all items to \a handler.
  /// \param handler The target, not owned; as MenuItem::set_target() takes it.
  /// \return Nothing; the error of Invoker::set_target() if \a handler is in
  /// no looper (every item is set all the same, with an invalid target).
  [[nodiscard]] std::expected<void, Error> set_target_for_items(
      const Handler* handler);
  /// Sends the messages of all items to \a messenger.
  /// \param messenger The target.
  void set_target_for_items(Messenger messenger);

  /// Enables or disables the menu and its superitem.
  /// \param enable true to enable the menu, false to disable it.
  virtual void set_enabled(bool enable);
  /// At most one item is marked.
  /// \param on Whether at most one item is marked; false also turns
  /// set_label_from_marked() off.
  virtual void set_radio_mode(bool on);
  /// Whether the triggers are underlined.
  /// \param enable Whether the triggers are underlined.
  virtual void set_triggers_enabled(bool enable);
  /// Labels wider than this are shortened; 0 for no limit.
  /// \param width The largest width of a label, in logical pixels; 0 for no
  /// limit.
  virtual void set_max_content_width(float width);

  /// The superitem shows the marked item's label (radio mode).
  /// \param on Whether the superitem shows the marked item's label; true also
  /// turns radio mode on.
  void set_label_from_marked(bool on);
  /// Whether the superitem shows the marked label.
  /// \return true if the superitem shows the marked item's label, false
  /// otherwise.
  [[nodiscard]] bool is_label_from_marked() const;
  /// Enabled, and so is its supermenu.
  /// \return true if this menu and all its supermenus are enabled, false
  /// otherwise.
  [[nodiscard]] bool is_enabled() const;
  /// Whether at most one item is marked.
  /// \return true in radio mode, false otherwise.
  [[nodiscard]] bool is_radio_mode() const;
  /// Whether the triggers are underlined.
  /// \return true if the triggers are underlined, false otherwise.
  [[nodiscard]] bool are_triggers_enabled() const;
  /// Always false, as Haiku's: a menu that stays open is not redrawn for it.
  /// \return Always false.
  [[nodiscard]] static bool is_redraw_after_sticky();
  /// The limit of set_max_content_width(), or 0.
  /// \return The limit of set_max_content_width(), in logical pixels; 0 for
  /// none.
  [[nodiscard]] float max_content_width() const;

  /// The first marked item, or nullptr.
  /// \return The item, owned by the menu; nullptr if none is marked.
  [[nodiscard]] MenuItem* find_marked();
  /// As above, for a menu that is only read (ADR-162).
  /// \return The item, owned by the menu; nullptr if none is marked.
  [[nodiscard]] const MenuItem* find_marked() const;
  /// The index of the first marked item, or -1.
  /// \return The index, from 0; -1 if none is marked.
  [[nodiscard]] std::int32_t find_marked_index() const;

  /// The menu of its superitem, or nullptr.
  /// \return The menu its superitem is in; nullptr if it has no superitem or
  /// that item is in no menu.
  [[nodiscard]] Menu* supermenu();
  /// As above, for a menu that is only read (ADR-162).
  /// \return The menu its superitem is in; nullptr if it has no superitem or
  /// that item is in no menu.
  [[nodiscard]] const Menu* supermenu() const;
  /// The item that opens it, or nullptr.
  /// \return The item, which owns this menu; nullptr if it has none.
  [[nodiscard]] MenuItem* superitem();
  /// As above, for a menu that is only read (ADR-162).
  /// \return The item, which owns this menu; nullptr if it has none.
  [[nodiscard]] const MenuItem* superitem() const;

  /// The space around each item's content. Until it is set, the look's
  /// (look::ControlLook::menu_item_margins()), also after a change of look.
  /// \param left The space left of the content, in logical pixels.
  /// \param top The space above the content, in logical pixels.
  /// \param right The space right of the content, in logical pixels.
  /// \param bottom The space below the content, in logical pixels.
  void set_item_margins(float left, float top, float right, float bottom);
  /// The space around each item's content.
  /// \param left Receives the space left of the content, in logical pixels; may
  /// be nullptr.
  /// \param top Receives the space above the content; may be nullptr.
  /// \param right Receives the space right of the content; may be nullptr.
  /// \param bottom Receives the space below the content; may be nullptr.
  void get_item_margins(float* left, float* top, float* right,
                        float* bottom) const;

  using View::layout;
  /// How the items are arranged.
  /// \return in_row, in_column or in_matrix.
  [[nodiscard]] MenuLayout layout() const;

  /// The menu background.
  /// \param context The canvas, look and environment to draw with.
  virtual void draw_background(look::DrawContext& context);
  /// All items.
  /// \param context The canvas, look and environment to draw with.
  void draw_items(look::DrawContext& context);

  /// What add_dynamic_item() is asked to do (Haiku's add_state).
  enum class AddState : std::uint8_t {
    initial_add,  ///< B_INITIAL_ADD: the menu is about to open.
    processing,   ///< B_PROCESSING: add more.
    /// B_ABORT: stop adding (not sent by NewGUI, see the class).
    abort
  };

  /// Hook: called with initial_add before the menu opens (a menu bar: when it
  /// is attached), then with Processing as long as it returns true; a menu adds
  /// its items here. Nothing by default (false).
  /// \param state What to do: initial_add first, then processing.
  /// \return true to be called again (with processing), false when done.
  virtual bool add_dynamic_item(AddState state);

  /// Haiku's menu_tracking_hook: called while the menu tracks; true ends the
  /// tracking (the state Haiku passed as void* goes into the function).
  using TrackingHook = std::function<bool(Menu* menu)>;

  /// While this menu is the deepest open one (a menu bar: none of its menus
  /// open), \a hook is asked after every event and every 50 ms; true closes the
  /// menus without choosing. An empty function removes it. The hook may close
  /// the menus, set another hook, and remove and destroy the menu bar or the
  /// pop-up menu that tracks (ADR-150).
  /// \param hook Gets this menu; returns true to end the tracking. Empty
  /// removes the hook.
  void set_tracking_hook(TrackingHook hook);

  /// Where the menu's left top corner goes when it opens: beside its superitem
  /// in a column, below it in a row.
  /// \return The left top corner, in screen coordinates; for a menu without
  /// superitem its own left top corner on the screen.
  virtual gfx::Point screen_location();

  /// Sorts the items, keeping equal ones in order.
  /// \param compare Negative if the first item comes before the second, as
  /// strcmp(); any callable (NewGUI: Haiku's SortItems() takes a function
  /// pointer).
  void sort_items(const MenuItemCompare& compare);
  /// Swaps two items.
  /// \param index_a The index of one item, from 0.
  /// \param index_b The index of the other, from 0.
  /// \return true if they were swapped, false if an index is out of range.
  bool swap_items(std::int32_t index_a, std::int32_t index_b);
  /// Moves an item to another index.
  /// \param index_from The item's index, from 0.
  /// \param index_to Its new index, from 0 to count_items() - 1.
  /// \return true if it was moved, false if an index is out of range.
  bool move_item(std::int32_t index_from, std::int32_t index_to);

  // Accessibility

  /// Role menu (an open one, called as the item it opened from; MenuBar's
  /// menu_bar).
  /// \param info Receives the description; nothing happens for nullptr.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// Its items: menu_item with the label as name, checked when marked, selected
  /// when selected, expanded or collapsed with a submenu, disabled; separators
  /// as splitter; click.
  /// \param items Receives one item per menu item, in order; nothing happens
  /// for nullptr.
  void get_accessible_items(
      std::vector<accessibility::AccessibleItem>* items) const override;
  /// AccessibleAction::click chooses the item of an open menu (a submenu
  /// opens), as Enter does.
  /// \param index The item's index, from 0.
  /// \param action The action asked for.
  /// \param data What the action needs; unused by click.
  /// \return Nothing on success; ErrorCode::not_found for an index out of
  /// range, ErrorCode::not_supported for a disabled item or separator or a menu
  /// that is not open; other actions as View's.
  [[nodiscard]] std::expected<void, Error> perform_accessible_item_action(
      std::int32_t index, accessibility::AccessibleAction action,
      const Message& data) override;

 protected:
  /// For MenuBar: a menu at \a frame.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name.
  /// \param resizing_mode How it follows its parent's size (resizing_mode()).
  /// \param flags What it asks of its window (flags()).
  /// \param layout How it arranges its items.
  /// \param resize_to_fit Whether it sizes itself to its items.
  Menu(gfx::Rect frame, std::string_view name, ResizingMode resizing_mode,
       ViewFlags flags, MenuLayout layout, bool resize_to_fit);

  /// Lays the items out anew before they are drawn.
  /// \param descendants Whether the descendants are invalidated as well.
  void layout_invalidated(bool descendants) override;
  /// Lays the items out if needed.
  void do_layout() override;

 private:
  friend class MenuItem;
  friend class MenuBar;
  friend class details::MenuTracker;
  friend class details::MenuFieldBar;
  friend class details::MenuFrame;

  void init_data();
  bool insert_item(std::unique_ptr<MenuItem> item, std::int32_t index);
  void add_dynamic_items();
  // With \a removed_from, the index the item had when it left goes there.
  [[nodiscard]] std::unique_ptr<MenuItem> remove_item_at(
      std::int32_t index, std::int32_t* removed_from = nullptr);
  bool relayout_if_needed();
  void layout_items();
  void lay_out_changed_items();
  void lay_out_shown_items();
  gfx::Size validate_preferred_size();
  void compute_layout(bool best_fit, bool move_items, float* width,
                      float* height);
  void compute_column_layout(bool move_items, const gfx::Rect* override_frame,
                             gfx::Rect& frame);
  void compute_row_layout(bool best_fit, bool move_items, gfx::Rect& frame);
  void compute_matrix_layout(gfx::Rect& frame) const;
  void cache_font_info();
  void item_marked(MenuItem* item);
  void install(Window* target);
  void uninstall();
  void calc_triggers();

  bool show_menu(bool select_first_item = false, Window* window = nullptr);
  void hide_menu();
  [[nodiscard]] bool is_shown() const;
  void select_item(MenuItem* item, bool show_submenu = true,
                   bool select_first_item = false);
  [[nodiscard]] MenuItem* hit_test_items(gfx::Point where);
  gfx::Rect calc_frame(gfx::Point where, bool* scroll_on = nullptr);
  [[nodiscard]] Window* root_window() const;

  // Hooks of MenuBar, which puts the items that do not fit into "»"
  // (finding 17 of the architecture review of 2026-12-19).
  // Before items leave: false if the menu is gone then (a bar's open
  // menus close first, which may destroy it).
  [[nodiscard]] virtual bool items_leaving();
  // After layout_items() laid the items out.
  virtual void items_laid_out();
  // How many items, from the first, are drawn and hit-tested.
  [[nodiscard]] virtual std::int32_t shown_item_count() const;
  // An item drawn and hit-tested after those, not one of the items
  // (MenuBar::overflow_item()); nullptr for none.
  [[nodiscard]] virtual const MenuItem* trailing_item() const;
  [[nodiscard]] virtual MenuItem* trailing_item();
  // Before the submenu of \a item opens.
  virtual void submenu_opening(MenuItem* item);

  std::vector<std::unique_ptr<MenuItem>> items_;
  MenuItem* selected_ = nullptr;
  // the frame of the popup while shown
  View* popup_ = nullptr;
  // shown without a superitem: show_menu() lends the menu, which its owner
  // keeps owning, to the popup's frame, and hide_menu() takes it back from
  // the frame without destroying it
  bool standalone_ = false;
  TrackingHook tracking_hook_;
  // the supermenu on the screen while shown
  Menu* super_ = nullptr;
  MenuItem* superitem_ = nullptr;
  // the margins around each item's content: set_item_margins()'s, else the
  // look's
  [[nodiscard]] gfx::Insets item_margins() const;
  std::optional<gfx::Insets> item_margins_;
  float ascent_ = -1.0F;
  float descent_ = -1.0F;
  float font_height_ = -1.0F;
  MenuLayout layout_;
  float max_content_width_ = 0.0F;
  // Haiku's size (pixels - 1)
  gfx::Size preferred_ = {layout::size_unset, layout::size_unset};
  ResizingMode last_resizing_mode_;
  bool resize_to_fit_ = true;
  bool use_cached_menu_layout_ = false;
  bool enabled_ = true;
  bool dynamic_name_ = false;
  bool radio_mode_ = false;
  bool trigger_enabled_ = false;
  bool has_submenus_ = false;
};

}  // namespace ngui::widgets
