/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The popups of a window (NewGUI): menus, tooltips and the image of a drag,
// each a root view on a platform popup of its own, and the list the window
// keeps them in. Outside window.hpp, which most of the library includes;
// window_popup.cpp defines the list. On the window's thread.

#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/handler.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/material.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace ngui::details {

// A popup of the window (NewGUI): a root view whose frame is on the
// screen, the platform popup it is shown in and what is drawn there. It is
// a handler of the window, so that the popup's events arrive in the
// window's thread.
class PopupSurface : public Handler {
 public:
  explicit PopupSurface(Window* window) : Handler("popup"), window(window) {}

  void message_received(Message* message) override {
    window->popup_event(this, message);
  }

  Window* window;
  std::unique_ptr<View> root;
  std::unique_ptr<platform::extension::PlatformWindow> platform_window;
  gfx::extension::SurfaceRef surface;
  float scale = 1;
  std::vector<gfx::Rect> dirty;
  gfx::DisplayListRef last_frame;
  // NewGUI: a menu's rounded corners (18.16), 0 for square
  float corner_radius = 0;
  // NewGUI: how far a menu's shadow reaches beyond it (18.16); the
  // platform window is that much larger, the root at (left, top) in it
  look::Insets shadow{.left = 0, .top = 0, .right = 0, .bottom = 0};
  // NewGUI: the window system draws the look's material behind the menu
  // (18.20); the look's shadow stays outside it
  bool material = false;

  [[nodiscard]] bool has_shadow() const {
    return shadow != look::Insets{.left = 0, .top = 0, .right = 0, .bottom = 0};
  }

  // The platform window's frame on the screen around the root's \a frame.
  [[nodiscard]] gfx::Rect outer(const gfx::Rect& frame) const {
    return {frame.x0 - shadow.left, frame.y0 - shadow.top,
            frame.x1 + shadow.right, frame.y1 + shadow.bottom};
  }

  // The root's \a frame in the platform window: where the menu takes the
  // mouse.
  [[nodiscard]] gfx::Rect inner(const gfx::Rect& frame) const {
    return {shadow.left, shadow.top, shadow.left + frame.width(),
            shadow.top + frame.height()};
  }

  // Tells the platform window to take the mouse only on the menu, not on
  // its shadow, for the root's \a frame.
  void set_input_shape(const gfx::Rect& frame) const {
    if (platform_window == nullptr || !has_shadow()) {
      return;
    }
    platform::extension::WindowFrameLayout layout;
    layout.input = {inner(frame)};
    platform_window->set_frame_layout(layout);
  }

  // Tells the platform window where the menu's material lies, for the
  // root's \a frame (18.20), dark for a \a dark palette.
  void set_material(const gfx::Rect& frame, bool dark) {
    if (platform_window == nullptr || !material) {
      return;
    }
    platform_window->set_materials({{.rect = inner(frame),
                                     .radius = corner_radius,
                                     .material = look::Material::menu,
                                     .dark = dark}});
  }
};

// The open popups of a window, in the order they opened.
class PopupSurfaces {
 public:
  using List = std::vector<std::unique_ptr<PopupSurface>>;

  [[nodiscard]] const List& list() const { return list_; }
  void add(std::unique_ptr<PopupSurface> popup);
  // \a popup taken out of the list; nullptr if it is not there.
  [[nodiscard]] std::unique_ptr<PopupSurface> take(const PopupSurface* popup);
  // The popup whose root view is \a root, nullptr if none is.
  [[nodiscard]] PopupSurface* of_root(const View* root) const;
  // Whether \a view is in one of the popups.
  [[nodiscard]] bool has_view(const View* view) const;
  // Calls \a visit with every open popup, once: \a visit may run hooks of
  // the views, which may open and close popups; it comes to every popup
  // that is open when its turn comes (finding 3 of the architecture review
  // of 2026-12-20).
  void for_each(const std::function<void(PopupSurface&)>& visit) const;

 private:
  [[nodiscard]] PopupSurface* next(std::vector<std::int32_t>& visited) const;

  List list_;
};

}  // namespace ngui::details
