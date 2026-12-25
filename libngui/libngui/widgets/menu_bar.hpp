// SPDX-FileCopyrightText: 2003-2015 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief MenuBar: the menus along the top of a window.

#include <libngui/export.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/widgets/menu.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>
#include <vector>

namespace ngui::widgets::details {
class MenuTracker;
}  // namespace ngui::widgets::details

namespace ngui::platform::extension {
struct SystemMenuItem;
}  // namespace ngui::platform::extension

namespace ngui::widgets {

/// Which border a menu bar has (Haiku's menu_bar_border); kept for ported code,
/// it does not change the drawing (as in Haiku).
enum class MenuBarBorder : std::uint8_t {
  frame,     ///< B_BORDER_FRAME
  contents,  ///< B_BORDER_CONTENTS
  each_item  ///< B_BORDER_EACH_ITEM
};

/// The menus of a window in a row (Haiku's BMenuBar). Pressing an item opens
/// its menu in a popup of the window; the menus follow the mouse: release on an
/// item to choose it, or click and release on the bar to keep the menus open
/// and click again (sticky mode). A click outside, Escape or the window
/// becoming inactive closes them.
///
/// Keyboard: Command+Escape opens the first menu of the window's key menu bar
/// (the last one attached, see Window::set_key_menu_bar()). The arrow keys move
/// through the items and menus, Enter or Space chooses, a trigger chooses its
/// item if triggers are enabled. In sticky mode the bar takes the focus and
/// gives it back when the menus close. The shortcuts of the items work while
/// the menus are closed (see Window::add_shortcut()).
///
/// On a platform with a menu bar of the system (macOS) the window's
/// key menu bar is shown there while the window is in front, and hides in the
/// window; set_uses_system_menu_bar(false) keeps it in the window.
///
/// A bar in a row that is too narrow for its items shows an item "»" at the
/// right end instead of those that do not fit; it opens a menu of them, with
/// their submenus (NewGUI; Haiku cut them off). The bar's items stay as they
/// are (count_items(), item_at()); while an item is in that menu, its submenu's
/// superitem() is the item standing in for it there. That menu is the bar's
/// own: read it, but change the bar's items instead (see overflow_item()).
/// Removing an item of the bar while that menu is in use closes the open menus
/// first; menus_ended() may then change or destroy the bar, and remove_item()
/// gives back nullptr if the item is gone. Menus that it opens again close as
/// well. In a layout the bar may be as narrow
/// as its first item and "»".
///
/// Differences to Haiku: tracking runs on the window's thread, driven by events
/// (Haiku: a thread of its own that polls the mouse); the window hands it all
/// mouse events and the keys while it runs. Enter, Space and triggers open an
/// item's submenu instead of closing the menus.
class LIBNGUI_EXPORT MenuBar : public Menu {
 public:
  /// A menu bar at \a frame.
  /// \param frame Its frame, in the future parent's coordinates.
  /// \param name Its name (Handler::name()).
  /// \param resizing_mode How it follows its parent's size; by default it
  /// grows in width and stays at the top.
  /// \param layout How the items are arranged; in a row by default.
  /// \param resize_to_fit Whether it sizes itself to its items.
  MenuBar(
      gfx::Rect frame, std::string_view name,
      ResizingMode resizing_mode = {.horizontal = HorizontalFollow::left_right,
                                    .vertical = VerticalFollow::top},
      MenuLayout layout = MenuLayout::in_row, bool resize_to_fit = true);
  /// A menu bar for a layout.
  /// \param name Its name (Handler::name()).
  /// \param layout How the items are arranged; in a row by default.
  /// \param flags More view flags; will_draw, frame_events and
  /// supports_layout are always added.
  explicit MenuBar(std::string_view name,
                   MenuLayout layout = MenuLayout::in_row,
                   ViewFlags flags = {});
  /// Closes its menus and destroys it.
  ~MenuBar() override;
  MenuBar(const MenuBar&) = delete;
  MenuBar& operator=(const MenuBar&) = delete;
  MenuBar(MenuBar&&) = delete;
  MenuBar& operator=(MenuBar&&) = delete;

  /// Becomes the window's key menu bar.
  void attached_to_window() override;
  /// Closes its menus; is no longer the key menu bar. The window's
  /// menus_ended() then comes with the next message (it may remove the bar,
  /// which is being detached).
  void detached_from_window() override;
  /// Border, background and items.
  /// \param context The canvas, look and environment to draw with.
  void draw(look::DrawContext& context) override;
  /// Starts tracking the menus.
  /// \param where The mouse position, in its coordinates.
  void mouse_down(gfx::Point where) override;

