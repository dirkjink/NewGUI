/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What a window asks of the menus it shows. The menus are widgets and so above
// the window (ADR-152): they implement these interfaces.

#include <libngui/gfx/point.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>

#include <cstdint>
#include <string_view>

namespace ngui {
class View;
}  // namespace ngui

namespace ngui::widgets {
class MenuItem;
}  // namespace ngui::widgets

namespace ngui::details {

// The what of the tick that re-evaluates the mouse while it stands still
// (the navigation area's timeout); the window passes it to the tracking.
inline constexpr std::uint32_t menu_tracker_tick = four_char_code("_MTT");
// The poll of a menu's tracking hook (Menu::set_tracking_hook()) to the window.
inline constexpr std::uint32_t menu_tracker_hook_tick = four_char_code("_MTH");

// The tracking of open menus (widgets::details::MenuTracker). While it runs,
// the window hands it all mouse events on the screen, from every surface, and
// the keys. On the window's thread. Any call may end and destroy it.
class MenuTracking {
 public:
  MenuTracking() = default;
  virtual ~MenuTracking() = default;
  MenuTracking(const MenuTracking&) = delete;
  MenuTracking& operator=(const MenuTracking&) = delete;
  MenuTracking(MenuTracking&&) = delete;
  MenuTracking& operator=(MenuTracking&&) = delete;

  // The tick the tracking asked for (menu_tracker_tick to the window).
  virtual void tick() = 0;
  // The poll of a tracking hook (menu_tracker_hook_tick to the window).
  virtual void poll_hook() = 0;
  // The mouse wheel turned by \a delta_y (msg_mouse_wheel_changed).
  virtual void track_wheel(float delta_y, bool shift) = 0;
  virtual void track_mouse(std::uint32_t what, gfx::Point screen,
                           MouseButtons buttons) = 0;
  // True if the key was used.
  virtual bool track_key(std::uint32_t what, std::string_view bytes) = 0;
  // The window was deactivated or a popup closed by the window system.
  virtual void cancel_tracking() = 0;
  // Assistive technology chose \a item of an open menu: a submenu opens,
  // any other item is invoked, as with Enter. False, and nothing happens,
  // if the item is in no menu that this tracking has open.
  virtual bool choose(widgets::MenuItem* item) = 0;
  // \a view leaves the window.
  virtual void view_detached(View* view) = 0;
};

// The root view of a menu's popup (widgets::details::MenuFrame): the look
// rounds it and draws its shadow, and it closes with its menu.
class MenuPopupRoot {
 public:
  MenuPopupRoot() = default;
  virtual ~MenuPopupRoot() = default;
  MenuPopupRoot(const MenuPopupRoot&) = delete;
  MenuPopupRoot& operator=(const MenuPopupRoot&) = delete;
  MenuPopupRoot(MenuPopupRoot&&) = delete;
  MenuPopupRoot& operator=(MenuPopupRoot&&) = delete;

  // Whether the menu still is in it.
  [[nodiscard]] virtual bool holds_menu() const = 0;
};

}  // namespace ngui::details
