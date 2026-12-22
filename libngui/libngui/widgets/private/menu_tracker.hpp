/*
 * Copyright 2001-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The tracking of a menu bar's menus or of a stand-alone pop-up
// menu: Haiku's BMenuBar::_Track(), BMenu::_Track() and
// BMenu::KeyDown(), driven by the window's events instead of polling the
// mouse in a thread of their own. Internal.

#include <libngui/clock.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/widgets/private/menu_private.hpp>

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string_view>

namespace ngui {
class View;
}  // namespace ngui

namespace ngui::widgets {
class Menu;
class MenuBar;
class MenuItem;
}  // namespace ngui::widgets

namespace ngui::widgets::details {

// The what of the tick that re-evaluates the mouse while it stands still
// (the navigation area's timeout); the window passes it to its tracker.
inline constexpr std::uint32_t menu_tracker_tick = four_char_code("_MTT");
// The poll of a menu's tracking hook (Menu::set_tracking_hook()) to the window.
inline constexpr std::uint32_t menu_tracker_hook_tick = four_char_code("_MTH");

// While it runs, the window hands it all mouse events on the screen, from every
// surface, and the keys.
class MenuTracker {
 public:
  // \a root is a menu bar or a stand-alone pop-up menu.
  explicit MenuTracker(widgets::Menu* root);
  ~MenuTracker();
  MenuTracker(const MenuTracker&) = delete;
  MenuTracker& operator=(const MenuTracker&) = delete;
  MenuTracker(MenuTracker&&) = delete;
  MenuTracker& operator=(MenuTracker&&) = delete;

  [[nodiscard]] bool is_tracking() const;
  // Expires with the tracker: who calls stop() and goes on
  // afterwards checks it (see stop()).
  [[nodiscard]] std::weak_ptr<bool> alive() const;
  // \a screen is the mouse position, if known (not when the
  // keyboard starts).
  void start(std::int32_t menu_index, bool sticky,
             const gfx::Rect* special_rect, std::optional<gfx::Point> screen,
             MouseButtons buttons);
  // Shows the stand-alone root in a popup of \a window and tracks
  // it (Haiku's BPopUpMenu::_StartTrack()); \a done gets the
  // chosen item or nullptr. False if it cannot be shown.
  bool start_pop_up(Window* window, bool sticky, const gfx::Rect* click_to_open,
                    std::optional<gfx::Point> screen, MouseButtons buttons,
                    bool auto_invoke,
                    std::function<void(widgets::MenuItem*)> done);
  // The tick the tracking asked for (menu_tracker_tick to the window).
  void tick();
  // The poll of a tracking hook (menu_tracker_hook_tick to the window).
  void poll_hook();
  // The mouse wheel turned by \a delta_y (msg_mouse_wheel_changed).
  void track_wheel(float delta_y, bool shift);
  // Ends the tracking; the hooks it calls last (done,
  // menus_ended()) may destroy this tracker. With \a ended_later,
  // menus_ended() comes with a message after the current one (the
  // bar is being detached; menus_ended() may remove it).
  void stop(widgets::MenuItem* chosen, bool ended_later = false);

  void track_mouse(std::uint32_t what, gfx::Point screen, MouseButtons buttons);
  // True if the key was used.
  bool track_key(std::uint32_t what, std::string_view bytes);
  // The window was deactivated or a popup closed by the window system.
  void cancel_tracking();
  // Assistive technology chose \a item of an open menu: a submenu opens,
  // any other item is invoked, as with Enter. False, and nothing happens,
  // if the item is in no menu that this tracking has open.
  bool choose(widgets::MenuItem* item);
  // \a view leaves the window.
  void view_detached(View* view);

 private:
  // What Haiku's _Track() of each menu keeps on its stack.
  struct Level {
    compat::Rect nav_area_rect_above;
    compat::Rect nav_area_rect_below;
    Clock::Time selected_time{};
    // NewGUI: unset instead of Haiku's 0, which a clock may well show
    std::optional<Clock::Time> navigation_area_time;
  };

  void evaluate(bool buttons_changed);
  bool scroll_menu_under_mouse(widgets::Menu* deepest);
  widgets::MenuItem* hover_menu(widgets::Menu* level);
  widgets::MenuItem* hover_bar(widgets::Menu* deepest);
  void update_state_close(widgets::Menu* level, widgets::MenuItem* item);
  void update_bar_state_close(widgets::MenuItem* item);
  void set_sticky(bool sticky);
  void steal_focus();
  void restore_focus();
  void key_down(widgets::Menu* menu, char key, std::string_view bytes);
  void on_left_arrow(widgets::Menu* menu, char key, std::string_view bytes);
  static void scroll_page(const widgets::Menu* menu, char key);
  void choose_by_trigger(widgets::Menu* menu, std::string_view bytes);
  bool select_next_item(widgets::Menu* menu, widgets::MenuItem* item,
                        bool forward);
  [[nodiscard]] widgets::MenuItem* next_item(const widgets::Menu* menu,
                                             widgets::MenuItem* item,
                                             bool forward) const;
  bool open_or_choose(widgets::Menu* menu, widgets::MenuItem* item);
  [[nodiscard]] widgets::Menu* deepest_shown_menu() const;
  // the supermenu of \a menu, none for the root
  [[nodiscard]] widgets::Menu* outer(const widgets::Menu* menu) const;
  [[nodiscard]] bool has_open(const widgets::Menu* menu) const;
  static bool on_screen(const widgets::Menu* menu, gfx::Point screen);
  void update_state_open_select(widgets::Menu* menu, widgets::MenuItem* item,
                                gfx::Point screen);
  static bool in_navigation_area(const widgets::Menu* menu, const Level& level,
                                 compat::Point position,
                                 bool in_nav_area_rect_above);
  static void update_navigation_area(widgets::Menu* menu, gfx::Point screen,
                                     Level& level);
  void schedule_tick(Clock::Time when);
  void check_tracking_hook();
  [[nodiscard]] static MenuFrame* frame_of(const widgets::Menu* menu);
  void invalidate_field();

  void begin(Window* window, bool sticky, const gfx::Rect* special_rect,
             std::optional<gfx::Point> screen, MouseButtons buttons);

  widgets::Menu* root_;
  // the root if it is a menu bar
  widgets::MenuBar* bar_;
  // the bar is a MenuField's (Haiku's _BMCMenuBar_);
  // set by begin(): the bar makes its tracker in
  // MenuBar's constructor, before it is a
  // MenuFieldBar
  bool field_bar_ = false;
  Window* window_ = nullptr;
  bool tracking_ = false;
  bool auto_invoke_ = true;
  std::function<void(widgets::MenuItem*)> done_;
  // the end of the click time of a pop-up menu: released before,
  // it stays open (Haiku's second Track() in _StartTrack())
  std::optional<Clock::Time> click_end_;
  bool sticky_ = false;
  gfx::Point where_ = {0, 0};
  bool mouse_known_ = false;
  // Haiku's MENU_STATE_KEY_TO_SUBMENU: the keyboard navigates, the
  // mouse outside the menus does not deselect
  bool key_navigation_ = false;
  // Haiku's fPrevFocusToken: the focus view before the bar stole
  // the focus
  View* prev_focus_ = nullptr;
  bool focus_stolen_ = false;
  MouseButtons buttons_;
  std::optional<gfx::Rect> extra_rect_;
  std::map<const widgets::Menu*, Level> levels_;
  std::unique_ptr<MessageRunner> ticker_;
  // polls a tracking hook while one is asked
  std::unique_ptr<MessageRunner> hook_ticker_;
  // expires with the tracker: stop() may destroy
  // it (see there)
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

}  // namespace ngui::widgets::details
