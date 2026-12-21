/*
 * Copyright 2001-2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/PopUpMenu.cpp (commit
 * b1d497bb69), without archiving and scripting. NewGUI:
 * go() starts the tracking on the window's thread and returns at once
 * (Haiku: a tracking thread, and _WaitMenu() unless asynchronous); the
 * tracking is MenuTracker's (_StartTrack()).
 *
 * Authors (Haiku):
 *      Marc Flerackers, mflerackers@androme.be
 *      Stefano Ceccherini, burton666@libero.it
 */

#include <libngui/widgets/pop_up_menu.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/private/widget_window_access.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/private/menu_tracker.hpp>
#include <libngui/window.hpp>

#include <expected>
#include <memory>
#include <string_view>
#include <utility>

namespace ngui::widgets {

PopUpMenu::PopUpMenu(std::string_view name, bool radio_mode,
                     bool label_from_marked, MenuLayout layout)
    : Menu(name, layout),
      tracker_(std::make_unique<details::MenuTracker>(this)) {
  if (radio_mode) {
    set_radio_mode(true);
  }

  if (label_from_marked) {
    set_label_from_marked(true);
  }
}

PopUpMenu::~PopUpMenu() {
  // NewGUI: give the menu back from its popup before it goes (Haiku
  // waited for the tracking thread).
  tracker_->stop(nullptr);
}

std::expected<void, Error> PopUpMenu::go(gfx::Point where, GoOptions options,
                                         DoneFunction done) {
  // Get a pointer to the window from which go() was called
  Window* window = ngui::details::WidgetWindowAccess::dispatching_window();
  if (window == nullptr) {
    return failure(ErrorCode::invalid_argument,
                   "go() outside a window's message");
  }
  if (tracker_->is_tracking() ||
      ngui::details::WidgetWindowAccess::menu_tracking(*window) != nullptr) {
    return failure(ErrorCode::invalid_argument, "menus are open");
  }

  // use_where_ is read by screen_location(), a virtual that
  // Menu::show_menu() calls
  where_ = where;
  use_where_ = true;

  const gfx::Rect* click_to_open =
      options.click_to_open.has_value() ? &*options.click_to_open : nullptr;
  DoneFunction finished = [this, done = std::move(done)](MenuItem* item) {
    use_where_ = false;
    if (done) {
      done(item);
    }
  };
  if (!tracker_->start_pop_up(
          window, options.keep_open, click_to_open,
          ngui::details::WidgetWindowAccess::last_mouse(*window),
          ngui::details::WidgetWindowAccess::buttons(*window),
          options.auto_invoke, std::move(finished))) {
    use_where_ = false;
    return failure(ErrorCode::invalid_argument, "the menu cannot be shown");
  }
  return {};
}

std::expected<void, Error> PopUpMenu::go(std::unique_ptr<PopUpMenu> menu,
                                         gfx::Point where, GoOptions options,
                                         DoneFunction done) {
  if (menu == nullptr) {
    return failure(ErrorCode::invalid_argument, "no menu");
  }

  Window* window = ngui::details::WidgetWindowAccess::dispatching_window();
  PopUpMenu* raw = menu.get();
  // The menu owns itself while it is open; the window destroys it after
  // the message that closed it (Haiku: the tracking thread deleted it).
  auto owner = std::make_shared<std::unique_ptr<PopUpMenu>>(std::move(menu));
  DoneFunction finished = [owner, window,
                           done = std::move(done)](MenuItem* item) {
    if (done) {
      done(item);
    }
    if (window != nullptr && *owner != nullptr) {
      ngui::details::WidgetWindowAccess::dispose_later(*window,
                                                       std::move(*owner));
    }
  };
  // Not opened, the menu goes with \c owner on return.
  return raw->go(where, options, std::move(finished));
}

bool PopUpMenu::is_tracking() const { return tracker_->is_tracking(); }

gfx::Point PopUpMenu::screen_location() {
  // This case is when the PopUpMenu is standalone
  if (use_where_) {
    return where_;
  }

  // This case is when the PopUpMenu is inside a MenuField
  MenuItem* super_item = superitem();
  Menu* super_menu = supermenu();
  // NewGUI: neither (Haiku: a crash)
  if (super_item == nullptr || super_menu == nullptr) {
    return Menu::screen_location();
  }

  MenuItem* selected_item = find_item(super_item->label());
  const gfx::Rect super_frame = super_item->frame();
  gfx::Point point =
      super_menu->convert_to_screen({super_frame.x0, super_frame.y0});

  if (selected_item != nullptr) {
    while (selected_item->menu() != this &&
           selected_item->menu()->superitem() != nullptr) {
      selected_item = selected_item->menu()->superitem();
    }
    point.y -= selected_item->frame().y0;
  }

  return point;
}

}  // namespace ngui::widgets
