/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Drag and drop in a window, outside window.hpp, which most of the library
// includes; window_drag.cpp defines it. On the window's thread.

#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>
#include <libngui/window/private/window_drop.hpp>

#include <cstdint>
#include <memory>
#include <optional>

namespace ngui::details {

// The drags of a window: the one started in it (View::drag_message()), one
// of the application over it, wherever that started, and a drop from another
// application. A friend of Window, which has one for its whole life.
class WindowDrag {
 public:
  explicit WindowDrag(Window& window) : window_(window) {}

  // A drag of \a message starts at the mouse, with \a image, which has the
  // mouse at \a offset; replies to its drop go to \a reply_to.
  void start(const Message& message, std::unique_ptr<gfx::Bitmap> image,
             gfx::Point offset, Messenger reply_to);
  // The mouse of the drag started here is at \a screen: the image follows,
  // the window under it hears of the drag; \a drop ends it there.
  void move_to(gfx::Point screen, bool drop);
  // Ends the drag started here without a drop.
  void end();
  // whether a drag started here is under way
  [[nodiscard]] bool is_running() const { return drag_ != nullptr; }
  // whether \a view is the image of the drag started here
  [[nodiscard]] bool is_image(const View* view) const {
    return drag_ != nullptr && view == drag_->image;
  }

  // A drag of the application over this window (msg_drag_track); the
  // replies to a drop go to \a reply_to.
  void track(Message* track, const Messenger& reply_to);
  // An event of a drag from another application, in the content's
  // coordinates.
  void external_event(Message* message);

  // \a view leaves the window.
  void view_detached(const View* view) {
    if (view_ == view) {
      view_ = nullptr;
    }
  }

 private:
  // A drag started in this window.
  struct Drag {
    Message message;
    Messenger reply_to;
    gfx::Point offset{};      // the mouse in the image
    std::int64_t number = 0;  // tells it from one started in its place
    View* image = nullptr;    // its popup, if it has one
    Messenger over;           // the window the mouse is over
  };

  void moved(gfx::Point where, const Message& drag);
  ExternalDrop& external();

  // It is part of the window and never assigned.
  // NOLINTNEXTLINE(cppcoreguidelines-avoid-const-or-ref-data-members)
  Window& window_;
  std::unique_ptr<Drag> drag_;
  // the view a drag is over (from outside or from a window of the
  // application)
  View* view_ = nullptr;
  // the message dragged over this window, for the exit of its view
  std::optional<Message> over_;
  // a drop from another application, while the platform reports it
  std::unique_ptr<ExternalDrop> external_;
};

}  // namespace ngui::details
