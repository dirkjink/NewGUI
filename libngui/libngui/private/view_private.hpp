/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Messages between a view and its window that applications do not see, and
// what the two use to go on after a hook of a view.

#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/view.hpp>

#include <cstdint>

namespace ngui::details {

// Tells whether a view was destroyed, left its window or was taken out of
// its parent since the watch was made, without touching the view. For code
// that goes on after it called a hook of the view: the hook may take the
// view out of its parent and destroy it. A watch lives on the stack of the
// thread that calls the hook, the thread the view belongs to; watches end in
// the reverse order of their making.
class ViewWatch {
 public:
  explicit ViewWatch(const View* view);
  ~ViewWatch();
  ViewWatch(const ViewWatch&) = delete;
  ViewWatch& operator=(const ViewWatch&) = delete;
  ViewWatch(ViewWatch&&) = delete;
  ViewWatch& operator=(ViewWatch&&) = delete;

  // Whether the view was destroyed since: it must not be touched any more.
  [[nodiscard]] bool destroyed() const { return state_ == State::destroyed; }
  // Whether the view left its window since, also if it came back, or was
  // destroyed.
  [[nodiscard]] bool left_window() const { return state_ != State::there; }
  // Whether the view was taken out of its parent since, also if it was
  // added again, or was destroyed.
  [[nodiscard]] bool left_parent() const {
    return left_parent_ || state_ == State::destroyed;
  }

  // Called by ~View(): the watches of this thread for \a view see it
  // destroyed.
  static void view_destroyed(const View* view);
  // Called by View when it has left its window: the watches of this thread
  // for \a view see that.
  static void view_left_window(const View* view);
  // Called by View when it was taken out of its parent: the watches of this
  // thread for \a view see that.
  static void view_left_parent(const View* view);

 private:
  enum class State : std::uint8_t { there, left_window, destroyed };

  const View* view_;
  ViewWatch* previous_;
  State state_ = State::there;
  bool left_parent_ = false;
};

// Tells whether a hook took the message that a looper dispatches
// (Looper::detach_current_message()). The message belongs to the hook's
// author then, who may destroy it at once or hand it to another thread: the
// dispatch must not read it any more, and a reply is its new owner's to
// send. A message that is not the looper's current one (a call of
// dispatch_message() or message_received() from outside the loop) cannot be
// taken.
class DispatchedMessage {
 public:
  DispatchedMessage(const Looper* looper, const Message* message)
      : looper_(looper),
        message_(message),
        current_(looper != nullptr && looper->current_message() == message) {}

  // Whether a hook took the message since.
  [[nodiscard]] bool taken() const {
    return current_ && looper_->current_message() != message_;
  }

 private:
  const Looper* looper_;
  const Message* message_;
  bool current_;
};

// View::delayed_invalidate(): the view is invalidated when it arrives; the
// window takes it before the view's message_received().
inline constexpr std::uint32_t delayed_invalidate = four_char_code("_DIV");

// Invalidates the descendants of \a view: they draw anew, as when the
// surface of a group around them changed (specification 18.11).
inline void invalidate_descendants(View& view) {
  for (std::int32_t i = 0; i < view.count_children(); i++) {
    View* child = view.child_at(i);
    child->invalidate();
    invalidate_descendants(*child);
  }
}

}  // namespace ngui::details
