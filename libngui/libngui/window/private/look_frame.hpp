/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The frame NewGUI draws around the content of a window
// (WindowFrames::look), outside window.hpp, which most of the library
// includes; look_frame.cpp defines it. On the window's thread.

#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/view.hpp>
#include <libngui/window/private/window_frame_mouse.hpp>

#include <memory>
#include <optional>
#include <utility>

namespace ngui::details {

// The decorator that draws the frame, and what belongs to it: the look it
// comes from, the mouse on it and whether it needs drawing. Without a
// decorator the window system draws the frame, or nobody does: outer()
// is the content then, and content_offset() (0, 0).
class LookFrame {
 public:
  // Whether the window was made for a frame of a look (transparent), so that
  // Window::set_look() may add and remove one. Once, as the window is made.
  void set_changeable() { changeable_ = true; }
  [[nodiscard]] bool is_changeable() const { return changeable_; }

  // What draws the frame, or nullptr.
  [[nodiscard]] look::WindowDecorator* decorator() const {
    return decorator_.get();
  }
  // The look that made the decorator, or nullptr.
  [[nodiscard]] const std::shared_ptr<const look::ControlLook>& look() const {
    return look_;
  }
  // Takes \a decorator, which \a look made, in place of the one before.
  void set(std::shared_ptr<const look::ControlLook> look,
           std::unique_ptr<look::WindowDecorator> decorator);
  // Takes the frame away, with the mouse's work on it and its cursor.
  // Invariant: a hook of the window or its views may get here while
  // FrameMouse has a reference to *tracking() and uses decorator(); it reads
  // neither after a call that runs hooks (move_to(), resize_to()).
  void remove();

  // The window with its frame, \a content inside it.
  [[nodiscard]] gfx::Rect outer(gfx::Rect content) const;
  // The content's left top corner in the window.
  [[nodiscard]] gfx::Point content_offset() const;
  // Turns the position in \a message, one in the window, into the content's
  // coordinates.
  void to_content(Message* message) const;
  // Where the frame lies around content of \a size, for the window system;
  // with a decorator.
  [[nodiscard]] platform::extension::WindowFrameLayout layout(
      gfx::Size size) const;
  // \a content, of \a size, inside the frame, as the window shows them; with
  // a decorator.
  [[nodiscard]] gfx::DisplayListRef draw(
      const gfx::DisplayListRef& content, gfx::Size size,
      const DrawEnvironment& environment) const;

  // whether the frame changed since it was drawn
  [[nodiscard]] bool is_dirty() const { return dirty_; }
  void set_dirty(bool dirty) { dirty_ = dirty; }

  // the mouse pressed on the frame, or nullptr
  [[nodiscard]] const FrameTracking* tracking() const {
    return tracking_.get();
  }
  void start_tracking(std::unique_ptr<FrameTracking> tracking) {
    tracking_ = std::move(tracking);
  }
  [[nodiscard]] std::unique_ptr<FrameTracking> end_tracking() {
    return std::move(tracking_);
  }

  // NewGUI (18.9): a resize cursor over the part of the frame that resizes,
  // before the cursor of the view under the mouse
  [[nodiscard]] std::optional<StandardCursor> cursor() const { return cursor_; }
  void set_cursor(std::optional<StandardCursor> cursor) { cursor_ = cursor; }

 private:
  // kept while its decorator lives: the code may be a plugin's (declared
  // before it, so that it goes after it)
  std::shared_ptr<const look::ControlLook> look_;
  std::unique_ptr<look::WindowDecorator> decorator_;
  std::unique_ptr<FrameTracking> tracking_;
  std::optional<StandardCursor> cursor_;
  bool changeable_ = false;
  bool dirty_ = false;
};

}  // namespace ngui::details
