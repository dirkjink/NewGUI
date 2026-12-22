/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Messages between a view and its window that applications do not see, and
// what the two use to go on after a hook of a view, the walk over children
// the translation units of View share (view.cpp, view_*.cpp) included.

#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/view.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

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

// Invalidates the layout of \a view for a caller that goes on with it: false
// if layout_invalidated() of the view or of one above it, a hook, destroyed
// the view (ADR-150), which must not be touched any more then.
[[nodiscard]] inline bool invalidate_layout_of(View& view) {
  const ViewWatch watch(&view);
  view.invalidate_layout();
  return !watch.destroyed();
}

// Gives \a view the frame \a frame that its layout items make up, and lays it
// out, also where its size stays. frame_moved(), frame_resized() and
// layout_changed() may destroy the view (ADR-150): the caller must not use it
// afterwards.
inline void place_by_items(View& view, gfx::Rect frame) {
  const ViewWatch watch(&view);
  view.move_to({frame.x0, frame.y0});
  if (watch.destroyed()) {
    return;
  }
  const gfx::Rect old_bounds = view.bounds();
  view.resize_to(frame.width(), frame.height());
  if (watch.destroyed()) {
    return;
  }
  const gfx::Rect new_bounds = view.bounds();
  // a new size lays the view out by itself
  if (new_bounds.width() == old_bounds.width() &&
      new_bounds.height() == old_bounds.height()) {
    view.relayout();
  }
}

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

// The walk over the children of a view whose hooks may change the tree
// (ADR-150): calls \a visit with each child of \a children that is
// \a pending when its turn comes, by index. A child is told apart by its
// handler token, never by its address, which a view made meanwhile may get
// again. A hook that removes the visited child or an earlier sibling moves
// the rest forward: the walk then starts over, and \a pending skips the
// children visited already. False, and the walk ends, when \a stopped is
// true after a visit: a hook took the view the children belong to out of
// its window or destroyed it, and \a children is not touched again.
template <typename Pending, typename Visit, typename Stopped>
bool visit_children(const std::vector<std::unique_ptr<View>>& children,
                    Pending pending, Visit visit, Stopped stopped) {
  std::size_t i = 0;
  while (i < children.size()) {
    View* child = children[i].get();
    if (!pending(*child)) {
      i++;
      continue;
    }
    const std::int32_t token = handler_token(*child);
    visit(child);
    if (stopped()) {
      return false;
    }
    if (i < children.size() && handler_token(*children[i]) == token) {
      i++;
    } else {
      i = 0;
    }
  }
  return true;
}

// visit_children() over the children of the moment it is called: \a visit
// is called with each of them that is still a child when its turn comes,
// once; children added meanwhile are not visited. A hook may also destroy
// the view the children belong to, which \a parent watches: the walk ends
// then, and the caller asks \a parent before it goes on with that view.
template <typename Visit>
void for_each_child_still_there(
    const details::ViewWatch& parent,
    const std::vector<std::unique_ptr<View>>& children, Visit visit) {
  if (children.empty()) {
    return;
  }
  // the tokens of the children, sorted, each with whether it was visited
  std::vector<std::pair<std::int32_t, bool>> then;
  then.reserve(children.size());
  for (const std::unique_ptr<View>& child : children) {
    then.emplace_back(handler_token(*child), false);
  }
  std::ranges::sort(then);
  const auto entry = [&then](const View& child) {
    const std::int32_t token = handler_token(child);
    const auto found = std::ranges::lower_bound(
        then, token, {}, &std::pair<std::int32_t, bool>::first);
    return found != then.end() && found->first == token ? &*found : nullptr;
  };
  (void)visit_children(
      children,
      [&entry](const View& child) {
        const auto* found = entry(child);
        return found != nullptr && !found->second;
      },
      [&entry, &visit](View* child) {
        entry(*child)->second = true;
        visit(child);
      },
      [&parent] { return parent.destroyed(); });
}

}  // namespace ngui::details
