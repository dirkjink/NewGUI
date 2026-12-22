/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the widgets and the print job may do with a window beyond its public
// API: the one friend of Window for them, so that a widget that needs more of
// its window changes this header, not window.hpp, which most of the library
// includes. On the window's thread.

#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/handler.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/private/tool_tip_popup.hpp>
#include <libngui/window.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <utility>

namespace ngui::widgets {
class MenuItem;
}  // namespace ngui::widgets

namespace ngui::widgets::details {
class MenuTracking;
}  // namespace ngui::widgets::details

namespace ngui::details {

struct WidgetWindowAccess {
  // The window whose thread dispatches the current message, nullptr if none
  // does (Window::dispatching_window()).
  [[nodiscard]] static Window* dispatching_window() {
    return Window::dispatching_window();
  }
  // The window's platform window, the parent of a native dialog; nullptr if
  // it has none.
  [[nodiscard]] static platform::extension::PlatformWindow* platform_window(
      const Window& window) {
    return window.platform_window_.get();
  }
  // Where the mouse was on the screen at the last mouse event, and the
  // buttons held then.
  [[nodiscard]] static std::optional<gfx::Point> last_mouse(
      const Window& window) {
    return window.last_mouse_;
  }
  [[nodiscard]] static MouseButtons buttons(const Window& window) {
    return window.buttons_;
  }
  static void schedule_update(Window& window) { window.schedule_update(); }
  // \a view destroyed after the message being dispatched.
  static void dispose_later(Window& window, std::unique_ptr<View> view) {
    window.dispose_later(std::move(view));
  }

  // Popups (menus, tooltips).
  static View* open_popup_surface(Window& window, std::unique_ptr<View> view,
                                  bool tooltip) {
    return window.open_popup_surface(std::move(view), tooltip);
  }
  [[nodiscard]] static std::unique_ptr<View> close_popup_surface(Window& window,
                                                                 View* view) {
    return window.close_popup_surface(view);
  }
  // The menu tracking that gets the events, nullptr while none runs.
  [[nodiscard]] static widgets::details::MenuTracking* menu_tracking(
      const Window& window) {
    return window.menu_tracking_;
  }
  static void set_menu_tracking(Window& window,
                                widgets::details::MenuTracking* tracking) {
    window.menu_tracking_ = tracking;
  }
  // The tooltip the window shows, nullptr before the first one.
  [[nodiscard]] static widgets::details::ToolTipPopup* tool_tip(
      const Window& window) {
    return window.tool_tip_.get();
  }
  // The window's tooltip, made on first use.
  static widgets::details::ToolTipPopup& make_tool_tip(Window& window) {
    if (window.tool_tip_ == nullptr) {
      window.tool_tip_ =
          std::make_unique<widgets::details::ToolTipPopup>(&window);
    }
    return *window.tool_tip_;
  }

  // Shortcuts of menu items and text views.
  static void add_item_shortcut(Window& window, std::uint32_t* key,
                                ModifierFlags* modifiers,
                                widgets::MenuItem* item) {
    window.add_item_shortcut(key, modifiers, item);
  }
  static void remove_shortcut_to(Window& window, std::uint32_t key,
                                 ModifierFlags modifiers,
                                 const Handler* target) {
    window.remove_shortcut_to(key, modifiers, target);
  }

  // The input method of a text view.
  static void set_text_input_area(Window& window, gfx::Rect rect,
                                  std::int32_t cursor) {
    window.set_text_input_area(rect, cursor);
  }
  static void clear_composition(Window& window) { window.clear_composition(); }
};

}  // namespace ngui::details
