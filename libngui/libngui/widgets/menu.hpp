/*
 * Copyright 2007-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Menu: a list of menu items.

#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>
#include <vector>

#include <libngui/export.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/messenger.hpp>
#include <libngui/view.hpp>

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

/// A list of menu items (Haiku's BMenu): in a column, in a row or at given
/// frames; with check marks (one of them in radio mode), shortcuts, triggers
/// and submenus. It sizes itself to its items.
///
/// A submenu opens in a popup of the window its menu bar is in (W3b: popups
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
  Menu(std::string_view name, MenuLayout layout = MenuLayout::in_column);
  /// A matrix menu of \a width × \a height pixels.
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
  void draw(look::DrawContext& context) override;

  /// The size of its items.
  gfx::Size min_size() override;
  /// The size of its items.
  gfx::Size max_size() override;
  /// The size of its items.
  gfx::Size preferred_size() override;
  /// The size of its items.
  void get_preferred_size(float* width, float* height) override;
  /// As BView's; the items are laid out anew in it, as Haiku's.
  void set_font(const text::Font& font,
                text::FontModeFlags mode = text::font_all) override;

  /// Adds \a item at the end (not in a matrix).
  bool add_item(std::unique_ptr<MenuItem> item);
  /// Adds \a item at \a index (not in a matrix).
  bool add_item(std::unique_ptr<MenuItem> item, std::int32_t index);
  /// Adds \a item at \a frame (only in a matrix).
  bool add_item(std::unique_ptr<MenuItem> item, gfx::Rect frame);
  /// Adds an item that opens \a submenu.
  bool add_item(std::unique_ptr<Menu> submenu);
  /// Adds an item that opens \a submenu at \a index.
  bool add_item(std::unique_ptr<Menu> submenu, std::int32_t index);
  /// Adds an item that opens \a submenu at \a frame.
  bool add_item(std::unique_ptr<Menu> submenu, gfx::Rect frame);
  /// Adds a separator at the end.
  bool add_separator_item();
  /// Inserts \a items at \a index, in order (Haiku's AddList() of a BList);
  /// false if one could not be added (it and the rest are destroyed).
  bool add_list(std::vector<std::unique_ptr<MenuItem>> items,
                std::int32_t index);
  /// Takes \a item out; nullptr if it is not here.
  std::unique_ptr<MenuItem> remove_item(MenuItem* item);
  /// Takes item \a index out.
  std::unique_ptr<MenuItem> remove_item(std::int32_t index);
  /// Removes and destroys \a count items from \a index.
  bool remove_items(std::int32_t index, std::int32_t count);
  /// Takes the item of \a submenu out.
  std::unique_ptr<MenuItem> remove_item(Menu* submenu);

  /// The number of items.
  [[nodiscard]] std::int32_t count_items() const;
  /// Item \a index, or nullptr.
  [[nodiscard]] MenuItem* item_at(std::int32_t index) const;
  /// The submenu of item \a index, or nullptr.
  [[nodiscard]] Menu* submenu_at(std::int32_t index) const;
  /// The index of \a item, or -1.
  std::int32_t index_of(const MenuItem* item) const;
  /// The index of the item of \a submenu, or -1.
  std::int32_t index_of(const Menu* submenu) const;
  /// The item labeled \a label, also in submenus.
  [[nodiscard]] MenuItem* find_item(std::string_view label) const;
  /// The item whose message is \a command, also in submenus.
  [[nodiscard]] MenuItem* find_item(std::uint32_t command) const;

  /// Sends the messages of all items to \a handler.
  void set_target_for_items(const Handler* handler) const;
  /// Sends the messages of all items to \a messenger.
  void set_target_for_items(Messenger messenger) const;

  /// Enables or disables the menu and its superitem.
  virtual void set_enabled(bool enable);
  /// At most one item is marked.
  virtual void set_radio_mode(bool on);
  /// Whether the triggers are underlined.
  virtual void set_triggers_enabled(bool enable);
  /// Labels wider than this are shortened; 0 for no limit.
  virtual void set_max_content_width(float width);

  /// The superitem shows the marked item's label (radio mode).
  void set_label_from_marked(bool on);
  /// Whether the superitem shows the marked label.
  [[nodiscard]] bool is_label_from_marked() const;
  /// Enabled, and so is its supermenu.
  [[nodiscard]] bool is_enabled() const;
  /// Whether at most one item is marked.
  [[nodiscard]] bool is_radio_mode() const;
  /// Whether the triggers are underlined.
  [[nodiscard]] bool are_triggers_enabled() const;
  /// Always false, as Haiku's: a menu that stays open is not redrawn for it.
  [[nodiscard]] static bool is_redraw_after_sticky();
  /// The widest label shown, or 0.
  [[nodiscard]] float max_content_width() const;

  /// The first marked item, or nullptr.
  [[nodiscard]] MenuItem* find_marked() const;
  /// The index of the first marked item, or -1.
  [[nodiscard]] std::int32_t find_marked_index() const;

  /// The menu of its superitem, or nullptr.
  [[nodiscard]] Menu* supermenu() const;
  /// The item that opens it, or nullptr.
  [[nodiscard]] MenuItem* superitem() const;

  /// The space around each item's content.
  void set_item_margins(float left, float top, float right, float bottom);
  /// The space around each item's content.
  void get_item_margins(float* left, float* top, float* right,
                        float* bottom) const;

  using View::layout;
  /// How the items are arranged.
  [[nodiscard]] MenuLayout layout() const;

  /// The menu background.
  virtual void draw_background(look::DrawContext& context);
  /// All items.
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
  virtual bool add_dynamic_item(AddState state);

  /// Haiku's menu_tracking_hook: called while the menu tracks; true ends the
  /// tracking (the state Haiku passed as void* goes into the function).
  using TrackingHook = std::function<bool(Menu* menu)>;

  /// While this menu is the deepest open one (a menu bar: none of its menus
  /// open), \a hook is asked after every event and every 50 ms; true closes the
  /// menus without choosing. An empty function removes it.
  void set_tracking_hook(TrackingHook hook);

  /// Where the menu's left top corner goes when it opens: beside its superitem
  /// in a column, below it in a row.
  virtual gfx::Point screen_location();

  /// Sorts the items, keeping equal ones in order.
  void sort_items(int (*compare)(const MenuItem*, const MenuItem*));
  /// Swaps two items.
  bool swap_items(std::int32_t index_a, std::int32_t index_b);
  /// Moves an item to another index.
  bool move_item(std::int32_t index_from, std::int32_t index_to);

  // Accessibility

  /// Role menu (an open one, called as the item it opened from; MenuBar's
  /// menu_bar).
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// Its items: menu_item with the label as name, checked when marked, selected
  /// when selected, expanded or collapsed with a submenu, disabled; separators
  /// as splitter; click.
  void get_accessible_items(
      std::vector<accessibility::AccessibleItem>* items) const override;
  /// Click chooses the item of an open menu (a submenu opens), as Enter does.
  std::expected<void, Error> perform_accessible_item_action(
      std::int32_t index, accessibility::AccessibleAction action,
      const Message& data) override;

 protected:
  /// For MenuBar: a menu at \a frame.
  Menu(gfx::Rect frame, std::string_view name, ResizingMode resizing_mode,
       ViewFlags flags, MenuLayout layout, bool resize_to_fit);

  /// Lays the items out anew before they are drawn.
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
  std::unique_ptr<MenuItem> remove_item_at(std::int32_t index);
  bool relayout_if_needed();
  void layout_items(std::int32_t index);
  gfx::Size validate_preferred_size();
  void compute_layout(std::int32_t index, bool best_fit, bool move_items,
                      float* width, float* height);
  void compute_column_layout(std::int32_t index, bool best_fit, bool move_items,
                             const gfx::Rect* override_frame, gfx::Rect& frame);
  void compute_row_layout(std::int32_t index, bool best_fit, bool move_items,
                          gfx::Rect& frame);
  void compute_matrix_layout(gfx::Rect& frame) const;
  void cache_font_info();
  void item_marked(MenuItem* item) const;
  void install(Window* target) const;
  void uninstall() const;
  void calc_triggers() const;

  bool show_menu(bool select_first_item = false, Window* window = nullptr);
  void hide_menu();
  [[nodiscard]] bool is_shown() const;
  void select_item(MenuItem* item, bool show_submenu = true,
                   bool select_first_item = false);
  [[nodiscard]] MenuItem* hit_test_items(gfx::Point where) const;
  gfx::Rect calc_frame(gfx::Point where, bool* scroll_on = nullptr);
  [[nodiscard]] Window* root_window() const;

  std::vector<std::unique_ptr<MenuItem>> items_;
  MenuItem* selected_ = nullptr;
  View* popup_ = nullptr;
  bool standalone_ = false;
  TrackingHook tracking_hook_;
  // shown without a superitem, lent by its owner
  // the frame of the popup while shown (W3b)
  gfx::Rect superbounds_ = {0, 0, 0, 0};
  // the supermenu on the screen while shown
  Menu* super_ = nullptr;
  MenuItem* superitem_ = nullptr;
  gfx::Rect pad_{};
  // left, top, right, bottom margins (not a rectangle)
  float ascent_ = -1.0F;
  float descent_ = -1.0F;
  float font_height_ = -1.0F;
  MenuLayout layout_;
  float max_content_width_ = 0.0F;
  gfx::Size preferred_ = {layout::size_unset, layout::size_unset};
  // Haiku's size (pixels - 1)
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
