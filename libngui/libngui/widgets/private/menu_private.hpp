/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Internal parts of the menus: the frame a shown menu sits in, and
// the interface through which a window hands its events to menu tracking.

#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/view.hpp>

#include <cstdint>
#include <string_view>

namespace ngui::widgets {
class Menu;
class MenuItem;
}  // namespace ngui::widgets

namespace ngui::widgets::details {

// The arrows above and below a menu that is higher than the screen
// (Haiku's UpperScroller and LowerScroller): the mouse over an enabled one
// scrolls the menu.
class MenuScroller : public View {
 public:
  MenuScroller(gfx::Rect frame, bool upper);

  void draw(look::DrawContext& context) override;

  [[nodiscard]] bool is_enabled() const;
  void set_enabled(bool enabled);

 private:
  bool upper_;
  bool enabled_ = false;
};

// The height of a scroller (Haiku's kScrollerHeight).
inline constexpr float menu_scroller_height = 12;

// The root view of a menu's popup (Haiku: BMenuWindow with
// B_BORDERED_WINDOW_LOOK and its BMenuFrame): one pixel of border, drawn
// here since there is no decorator, and the menu inside at (1, 1). An empty
// menu shows "<empty>", as Haiku's BMenuFrame.
//
// A menu higher than the screen gets scrollers above and below it (Haiku's
// BMenuWindow::AttachScrollers()); the menu is then as high as the room
// between them and scrolls its bounds (Haiku: the menu keeps its height in
// a smaller BMenuFrame).
class MenuFrame : public View {
 public:
  MenuFrame(gfx::Rect frame, widgets::Menu* menu, float border);

  void draw(look::DrawContext& context) override;

  // The menu is a child, laid out at its full height.
  void attach_scrollers();
  [[nodiscard]] bool has_scrollers() const;
  // The menu's items are laid out anew at \a height.
  void content_resized(float height);
  // Scrolls if \a screen is over an enabled scroller.
  bool check_for_scrolling(gfx::Point screen);
  bool try_scroll_by(float step);
  bool try_scroll_to(float where);
  void set_small_step(float step);
  void get_steps(float* small_step, float* large_step) const;
  // Scrolls so that \a top to \a bottom of the menu are visible.
  void scroll_to_show(float top, float bottom);

 private:
  void scroll_items_by(float step);

  widgets::Menu* menu_;
  // Haiku's border around the menu, 1; 0 where the look rounds
  // menus and draws their edge itself (18.16)
  float border_;
  MenuScroller* upper_scroller_ = nullptr;
  MenuScroller* lower_scroller_ = nullptr;
  float scroll_step_ = 19.0F;
  float value_ = 0;
  float limit_ = 0;
};

// The what of the tick that re-evaluates the mouse while it stands still
// (the navigation area's timeout); the window passes it to its tracking.
inline constexpr std::uint32_t menu_tracker_tick = four_char_code("_MTT");
// The poll of a menu's tracking hook (Menu::set_tracking_hook()) to the window.
inline constexpr std::uint32_t menu_tracker_hook_tick = four_char_code("_MTH");

// What a window gives to the menu tracking while it runs: all mouse events
// on the screen, from every surface, and the keys.
class MenuTracking {
 public:
  MenuTracking() = default;
  virtual ~MenuTracking() = default;
  MenuTracking(const MenuTracking&) = delete;
  MenuTracking& operator=(const MenuTracking&) = delete;
  MenuTracking(MenuTracking&&) = delete;
  MenuTracking& operator=(MenuTracking&&) = delete;

  virtual void track_mouse(std::uint32_t what, gfx::Point screen,
                           MouseButtons buttons) = 0;
  // True if the key was used.
  virtual bool track_key(std::uint32_t what, std::string_view bytes) = 0;
  // The window was deactivated or a popup closed by the window system.
  virtual void cancel_tracking() = 0;
  // \a view leaves the window.
  virtual void view_detached(View* view) = 0;
  // The tick the tracking asked for (menu_tracker_tick to the window).
  virtual void tick() = 0;
  // The poll of a tracking hook (menu_tracker_hook_tick to the window).
  virtual void poll_hook() = 0;
  // The mouse wheel turned by \a delta_y (msg_mouse_wheel_changed).
  virtual void track_wheel(float delta_y, bool shift) = 0;
  // Assistive technology chose \a item of an open menu: a submenu opens,
  // any other item is invoked, as with Enter. False, and nothing happens,
  // if the item is in no menu that this tracking has open.
  virtual bool choose(widgets::MenuItem* item) = 0;
};

}  // namespace ngui::widgets::details
