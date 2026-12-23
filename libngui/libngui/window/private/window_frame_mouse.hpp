/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The mouse on the frame NewGUI draws (Haiku's DefaultWindowBehaviour): the
// part under the mouse, the resize cursor, and the moving, resizing, tab
// sliding and buttons while the frame is pressed. A friend of Window, so
// that these steps live outside window.hpp, which most of the library
// includes; window_frame_mouse.cpp defines them. On the window's thread.

#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/message.hpp>
#include <libngui/window.hpp>

#include <cstdint>

namespace ngui::details {

// The mouse pressed on the frame NewGUI draws (Haiku's DefaultWindowBehaviour
// and its states).
struct FrameTracking {
  // Which button on which part of the frame starts which action is decided
  // in FrameMouse::down().
  enum class Action : std::uint8_t {
    drag,           // DragState: the window moves
    resize,         // ResizeState: the right bottom corner
    resize_border,  // ResizeBorderState: the borders nearest to the press
    slide_tab,      // SlideTabState: the tab along the top
    button          // DecoratorButtonState: close, zoom or minimize
  };

  Action action = Action::drag;
  look::WindowDecorator::Region region = look::WindowDecorator::Region::none;
  gfx::Point start{};  // the mouse on the screen
  gfx::Rect frame{};   // the content area then
  float tab_offset = 0;

  // the action of the primary button on a part of the frame
  static Action primary_action(const look::WindowDecorator& decorator,
                               look::WindowDecorator::Region region,
                               ModifierFlags modifiers);

  // The name of \a action, for the trace (NGUI_TRACE_FRAME). A switch
  // without a default, so that the compiler reports an action that has no
  // name here (-Wswitch).
  static const char* action_name(Action action) {
    switch (action) {
      case Action::drag:
        return "move";
      case Action::resize:
        return "resize at the corner";
      case Action::resize_border:
        return "resize at a border";
      case Action::slide_tab:
        return "slide the tab";
      case Action::button:
        return "button";
    }
    // a value outside the enumeration, only possible through a cast
    return "unknown";
  }
};

struct FrameMouse {
  /// The mouse event \a message on \a window, which has a frame NewGUI
  /// draws: true if the frame takes it, false if it is for the views.
  [[nodiscard]] static bool event(Window& window, Message* message);

 private:
  // The mouse moved over the frame, nothing pressed on it.
  static void moved(Window& window, const Message& message, gfx::Point where);
  // The mouse pressed: true if the frame takes it and tracks the mouse.
  static bool down(Window& window, const Message& message, gfx::Point where,
                   gfx::Point screen);
  // The mouse moved while the frame tracks it.
  static void tracking_moved(Window& window, gfx::Point where,
                             gfx::Point screen);
  // The buttons are up while the frame tracks the mouse.
  static void tracking_released(Window& window);
  // The window resized by the borders nearest to the press.
  static void resize_by_borders(Window& window, float dx, float dy);
};

}  // namespace ngui::details