  /// Lays the items out anew (which fit).
  /// \param width The new width of the frame, in logical pixels.
  /// \param height The new height of the frame, in logical pixels.
  void frame_resized(float width, float height) override;
  /// NewGUI: a row as narrow as its first item and "»".
  /// \return The minimum size, in logical pixels; explicit parts win.
  gfx::Size min_size() override;
  /// Unlimited width.
  /// \return The maximum size: unlimited width, the menu's height; explicit
  /// parts win.
  gfx::Size max_size() override;

  /// Kept for ported code.
  /// \param border The border; only stored.
  virtual void set_border(MenuBarBorder border);
  /// Kept for ported code.
  /// \return The border set_border() stored.
  [[nodiscard]] MenuBarBorder border() const;
  /// The sides of the bar's background frame.
  /// \param borders The sides to draw.
  void set_borders(look::BorderFlags borders);
  /// The sides of the bar's background frame.
  /// \return The sides that are drawn.
  [[nodiscard]] look::BorderFlags borders() const;

  /// Whether its menus are open.
  /// \return true while its menus are open, false otherwise.
  [[nodiscard]] bool is_tracking() const;
  /// NewGUI: the item "»" while not all items fit, its submenu holding the
  /// others; nullptr while all fit. Read-only: the bar fills the submenu with
  /// stand-ins for its items, lends them their submenus and takes them back;
  /// adding, removing or moving its items is not supported.
  /// \return The item "»", owned by the bar; nullptr while all items fit.
  [[nodiscard]] MenuItem* overflow_item();
  /// As above, for a menu bar that is only read (ADR-162).
  /// \return The item "»", owned by the bar; nullptr while all items fit.
  [[nodiscard]] const MenuItem* overflow_item() const;

  /// Whether, as the key menu bar, it goes into the system's menu bar where
  /// there is one (macOS) and hides in the window; true by default.
  /// \param uses true to go into the system's menu bar, false to stay in the
  /// window.
  void set_uses_system_menu_bar(bool uses);
  /// Whether it goes into the system's menu bar.
  /// \return The value of set_uses_system_menu_bar(); true by default.
  [[nodiscard]] bool uses_system_menu_bar() const;

  // Accessibility

  /// Role menu_bar; its items as Menu's.
  /// \param info Receives the description.
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;
  /// AccessibleAction::click opens the item's menu, as the keyboard does;
  /// while its menus are open, as Menu's.
  /// \param index The item's index in the bar, from 0.
  /// \param action The action asked for.
  /// \param data What the action needs; passed on to Menu's.
  /// \return Nothing on success; for a click ErrorCode::not_found for no such
  /// item, ErrorCode::not_supported for a disabled one; otherwise Menu's
  /// result.
  [[nodiscard]] std::expected<void, Error> perform_accessible_item_action(
      std::int32_t index, accessibility::AccessibleAction action,
      const Message& data) override;

 private:
  friend class Menu;
  friend class details::MenuTracker;
  friend class ngui::Window;
  friend class MenuField;

  void init_data();
  [[nodiscard]] std::int32_t visible_count() const;
  [[nodiscard]] bool has_overflow() const;
  void update_overflow();
  void restore_overflow();
  [[nodiscard]] Menu* lent_submenu_shown() const;
  [[nodiscard]] bool close_lent_submenus();
  bool restore_overflow_for_change();
  void sync_overflow();
  void start_menu_bar(std::int32_t menu_index, bool sticky = true,
                      gfx::Rect* special_rect = nullptr);

  // For the window, which passes them on to the system's menu bar.
  [[nodiscard]] std::vector<platform::extension::SystemMenuItem> system_items()
      const;
  void invoke_system_item(std::uint64_t id);

  [[nodiscard]] bool items_leaving() override;
  void items_laid_out() override;
  [[nodiscard]] std::int32_t shown_item_count() const override;
  [[nodiscard]] const MenuItem* trailing_item() const override;
  [[nodiscard]] MenuItem* trailing_item() override;
  void submenu_opening(MenuItem* item) override;

  MenuBarBorder border_ = MenuBarBorder::frame;
  look::BorderFlags borders_ = look::all_borders;
  std::unique_ptr<details::MenuTracker> tracker_;
  bool uses_system_menu_bar_ = true;
  // hidden by the window for the system's menu bar
  bool hidden_for_system_menu_bar_ = false;
  // "»", made the first time items do not fit
  std::unique_ptr<MenuItem> overflow_item_;
  // the first item in the overflow menu, -1 for none
  std::int32_t first_hidden_ = -1;
  // the items in the overflow menu, in order
  std::vector<MenuItem*> proxied_;
};

}  // namespace ngui::widgets
