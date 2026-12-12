/*
 * Copyright 2003-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <memory>
#include <string_view>
#include <vector>

#include <libngui/export.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/widgets/menu.hpp>

namespace ngui::widgets::details {
class MenuTracker;
}  // namespace ngui::widgets::details

namespace ngui::widgets {

/*! Which border a menu bar has (Haiku's menu_bar_border); kept for ported
    code, it does not change the drawing (as in Haiku). */
enum class MenuBarBorder : std::uint8_t {
  frame,    /*!< B_BORDER_FRAME */
  contents, /*!< B_BORDER_CONTENTS */
  each_item /*!< B_BORDER_EACH_ITEM */
};

/*! The menus of a window in a row (Haiku's BMenuBar). Pressing an item
    opens its menu in a popup of the window; the menus follow the mouse:
    release on an item to choose it, or click and release on the bar to keep
    the menus open and click again (sticky mode). A click outside, Escape or
    the window becoming inactive closes them.

    Keyboard: Command+Escape opens the first menu of the window's key menu
    bar (the last one attached, see Window::set_key_menu_bar()). The arrow
    keys move through the items and menus, Enter or Space chooses, a
    trigger chooses its item if triggers are enabled. In sticky mode the
    bar takes the focus and gives it back when the menus close. The
    shortcuts of the items work while the menus are closed (see
    Window::add_shortcut()).

    On a platform with a menu bar of the system (macOS, module P3) the
    window's key menu bar is shown there while the window is in front, and
    hides in the window; set_uses_system_menu_bar(false) keeps it in the
    window.

    A bar in a row that is too narrow for its items shows an item "»" at
    the right end instead of those that do not fit; it opens a menu of
    them, with their submenus (NewGUI; Haiku cut them off). The bar's items
    stay as they are (count_items(), item_at()); while an item is in that
    menu, its submenu's superitem() is the item standing in for it there.
    That menu is the bar's own: read it, but change the bar's items instead
    (see overflow_item()). Removing an item of the bar while that menu is in
    use closes the open menus first; menus_ended() may then change or destroy
    the bar, and remove_item() gives back nullptr if the item is gone. In a
    layout the bar may be as narrow as its first item and "»".

    Differences to Haiku: tracking runs on the window's thread, driven by
    events (Haiku: a thread of its own that polls the mouse); the window
    hands it all mouse events and the keys while it runs. Enter, Space and
    triggers open an item's submenu instead of closing the menus.
*/
class LIBNGUI_EXPORT MenuBar : public Menu {
 public:
  MenuBar(gfx::Rect frame, std::string_view name,
          ResizingMode resizing_mode = {HorizontalFollow::left_right,
                                        VerticalFollow::top},
          MenuLayout layout = MenuLayout::in_row, bool resize_to_fit = true);
  /*!< A menu bar at \a frame. */
  MenuBar(std::string_view name, MenuLayout layout = MenuLayout::in_row,
          ViewFlags flags = {});
  /*!< A menu bar for a layout. */
  ~MenuBar() override;
  /*!< Closes its menus and destroys it. */

  void attached_to_window() override;
  /*!< Becomes the window's key menu bar. */
  void detached_from_window() override;
  /*!< Closes its menus; is no longer the key menu bar.
       The window's menus_ended() then comes with the next
       message (it may remove the bar, which is being
       detached). */
  void draw(look::DrawContext& context) override;
  /*!< Border, background and items. */
  void mouse_down(gfx::Point where) override;
  /*!< Starts tracking the menus. */

  void frame_resized(float width, float height) override;
  /*!< Lays the items out anew (which fit). */
  gfx::Size min_size() override;
  /*!< NewGUI: a row as narrow as its first item and
       "»". */
  gfx::Size max_size() override;
  /*!< Unlimited width. */

  virtual void set_border(MenuBarBorder border);
  /*!< Kept for ported code. */
  MenuBarBorder border() const;
  /*!< Kept for ported code. */
  void set_borders(look::BorderFlags borders);
  /*!< The sides of the bar's background frame. */
  look::BorderFlags borders() const;
  /*!< The sides of the bar's background frame. */

  bool is_tracking() const;
  /*!< Whether its menus are open. */
  MenuItem* overflow_item() const;
  /*!< NewGUI: the item "»" while not all items fit, its
       submenu holding the others; nullptr while all fit.
       Read-only: the bar fills the submenu with stand-ins
       for its items, lends them their submenus and takes
       them back; adding, removing or moving its items is
       not supported. */

  void set_uses_system_menu_bar(bool uses);
  /*!< Whether, as the key menu bar, it goes into the
       system's menu bar where there is one (macOS) and
       hides in the window; true by default. */
  bool uses_system_menu_bar() const;
  /*!< Whether it goes into the system's menu bar. */

  // Accessibility

  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /*!< Role menu_bar; its items as Menu's. */
  std::expected<void, Error> perform_accessible_item_action(
      std::int32_t index, accessibility::AccessibleAction action,
      const Message& data) override;
  /*!< Click opens the item's menu, as the keyboard does; while
       its menus are open, as Menu's. */

 private:
  friend class Menu;
  friend class details::MenuTracker;
  friend class ngui::Window;
  friend class MenuField;

  void init_data();
  std::int32_t visible_count() const;
  bool has_overflow() const;
  void update_overflow();
  void restore_overflow();
  bool restore_overflow_for_change();
  void sync_overflow();
  void start_menu_bar(std::int32_t menu_index, bool sticky = true,
                      bool show_menu = false,
                      gfx::Rect* special_rect = nullptr);

  MenuBarBorder border_ = MenuBarBorder::frame;
  look::BorderFlags borders_ = look::all_borders;
  std::unique_ptr<details::MenuTracker> tracker_;
  bool uses_system_menu_bar_ = true;
  bool hidden_for_system_menu_bar_ = false;
  // hidden by the window for the system's menu bar
  std::unique_ptr<MenuItem> overflow_item_;
  // "»", made the first time items do not fit
  std::int32_t first_hidden_ = -1;
  // the first item in the overflow menu, -1 for none
  std::vector<MenuItem*> proxied_;
  // the items in the overflow menu, in order
};

}  // namespace ngui::widgets
