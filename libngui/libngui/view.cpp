/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/view.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/handler.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_context.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/property_info.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/private/tool_tip_popup.hpp>
#include <libngui/widgets/range.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/tool_tip.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui {

namespace {

// Haiku moves a centered side by half the change in whole pixels
// (int32 x / 2, rounding towards zero).
float half(float delta) { return std::trunc(delta / 2); }

// Calls \a visit with each child of \a children that is still one when its
// turn comes: \a visit may call hooks, and those may add children, remove
// them or destroy the removed ones. Children added meanwhile are not
// visited. The pointers of a copy of the list are looked up in the list
// before each visit, not followed. A hook may also destroy the view the
// children belong to, which \a parent watches: the walk ends then, and the
// caller asks \a parent before it goes on with that view.
template <typename Visit>
void for_each_child_still_there(
    const details::ViewWatch& parent,
    const std::vector<std::unique_ptr<View>>& children, Visit visit) {
  if (children.empty()) {
    return;
  }
  std::vector<View*> then;
  then.reserve(children.size());
  for (const std::unique_ptr<View>& child : children) {
    then.push_back(child.get());
  }
  for (std::size_t i = 0; i < then.size(); i++) {
    if (parent.destroyed()) {
      return;
    }
    View* const child = then[i];
    const bool there =
        (i < children.size() && children[i].get() == child) ||
        std::ranges::any_of(children,
                            [child](const std::unique_ptr<View>& other) {
                              return other.get() == child;
                            });
    if (there) {
      visit(child);
    }
  }
}

// The watch made last on this thread that has not ended; each watch knows
// the one made before it.
details::ViewWatch*& innermost_view_watch() {
  thread_local details::ViewWatch* value = nullptr;
  return value;
}

}  // namespace

details::ViewWatch::ViewWatch(const View* view)
    : view_(view), previous_(innermost_view_watch()) {
  innermost_view_watch() = this;
}

details::ViewWatch::~ViewWatch() { innermost_view_watch() = previous_; }

void details::ViewWatch::view_destroyed(const View* view) {
  for (ViewWatch* watch = innermost_view_watch(); watch != nullptr;
       watch = watch->previous_) {
    if (watch->view_ == view) {
      watch->state_ = State::destroyed;
    }
  }
}

void details::ViewWatch::view_left_window(const View* view) {
  for (ViewWatch* watch = innermost_view_watch(); watch != nullptr;
       watch = watch->previous_) {
    if (watch->view_ == view && watch->state_ == State::there) {
      watch->state_ = State::left_window;
    }
  }
}

void details::ViewWatch::view_left_parent(const View* view) {
  for (ViewWatch* watch = innermost_view_watch(); watch != nullptr;
       watch = watch->previous_) {
    if (watch->view_ == view) {
      watch->left_parent_ = true;
    }
  }
}

View::View(gfx::Rect frame, std::string_view name, ResizingMode resizing_mode,
           ViewFlags flags)
    : Handler(name),
      frame_(frame),
      resizing_mode_(resizing_mode),
      flags_(flags),
      view_color_(default_view_color) {}

View::View(std::string_view name, ViewFlags flags)
    : View({0, 0, 0, 0}, name, follow_left_top,
           flags | ViewFlag::supports_layout) {}

View::~View() {
  assert(parent_ == nullptr &&
         "View destroyed while in a parent; remove_child() it first");
  // Code that called one of its hooks learns not to touch it any more.
  details::ViewWatch::view_destroyed(this);
  // Destroyed in one of its own detach hooks, which took it out of its
  // parent first: the window forgets it and its subtree here, since detach()
  // does not go on with a view that is gone.
  if (window_ != nullptr) {
    forget_window();
  }
  // The scroll bars no longer scroll it.
  if (ver_scroller_ != nullptr) {
    ver_scroller_->set_target(static_cast<View*>(nullptr));
  }
  if (hor_scroller_ != nullptr) {
    hor_scroller_->set_target(static_cast<View*>(nullptr));
  }
  // The layout goes first: its items refer to the children.
  drop_layout();
  for (std::unique_ptr<View>& child : children_) {
    child->parent_ = nullptr;
  }
}

View* View::add_child(std::unique_ptr<View> child, View* before) {
  // NewGUI: attach_child() ends with invalidate_layout(), whose hook may
  // destroy this view or take the child out again: then neither is touched,
  // and the child is not added to the layout.
  if (child == nullptr) {
    return nullptr;
  }
  const details::ViewWatch watch(this);
  const details::ViewWatch added_watch(child.get());
  View* added = attach_child(std::move(child), before);
  if (added == nullptr || watch.destroyed() || added_watch.left_parent()) {
    return nullptr;
  }
  if (layout_) {
    (void)layout_->add_view(added);
    if (watch.destroyed() || added_watch.left_parent()) {
      return nullptr;
    }
  }
  return added;
}

layout::LayoutItem* View::add_child(std::unique_ptr<layout::LayoutItem> child) {
  if (!layout_) {
    return nullptr;
  }
  return layout_->add_item(std::move(child));
}

View* View::attach_child(std::unique_ptr<View> child, View* before) {
  if (child == nullptr) {
    return nullptr;
  }
  auto position = children_.end();
  if (before != nullptr) {
    position = std::ranges::find_if(
        children_, [before](const std::unique_ptr<View>& candidate) {
          return candidate.get() == before;
        });
    if (position == children_.end()) {
      return nullptr;
    }
  }
  View* added = child.get();
  added->parent_ = this;
  children_.insert(position, std::move(child));
  if (window_ != nullptr) {
    // NewGUI: the attach hooks of the new child and of its children may take
    // it out of this view again and destroy it, or this view with it. A
    // view that is gone is not touched, and a child that left is not added:
    // whoever took it has it, also if they added it here once more.
    const details::ViewWatch watch(this);
    const details::ViewWatch added_watch(added);
    added->attach(window_);
    if (watch.destroyed() || added_watch.left_parent()) {
      return nullptr;
    }
    damage(convert_to_parent(added->frame()));
  }
  invalidate_layout();
  return added;
}

// Invariant: every path that takes a child out of this view and leaves this
// view alive ends with the virtual invalidate_layout(), called after the
// child's parent was cleared and while the child still lives (here, or in the
// nested remove_child() of a detach hook that took it out first). It is the
// only word a widget gets of a child that a program takes out through the
// child interface: Separator, GroupBox and ScrollView clear their pointers to
// a label view or a target in their invalidate_layout() overrides, and a
// condition on that last call leaves those pointers dangling.
std::unique_ptr<View> View::remove_child(View* child) {
  const auto is_child = [child](const std::unique_ptr<View>& candidate) {
    return candidate.get() == child;
  };
  if (std::ranges::find_if(children_, is_child) == children_.end()) {
    return nullptr;
  }
  // As Haiku: detached while still a child, so that the hooks see the
  // tree whole; they may change the children, so it is looked up anew.
  // NewGUI: a child that is being detached already, because an ancestor
  // leaves the window or because the call comes from one of the child's own
  // detach hooks, is only taken out: detach() finishes with it.
  if (window_ != nullptr && child->window_ != nullptr && !child->detaching_) {
    damage(convert_to_parent(child->frame()));
    // A detach hook may also take this view out of its own parent and
    // destroy it, and the child with it: nothing is left to hand back then,
    // and this view is not touched.
    const details::ViewWatch watch(this);
    child->detach();
    if (watch.destroyed()) {
      return nullptr;
    }
  }
  const auto found = std::ranges::find_if(children_, is_child);
  if (found == children_.end()) {
    return nullptr;
  }
  std::unique_ptr<View> removed = std::move(*found);
  children_.erase(found);
  removed->parent_ = nullptr;
  details::ViewWatch::view_left_parent(removed.get());
  // Invariant: the parent is cleared before the items go. Without a parent,
  // the removal of its last item does not take the view out once more
  // (Layout::remove_item()).
  removed->remove_layout_items_from_layout();
  invalidate_layout();
  return removed;
}

std::unique_ptr<View> View::remove_self() {
  return parent_ != nullptr ? parent_->remove_child(this) : nullptr;
}

View* View::parent() const { return parent_; }

std::int32_t View::count_children() const {
  return static_cast<std::int32_t>(children_.size());
}

View* View::child_at(std::int32_t index) const {
  if (index < 0 || static_cast<std::size_t>(index) >= children_.size()) {
    return nullptr;
  }
  return children_[static_cast<std::size_t>(index)].get();
}

View* View::next_sibling() const {
  if (parent_ == nullptr) {
    return nullptr;
  }
  const std::vector<std::unique_ptr<View>>& siblings = parent_->children_;
  for (std::size_t i = 0; i + 1 < siblings.size(); i++) {
    if (siblings[i].get() == this) {
      return siblings[i + 1].get();
    }
  }
  return nullptr;
}

View* View::previous_sibling() const {
  if (parent_ == nullptr) {
    return nullptr;
  }
  const std::vector<std::unique_ptr<View>>& siblings = parent_->children_;
  for (std::size_t i = 1; i < siblings.size(); i++) {
    if (siblings[i].get() == this) {
      return siblings[i - 1].get();
    }
  }
  return nullptr;
}

View* View::find_view(std::string_view name) const {
  if (this->name() == name) {
    // const like Haiku's FindView(): the views it finds are the caller's to
    // change, as its children are.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
    return const_cast<View*>(this);
  }
  for (const std::unique_ptr<View>& child : children_) {
    if (View* found = child->find_view(name)) {
      return found;
    }
  }
  return nullptr;
}

Window* View::window() const { return window_; }

gfx::Rect View::frame() const { return frame_; }

gfx::Rect View::bounds() const {
  return {scroll_.x, scroll_.y, scroll_.x + frame_.width(),
          scroll_.y + frame_.height()};
}

void View::move_by(float dx, float dy) {
  if (shift_frame(dx, dy) && flags_.has(ViewFlag::frame_events)) {
    frame_moved({frame_.x0, frame_.y0});
  }
}

void View::move_to(gfx::Point where) {
  move_by(where.x - frame_.x0, where.y - frame_.y0);
}

bool View::shift_frame(float dx, float dy) {
  // NewGUI: a coordinate that would be no finite number keeps its value
  // (ADR-138). The frame changes by differences, so one that held NaN once
  // would never be a number again.
  if (!std::isfinite(frame_.x0 + dx) || !std::isfinite(frame_.x1 + dx)) {
    dx = 0;
  }
  if (!std::isfinite(frame_.y0 + dy) || !std::isfinite(frame_.y1 + dy)) {
    dy = 0;
  }
  if (dx == 0 && dy == 0) {
    return false;
  }
  damage(frame_);
  frame_ = {frame_.x0 + dx, frame_.y0 + dy, frame_.x1 + dx, frame_.y1 + dy};
  damage(frame_);
  // A popup's root moves its popup.
  if (is_surface_root()) {
    window_->root_frame_changed(this);
  }
  return true;
}

void View::resize_by(float dw, float dh) {
  if (grow_frame(dw, dh) && flags_.has(ViewFlag::frame_events)) {
    frame_resized(frame_.width(), frame_.height());
  }
}

void View::resize_to(float width, float height) {
  resize_by(width - frame_.width(), height - frame_.height());
}

bool View::grow_frame(float dw, float dh) {
  // NewGUI: the size stops at 0, so that a view never has a negative size
  // (ADR-007), as a window stops at its limits; Haiku inverted the frame.
  // A size that would be no finite number keeps its value (ADR-138), as a
  // position does.
  dw = std::isfinite(frame_.width() + dw) && std::isfinite(frame_.x1 + dw)
           ? std::max(frame_.width() + dw, 0.0F) - frame_.width()
           : 0;
  dh = std::isfinite(frame_.height() + dh) && std::isfinite(frame_.y1 + dh)
           ? std::max(frame_.height() + dh, 0.0F) - frame_.height()
           : 0;
  if (dw == 0 && dh == 0) {
    return false;
  }
  damage(frame_);
  frame_ = {frame_.x0, frame_.y0, frame_.x1 + dw, frame_.y1 + dh};
  // the view bitmap follows its rule (Haiku's resize_frame())
  if (view_bitmap_ != nullptr) {
    bitmap_destination_ = followed(bitmap_destination_, bitmap_follow_, dw, dh);
  }
  // A popup's root resizes its popup.
  if (is_surface_root()) {
    window_->root_frame_changed(this);
  }
  // The list covers the whole view; a new size needs a new one.
  invalidate();
  // NewGUI: the layout hooks and the children's frame hooks run below; one
  // may destroy this view, which is not touched afterwards.
  const details::ViewWatch watch(this);
  // layout the children (Haiku's _ResizeBy(): a view that supports layout
  // is laid out, in a window only; the others follow their modes)
  if (flags_.has(ViewFlag::supports_layout)) {
    if (window_ != nullptr) {
      relayout();
    }
  } else {
    // NewGUI: the frame hooks may change the children; each one still
    // there follows once, those added meanwhile were placed for the new
    // size (finding 13 of the defect analysis of 2026-12-06)
    for_each_child_still_there(watch, children_, [dw, dh](View* child) {
      child->parent_resized(dw, dh);
    });
  }
  return !watch.destroyed();
}

void View::move_and_resize_to(gfx::Rect frame) {
  // NewGUI: position and size are applied before the first frame hook
  // runs. frame_moved() may take the view out of its parent, which destroys
  // its layout items, and destroy the view: applied one after the other,
  // the size was set on a view, or through an item, that was gone.
  const details::ViewWatch watch(this);
  const View* const parent = parent_;
  const bool moved = shift_frame(frame.x0 - frame_.x0, frame.y0 - frame_.y0);
  const bool resized = grow_frame(frame.width() - frame_.width(),
                                  frame.height() - frame_.height());
  if (watch.destroyed() || !flags_.has(ViewFlag::frame_events)) {
    return;
  }
  if (moved) {
    frame_moved({frame_.x0, frame_.y0});
    // frame_resized() only for a view that is still where it was
    if (watch.destroyed() || parent_ != parent) {
      return;
    }
  }
  if (resized) {
    frame_resized(frame_.width(), frame_.height());
  }
}

void View::scroll_by(float dx, float dy) {
  scroll_to({scroll_.x + dx, scroll_.y + dy});
}

void View::scroll_to(gfx::Point where) {
  // Ported from Haiku: src/kits/interface/View.cpp (commit b1d497bb69).

  // NewGUI: a coordinate that is no finite number keeps its value (ADR-138)
  if (!std::isfinite(where.x)) {
    where.x = scroll_.x;
  }
  if (!std::isfinite(where.y)) {
    where.y = scroll_.y;
  }

  // scrolling by fractional values is not supported
  where.x = std::round(where.x);
  where.y = std::round(where.y);

  // no reason to process this further if no scroll is intended.
  if (where.x == scroll_.x && where.y == scroll_.y) {
    return;
  }

  // make sure scrolling is within valid bounds
  if (hor_scroller_ != nullptr) {
    const widgets::Range<float> limits = hor_scroller_->range();
    if (where.x < limits.min) {
      where.x = limits.min;
    } else if (where.x > limits.max) {
      where.x = limits.max;
    }
  }
  if (ver_scroller_ != nullptr) {
    const widgets::Range<float> limits = ver_scroller_->range();
    if (where.y < limits.min) {
      where.y = limits.min;
    } else if (where.y > limits.max) {
      where.y = limits.max;
    }
  }

  const float x_diff = where.x - scroll_.x;
  const float y_diff = where.y - scroll_.y;
  if (x_diff == 0 && y_diff == 0) {
    return;
  }

  // NewGUI: the view is recorded anew instead of the app_server
  // scrolling its pixels (CopyBits).
  scroll_ = where;
  invalidate();

  // then set the new values of the scrollbars
  if ((hor_scroller_ != nullptr) && x_diff != 0.0F) {
    hor_scroller_->set_value(scroll_.x);
  }
  if ((ver_scroller_ != nullptr) && y_diff != 0.0F) {
    ver_scroller_->set_value(scroll_.y);
  }
}

widgets::ScrollBar* View::scroll_bar(layout::Orientation direction) const {
  switch (direction) {
    case layout::Orientation::vertical:
      return ver_scroller_;

    case layout::Orientation::horizontal:
      return hor_scroller_;
  }

  return nullptr;
}

void View::targeted_by_scroll_view(widgets::ScrollView* /* scroll_view*/) {}

namespace {

// The indices of the entries of view_properties that property_result()
// answers: they have to follow the order of the table.
constexpr std::int32_t frame_entry = 0;
constexpr std::int32_t hidden_entry = 1;
constexpr std::int32_t name_entry = 2;
constexpr std::int32_t count_children_entry = 3;

// Ported from Haiku: src/kits/interface/View.cpp (commit b1d497bb69),
// sViewPropInfo without "Shelf" and with "Name" (specification 20.7), in the
// order of BView::MessageReceived().
const std::vector<PropertyInfoEntry> view_properties = {
    {.name = "Frame",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Its frame in its parent.",
     .extra_data = 0,
     .types = {TypeCode::rect}},
    {.name = "Hidden",
     .commands = {msg_get_property, msg_set_property},
     .specifiers = {direct_specifier},
     .usage = "Whether it is hidden.",
     .extra_data = 0,
     .types = {TypeCode::boolean}},
    {.name = "Name",
     .commands = {msg_get_property},
     .specifiers = {direct_specifier},
     .usage = "Its name.",
     .extra_data = 0,
     .types = {TypeCode::string}},
    {.name = "View",
     .commands = {msg_count_properties},
     .specifiers = {direct_specifier},
     .usage = "How many children it has.",
     .extra_data = 0,
     .types = {TypeCode::int32}},
    {.name = "View",
     .commands = {},
     .specifiers = {index_specifier, reverse_index_specifier, name_specifier},
     .usage = "A child by index or a descendant by name; leads on to its "
              "properties.",
     .extra_data = 0,
     .types = {}},
};

}  // namespace

// The value of \a match among view_properties, got into \a reply or set
// from \a message.
std::expected<void, Error> View::property_result(Message* message,
                                                 std::int32_t match,
                                                 Message& reply) {
  const bool get = message->what == msg_get_property;
  if (match == frame_entry && get) {
    return reply.add_rect("result", frame());
  }
  if (match == frame_entry) {
    const auto frame = message->find_rect("data");
    if (frame.has_value()) {
      move_and_resize_to(*frame);
    }
    return frame.has_value() ? std::expected<void, Error>()
                             : std::unexpected(frame.error());
  }
  if (match == hidden_entry && get) {
    return reply.add_bool("result", is_hidden());
  }
  if (match == hidden_entry) {
    const auto hide = message->find_bool("data");
    if (hide.has_value()) {
      if (*hide) {
        this->hide();
      } else {
        show();
      }
    }
    return hide.has_value() ? std::expected<void, Error>()
                            : std::unexpected(hide.error());
  }
  if (match == name_entry) {
    return reply.add_string("result", name());
  }
  return reply.add_int32("result", count_children());
}

// Answers a scripting request for one of view_properties; false if
// \a message asks for none of them.
bool View::reply_to_property(Message* message) {
  if (!message->has_specifiers()) {
    return false;
  }
  const auto specifier = message->get_current_specifier();
  const std::int32_t match =
      specifier.has_value()
          ? PropertyInfo(view_properties)
                .find_match(*message, specifier->index, specifier->form,
                            specifier->property)
          : -1;
  if (match < frame_entry || match > count_children_entry) {
    return false;
  }
  Message reply(msg_reply);
  // NewGUI: setting "Frame" calls the frame hooks, which may take the
  // window's current message (Looper::detach_current_message()) and destroy
  // it, or the view: the reply is then up to whoever took the message.
  const details::DispatchedMessage dispatched(window(), message);
  const std::expected<void, Error> result =
      property_result(message, match, reply);
  if (dispatched.taken()) {
    return true;
  }
  details::send_scripting_reply(*message, std::move(reply), result);
  return true;
}

// The mouse wheel scrolls with the scroll bars; to the next handler
// without them.
void View::scroll_by_wheel(Message* message) {
  widgets::ScrollBar* horizontal = scroll_bar(layout::Orientation::horizontal);
  widgets::ScrollBar* vertical = scroll_bar(layout::Orientation::vertical);
  if (horizontal == nullptr && vertical == nullptr) {
    // Pass the message to the next handler
    Handler::message_received(message);
    return;
  }

  float delta_x = 0.0F;
  float delta_y = 0.0F;

  if (horizontal != nullptr) {
    delta_x = message->get_float("be:wheel_delta_x", 0.0F);
  }

  if (vertical != nullptr) {
    delta_y = message->get_float("be:wheel_delta_y", 0.0F);
  }

  if (delta_x == 0.0F && delta_y == 0.0F) {
    return;
  }

  const auto modifiers = ModifierFlags::from_raw(
      static_cast<std::uint32_t>(message->get_int32("modifiers", 0)));
  if (modifiers.has(Modifier::control)) {
    std::swap(horizontal, vertical);
  }

  if (horizontal != nullptr && delta_x != 0.0F) {
    (void)scroll_with_mouse_wheel_delta(horizontal, delta_x);
  }

  if (vertical != nullptr && delta_y != 0.0F) {
    (void)scroll_with_mouse_wheel_delta(vertical, delta_y);
  }
}

void View::message_received(Message* message) {
  // Ported from Haiku: src/kits/interface/View.cpp (commit b1d497bb69).
  if (reply_to_property(message)) {
    return;
  }

  // the application's colors changed: drawn anew in them (Haiku's view
  // takes its UI colors anew here)
  if (message->what == msg_colors_updated) {
    invalidate();
    return;
  }
  // the look changed: the window lays out and draws anew already
  if (message->what == msg_look_changed) {
    return;
  }

  if (message->what == msg_mouse_idle) {
    std::shared_ptr<widgets::ToolTip> tip;
    if (get_tool_tip_at(message->get_point("where", {0, 0}), &tip)) {
      show_tool_tip(tip);
    } else {
      Handler::message_received(message);
    }
    return;
  }

  if (message->what != msg_mouse_wheel_changed) {
    Handler::message_received(message);
    return;
  }

  scroll_by_wheel(message);
}

bool View::scroll_with_mouse_wheel_delta(widgets::ScrollBar* scroll_bar,
                                         float delta) const {
  // Ported from Haiku: src/kits/interface/View.cpp (commit b1d497bb69).
  if (scroll_bar == nullptr || delta == 0.0F) {
    return false;
  }

  float small_step = 0.0F;
  float large_step = 0.0F;
  scroll_bar->get_steps(&small_step, &large_step);

  // pressing the shift key scrolls faster (following the pseudo-standard set
  // by other desktop environments).
  // NewGUI: the modifiers of the current message instead of modifiers()
  const Message* current =
      window() != nullptr ? window()->current_message() : nullptr;
  const auto modifiers = ModifierFlags::from_raw(static_cast<std::uint32_t>(
      current != nullptr ? current->get_int32("modifiers", 0) : 0));
  if (modifiers.has(Modifier::shift)) {
    delta *= large_step;
  } else {
    delta *= small_step * 3;
  }

  scroll_bar->set_value(scroll_bar->value() + delta);

  return true;
}

gfx::Point View::convert_to_parent(gfx::Point point) const {
  return {point.x - scroll_.x + frame_.x0, point.y - scroll_.y + frame_.y0};
}

gfx::Point View::convert_from_parent(gfx::Point point) const {
  return {point.x - frame_.x0 + scroll_.x, point.y - frame_.y0 + scroll_.y};
}

gfx::Rect View::convert_to_parent(const gfx::Rect& rect) const {
  const gfx::Point a = convert_to_parent(gfx::Point{rect.x0, rect.y0});
  const gfx::Point b = convert_to_parent(gfx::Point{rect.x1, rect.y1});
  return {a.x, a.y, b.x, b.y};
}

gfx::Rect View::convert_from_parent(const gfx::Rect& rect) const {
  const gfx::Point a = convert_from_parent(gfx::Point{rect.x0, rect.y0});
  const gfx::Point b = convert_from_parent(gfx::Point{rect.x1, rect.y1});
  return {a.x, a.y, b.x, b.y};
}

gfx::Point View::convert_to_window(gfx::Point point) const {
  // Up to the root view of its surface: the window's content area, whose
  // root is at (0, 0), or a popup, whose root's frame is on the screen.
  // NewGUI: without a window it stops at the root view too, as Haiku's
  // ConvertToScreen() did; it gave the coordinates of the root's frame.
  for (const View* view = this; view != nullptr; view = view->parent_) {
    point = view->convert_to_parent(point);
    if (view->parent_ == nullptr) {
      point = {point.x - view->frame_.x0, point.y - view->frame_.y0};
    }
  }
  return point;
}

gfx::Point View::convert_from_window(gfx::Point point) const {
  if (parent_ != nullptr) {
    point = parent_->convert_from_window(point);
  } else {
    point = {point.x + frame_.x0, point.y + frame_.y0};
  }
  return convert_from_parent(point);
}

gfx::Rect View::convert_to_window(const gfx::Rect& rect) const {
  const gfx::Point a = convert_to_window(gfx::Point{rect.x0, rect.y0});
  const gfx::Point b = convert_to_window(gfx::Point{rect.x1, rect.y1});
  return {a.x, a.y, b.x, b.y};
}

gfx::Rect View::convert_from_window(const gfx::Rect& rect) const {
  const gfx::Point a = convert_from_window(gfx::Point{rect.x0, rect.y0});
  const gfx::Point b = convert_from_window(gfx::Point{rect.x1, rect.y1});
  return {a.x, a.y, b.x, b.y};
}

gfx::Point View::convert_to_screen(gfx::Point point) const {
  const gfx::Point in_window = convert_to_window(point);
  if (window_ == nullptr) {
    return in_window;
  }
  const gfx::Point origin = window_->surface_origin(root());
  return {in_window.x + origin.x, in_window.y + origin.y};
}

gfx::Point View::convert_from_screen(gfx::Point point) const {
  if (window_ != nullptr) {
    const gfx::Point origin = window_->surface_origin(root());
    point = {point.x - origin.x, point.y - origin.y};
  }
  return convert_from_window(point);
}

gfx::Rect View::convert_to_screen(const gfx::Rect& rect) const {
  const gfx::Point a = convert_to_screen(gfx::Point{rect.x0, rect.y0});
  const gfx::Point b = convert_to_screen(gfx::Point{rect.x1, rect.y1});
  return {a.x, a.y, b.x, b.y};
}

gfx::Rect View::convert_from_screen(const gfx::Rect& rect) const {
  const gfx::Point a = convert_from_screen(gfx::Point{rect.x0, rect.y0});
  const gfx::Point b = convert_from_screen(gfx::Point{rect.x1, rect.y1});
  return {a.x, a.y, b.x, b.y};
}

ResizingMode View::resizing_mode() const { return resizing_mode_; }

void View::set_resizing_mode(ResizingMode mode) { resizing_mode_ = mode; }

ViewFlags View::flags() const { return flags_; }

void View::set_flags(ViewFlags flags) {
  if (flags.has(ViewFlag::will_draw) != flags_.has(ViewFlag::will_draw) ||
      flags.has(ViewFlag::draw_on_children) !=
          flags_.has(ViewFlag::draw_on_children)) {
    invalidate();
  }
  const bool pulse =
      flags.has(ViewFlag::pulse_needed) && !flags_.has(ViewFlag::pulse_needed);
  flags_ = flags;
  // as Haiku's: the window's pulse starts for it
  if (pulse && window_ != nullptr) {
    window_->need_pulse();
  }
}

void View::parent_resized(float dw, float dh) {
  // As Haiku's BView::_ParentResizedBy(): each side follows its rule.
  move_and_resize_to(followed(frame_, resizing_mode_, dw, dh));
}

gfx::Rect View::followed(gfx::Rect frame, ResizingMode mode, float dw,
                         float dh) {
  switch (mode.horizontal) {
    case HorizontalFollow::left:
      break;
    case HorizontalFollow::right:
      frame.x0 += dw;
      frame.x1 += dw;
      break;
    case HorizontalFollow::left_right:
      frame.x1 += dw;
      break;
    case HorizontalFollow::center:
      frame.x0 += half(dw);
      frame.x1 += half(dw);
      break;
  }
  switch (mode.vertical) {
    case VerticalFollow::top:
      break;
    case VerticalFollow::bottom:
      frame.y0 += dh;
      frame.y1 += dh;
      break;
    case VerticalFollow::top_bottom:
      frame.y1 += dh;
      break;
    case VerticalFollow::center:
      frame.y0 += half(dh);
      frame.y1 += half(dh);
      break;
  }
  return frame;
}

void View::show() {
  if (hide_level_ > 0) {
    hide_level_--;
    damage(frame_);
    if (hide_level_ == 0) {
      invalidate_parent_layout();
    }
  }
}

void View::hide() {
  hide_level_++;
  damage(frame_);
  if (hide_level_ == 1) {
    invalidate_parent_layout();
  }
}

bool View::is_hidden() const {
  for (const View* view = this; view != nullptr; view = view->parent_) {
    if (view->hide_level_ > 0) {
      return true;
    }
  }
  return false;
}

bool View::is_printing() const {
  return window_ != nullptr && window_->printing_;
}

void View::draw(look::DrawContext& /*unused*/) {}

void View::draw_after_children(look::DrawContext& /*unused*/) {}

void View::invalidate() {
  list_.reset();
  list_after_children_.reset();
  damage(frame_);
}

void View::damage(const gfx::Rect& rect) {
  // \a rect is in the parent's coordinates; the window collects the
  // areas of the next frame in those of the view's surface.
  if (window_ == nullptr) {
    return;
  }
  if (parent_ != nullptr) {
    window_->add_dirty(root(), parent_->convert_to_window(rect));
  } else {
    // the root: its frame is the surface, from its origin
    window_->add_dirty(this, {rect.x0 - frame_.x0, rect.y0 - frame_.y0,
                              rect.x1 - frame_.x0, rect.y1 - frame_.y0});
  }
}

const View* View::root() const {
  const View* view = this;
  while (view->parent_ != nullptr) {
    view = view->parent_;
  }
  return view;
}

bool View::is_surface_root() const {
  // The root of the window's content area or of one of its popups.
  return parent_ == nullptr && window_ != nullptr;
}

bool View::is_valid() const { return list_ != nullptr; }

namespace {

// The font of \a role (be_plain_font, be_bold_font, be_fixed_font).
text::Font role_font(text::FontRole role) {
  switch (role) {
    case text::FontRole::bold:
      return text::Font::bold();
    case text::FontRole::fixed:
      return text::Font::fixed();
    default:
      return text::Font::plain();
  }
}

}  // namespace

void View::set_font(const text::Font& font, text::FontModeFlags mode) {
  // Haiku's SetFont(): the parts \a mode names; NewGUI's fonts have the
  // family and style, the face, the size, the spacing and false bold
  text::Font changed = font_.value_or(role_font(font_role_));
  if (mode.has(text::FontMode::family_and_style)) {
    std::string family;
    std::string style;
    family = font.family();
    style = font.style();
    (void)changed.set_family_and_style(family, style);
  }
  if (mode.has(text::FontMode::face)) {
    (void)changed.set_face(font.face());
  }
  if (mode.has(text::FontMode::size)) {
    changed.set_size(font.size());
  }
  if (mode.has(text::FontMode::spacing)) {
    changed.set_spacing(font.spacing());
  }
  if (mode.has(text::FontMode::false_bold_width)) {
    changed.set_false_bold_width(font.false_bold_width());
  }
  if (font_.has_value() && *font_ == changed) {
    return;
  }
  font_ = std::move(changed);
  invalidate();
  // the text's size changes the view's (Haiku relayouts on the next
  // frame too); a view whose sizes were never asked for through the
  // layout drops what it measured all the same. NewGUI: the last step,
  // since layout_invalidated() is a hook that may take the view out of its
  // parent and destroy it; nothing here touches the view afterwards.
  if (min_max_valid_) {
    invalidate_layout();
  } else {
    layout_invalidated(false);
  }
}

const text::Font* View::own_font() const {
  return font_.has_value() ? &*font_ : nullptr;
}

void View::set_font_role(text::FontRole role) { font_role_ = role; }

text::FontRole View::font_role() const { return font_role_; }

text::Font View::font() const { return font_.value_or(role_font(font_role_)); }

void View::set_font_size(float size) {
  text::Font font;
  font.set_size(size);
  set_font(font, text::FontMode::size);
}

text::FontHeight View::font_height() const {
  // without a font of its own its font role, as the look measures
  const text::TextSystem& text = text::TextSystem::get_default();
  return font_.has_value() ? text.height(font_->spec())
                           : text.height(font_role_);
}

float View::string_width(std::string_view string) const {
  const text::TextSystem& text = text::TextSystem::get_default();
  return font_.has_value() ? text.string_width(string, font_->spec())
                           : text.string_width(string, font_role_);
}

void View::set_view_color(std::optional<gfx::Color> color) {
  if (color.has_value()) {
    // Only a color enters (ADR-138): its components are clamped, and one
    // that is not a number, which has no nearest value, keeps the old color.
    color = color->normalized();
    if (!color.has_value()) {
      return;
    }
  }
  if (color != view_color_ || view_ui_color_.has_value()) {
    invalidate();
  }
  view_color_ = color;
  view_ui_color_.reset();
  // The tint belongs to the UI color: without one, view_color_role() reports
  // no tint instead of the one of a UI color set earlier.
  view_ui_tint_ = look::no_tint;
  colors_set_ = true;
}

std::optional<gfx::Color> View::view_color() const {
  if (view_ui_color_.has_value()) {
    // in the colors of the frame being drawn, on the surface of its group
    return look::tint_color(palette().get(*view_ui_color_), view_ui_tint_);
  }
  return view_color_;
}

void View::set_view_color(look::ColorRole which, float tint) {
  if (std::isnan(tint)) {
    // no tint: the old color stays (ADR-138)
    return;
  }
  if (view_ui_color_ != which || view_ui_tint_ != tint) {
    invalidate();
  }
  view_ui_color_ = which;
  view_ui_tint_ = tint;
  view_color_.reset();
  colors_set_ = true;
}

std::optional<look::ColorRole> View::view_color_role(float* tint) const {
  if (tint != nullptr) {
    *tint = view_ui_tint_;
  }
  return view_ui_color_;
}

void View::adopt_parent_colors() { adopt_view_colors(parent()); }

void View::adopt_view_colors(const View* view) {
  if (view == nullptr) {
    return;
  }
  float tint = look::no_tint;
  if (const std::optional<look::ColorRole> which =
          view->view_color_role(&tint)) {
    set_view_color(*which, tint);
  } else {
    set_view_color(view->view_color());
  }
}

bool View::has_default_colors() const { return !colors_set_; }

bool View::has_system_colors() const {
  return view_ui_color_ == look::ColorRole::panel_background &&
         view_ui_tint_ == look::no_tint;
}

gfx::Point View::left_top() const {
  const gfx::Rect bounds = this->bounds();
  return {bounds.x0, bounds.y0};
}

void View::set_view_bitmap(const gfx::Bitmap& bitmap, gfx::Rect source,
                           gfx::Rect destination, ResizingMode follow,
                           ViewBitmapTiling tiling) {
  view_bitmap_ = std::make_shared<const gfx::Bitmap>(bitmap);
  bitmap_source_ = source;
  bitmap_destination_ = destination;
  bitmap_follow_ = follow;
  bitmap_tiling_ = tiling;
  invalidate();
}

void View::set_view_bitmap(const gfx::Bitmap& bitmap, ResizingMode follow,
                           ViewBitmapTiling tiling) {
  const gfx::Rect bounds = bitmap.bounds();
  const gfx::Rect at = this->bounds();
  set_view_bitmap(
      bitmap, bounds,
      {at.x0, at.y0, at.x0 + bounds.width(), at.y0 + bounds.height()}, follow,
      tiling);
}

void View::clear_view_bitmap() {
  if (view_bitmap_ == nullptr) {
    return;
  }
  view_bitmap_.reset();
  invalidate();
}

void View::draw_view_bitmap(gfx::Canvas& canvas) const {
  // Haiku's app_server (View::draw()): the destination moved to the
  // view's left or top edge, then repeated across it
  gfx::Rect tile = bitmap_destination_;
  const float width = tile.width();
  const float height = tile.height();
  if (view_bitmap_ == nullptr || width <= 0 || height <= 0 ||
      bitmap_source_.width() <= 0 || bitmap_source_.height() <= 0) {
    return;
  }
  const gfx::Rect bounds = this->bounds();
  const bool across_x = bitmap_tiling_ == ViewBitmapTiling::horizontal ||
                        bitmap_tiling_ == ViewBitmapTiling::both;
  const bool across_y = bitmap_tiling_ == ViewBitmapTiling::vertical ||
                        bitmap_tiling_ == ViewBitmapTiling::both;
  // the first tile at the left or top edge: tile.x0 <= bounds.x0 < tile.x1
  if (across_x) {
    const float steps = std::floor((bounds.x0 - tile.x0) / width);
    tile = {tile.x0 + (steps * width), tile.y0, tile.x1 + (steps * width),
            tile.y1};
  }
  if (across_y) {
    const float steps = std::floor((bounds.y0 - tile.y0) / height);
    tile = {tile.x0, tile.y0 + (steps * height), tile.x1,
            tile.y1 + (steps * height)};
  }
  constexpr int max_tiles = 65536;
  int tiles = 0;
  canvas.save();
  canvas.clip_rect(bounds);
  for (float y = tile.y0; tiles < max_tiles; y += height) {
    for (float x = tile.x0; tiles < max_tiles; x += width) {
      canvas.draw_image(view_bitmap_->image(), bitmap_source_,
                        {x, y, x + width, y + height});
      tiles++;
      if (!across_x || x + width >= bounds.x1) {
        break;
      }
    }
    if (!across_y || y + height >= bounds.y1) {
      break;
    }
  }
  canvas.restore();
}

gfx::DisplayListRef View::record_own(const DrawEnvironment& environment) {
  gfx::Canvas canvas(bounds());
  if (view_ui_color_.has_value()) {
    canvas.fill_rect(bounds(),
                     gfx::Paint{.color = look::tint_color(
                                    environment.palette.get(*view_ui_color_),
                                    view_ui_tint_)});
  } else if (view_color_.has_value()) {
    canvas.fill_rect(bounds(), gfx::Paint{.color = *view_color_});
  }
  // Haiku's view bitmap: over the background, under draw()
  draw_view_bitmap(canvas);
  if (flags_.has(ViewFlag::will_draw)) {
    look::DrawContext context{.canvas = canvas,
                              .caps = environment.caps,
                              .palette = environment.palette,
                              .text = environment.text,
                              .scale = environment.scale,
                              .font = font_.has_value() ? &*font_ : nullptr,
                              .materials = environment.materials};
    draw(context);
  }
  return canvas.finish();
}

std::optional<gfx::Color> View::child_surface(
    const View& /* child*/, const look::Palette& /* palette*/) const {
  return std::nullopt;
}

look::Palette View::palette() const {
  if (parent_ == nullptr) {
    return window() != nullptr ? window()->frame_palette()
                               : look::Palette::current();
  }
  look::Palette palette = parent_->palette();
  if (const std::optional<gfx::Color> surface =
          parent_->child_surface(*this, palette)) {
    palette.set(look::ColorRole::panel_background, *surface);
  }
  return palette;
}

gfx::DisplayListRef View::record_children_over(
    const DrawEnvironment& environment) {
  gfx::Canvas canvas(bounds());
  look::DrawContext context{.canvas = canvas,
                            .caps = environment.caps,
                            .palette = environment.palette,
                            .text = environment.text,
                            .scale = environment.scale,
                            .font = font_.has_value() ? &*font_ : nullptr,
                            .materials = environment.materials};
  draw_after_children(context);
  return canvas.finish();
}

std::expected<gfx::Bitmap, Error> View::snapshot(
    const SnapshotOptions& options) {
  if (window() == nullptr) {
    return failure(ErrorCode::invalid_argument, "the view has no window");
  }
  return window()->take_snapshot(options, this);
}

std::expected<gfx::DisplayListRef, Error> View::record(
    const SnapshotOptions& options) {
  if (window() == nullptr) {
    return failure(ErrorCode::invalid_argument, "the view has no window");
  }
  return window()->record_for_export(options, this);
}

void View::drag_message(const Message& message, gfx::Rect drag_rect,
                        Handler* reply_to) {
  Window* window = this->window();
  if (window == nullptr) {
    return;
  }
  // NewGUI: the part of the view itself under the mouse, at scale 1
  std::unique_ptr<gfx::Bitmap> image;
  SnapshotOptions options;
  options.area = drag_rect;
  options.scale = 1;
  if (auto shot = snapshot(options); shot.has_value()) {
    image = std::make_unique<gfx::Bitmap>(std::move(*shot));
  }
  const gfx::Point corner = convert_to_screen({drag_rect.x0, drag_rect.y0});
  const gfx::Point mouse = window->last_mouse_.value_or(corner);
  drag_message(message, std::move(image),
               {mouse.x - corner.x, mouse.y - corner.y}, reply_to);
}

void View::drag_message(const Message& message,
                        std::unique_ptr<gfx::Bitmap> image, gfx::Point offset,
                        Handler* reply_to) {
  Window* window = this->window();
  if (window == nullptr) {
    return;
  }
  Handler* replies = reply_to != nullptr ? reply_to : this;
  window->start_drag(message, std::move(image), offset,
                     Messenger(replies, window));
}

gfx::DisplayListRef View::record_tree(const DrawEnvironment& environment) {
  // NewGUI: draw() and draw_after_children() are hooks. One may add or
  // remove siblings, or take its own view out of its parent and destroy
  // it: a view that is gone is not touched afterwards, and the list
  // recorded so far is what the caller gets.
  const details::ViewWatch watch(this);
  // A view that a hook took out of its parent or its window and that lives
  // on is not part of this walk any more: its children are not drawn, and it
  // gets no draw_after_children().
  const auto taken_out = [&watch] {
    return watch.left_parent() || watch.left_window();
  };
  if (list_ == nullptr) {
    gfx::DisplayListRef own = record_own(environment);
    if (watch.destroyed()) {
      return own;
    }
    list_ = std::move(own);
    if (taken_out()) {
      return list_;
    }
  }
  if (children_.empty() && !flags_.has(ViewFlag::draw_on_children)) {
    return list_;
  }

  // Put together for every frame; only references are copied (11.4).
  const gfx::Rect bounds = this->bounds();
  gfx::Canvas canvas(bounds);
  canvas.draw_list(list_, {0, 0});
  // each child that is still one when its turn comes; those added
  // meanwhile are drawn with the next frame, which adding them asks for
  for_each_child_still_there(watch, children_, [&](View* child) {
    if (child->hide_level_ > 0 || taken_out()) {
      return;
    }
    const gfx::Rect frame = child->frame();
    const gfx::Rect child_bounds = child->bounds();
    // a group's child on its surface (18.11)
    const std::optional<gfx::Color> surface =
        child_surface(*child, environment.palette);
    const details::ViewWatch child_watch(child);
    gfx::DisplayListRef list;
    if (surface.has_value()) {
      look::Palette inside = environment.palette;
      inside.set(look::ColorRole::panel_background, *surface);
      list = child->record_tree({.caps = environment.caps,
                                 .palette = inside,
                                 .text = environment.text,
                                 .scale = environment.scale,
                                 .materials = environment.materials});
    } else {
      list = child->record_tree(environment);
    }
    // a child that left while it was drawn is not part of the frame
    if (child_watch.destroyed() || child->parent_ != this) {
      return;
    }
    canvas.save();
    canvas.clip_rect(frame);
    canvas.draw_list(list,
                     {frame.x0 - child_bounds.x0, frame.y0 - child_bounds.y0});
    canvas.restore();
  });
  if (watch.destroyed() || taken_out()) {
    return canvas.finish();
  }
  if (flags_.has(ViewFlag::draw_on_children)) {
    if (list_after_children_ == nullptr) {
      gfx::DisplayListRef over = record_children_over(environment);
      if (watch.destroyed()) {
        return canvas.finish();
      }
      list_after_children_ = std::move(over);
    }
    canvas.draw_list(list_after_children_, {0, 0});
  }
  return canvas.finish();
}

void View::make_focus(bool focus) {
  // As Haiku's BView::MakeFocus().
  if (window_ == nullptr) {
    return;
  }

  View* focus_view = window_->current_focus();
  if (focus) {
    // Unfocus a previous focus view
    if (focus_view != nullptr && focus_view != this) {
      // NewGUI: its make_focus(false) is a hook, which may take this view
      // out of the window: then it does not get the focus
      const details::ViewWatch watch(this);
      focus_view->make_focus(false);
      if (watch.left_window()) {
        return;
      }
    }

    // if we want to make this view the current focus view
    window_->set_focus(this);
  } else {
    // we want to unfocus this view, but only if it actually has focus
    if (focus_view == this) {
      window_->set_focus(nullptr);
    }
  }
}

const look::ControlLook& View::look() const {
  if (window_ != nullptr) {
    return window_->look();
  }

  // Outside a window the reference stays valid until the next call on this
  // thread, even if the current look is replaced meanwhile.
  static thread_local std::shared_ptr<const look::ControlLook> current;
  current = look::LookRegistry::default_look();
  return *current;
}

bool View::is_focus() const {
  return window_ != nullptr && window_->current_focus() == this;
}

void View::set_mouse_event_mask(EventMaskFlags mask) {
  if (window_ == nullptr) {
    return;
  }
  if (mask.has(EventMask::pointer)) {
    window_->set_mouse_capture(this);
  }
  if (mask.has(EventMask::keyboard)) {
    window_->set_key_capture(this);
  }
}

void View::set_event_mask(EventMaskFlags mask) {
  event_mask_ = mask;
  if (window_ != nullptr) {
    window_->set_event_mask(this, mask);
  }
}

EventMaskFlags View::event_mask() const { return event_mask_; }

MouseState View::mouse() const {
  MouseState state{.location = {0, 0}, .buttons = 0};
  if (window_ != nullptr) {
    if (window_->last_mouse_.has_value()) {
      state.location = convert_from_screen(*window_->last_mouse_);
    }
    state.buttons = window_->buttons_;
  }
  return state;
}

void View::delayed_invalidate(Clock::Time delay) {
  if (window_ == nullptr) {
    return;
  }
  // the window takes it before the view's message_received(), as Haiku's
  // app_server does it
  (void)MessageRunner::start_sending(
      Messenger(this), Message(details::delayed_invalidate), delay, 1);
}

void View::begin_rect_tracking(gfx::Rect start_rect, RectTracking style) {
  if (window_ != nullptr) {
    window_->begin_rect_tracking(convert_to_window(start_rect), style);
  }
}

void View::end_rect_tracking() {
  if (window_ != nullptr) {
    window_->end_rect_tracking();
  }
}

void View::attached_to_window() {}

void View::all_attached() {}

void View::detached_from_window() {}

void View::all_detached() {}

void View::mouse_down(gfx::Point /*unused*/) {}

void View::mouse_up(gfx::Point /*unused*/) {}

void View::mouse_moved(gfx::Point /*unused*/, MouseTransit /*unused*/,
                       const Message* /*unused*/) {}

void View::key_down(std::string_view /*unused*/) {
  // As Haiku's: a view that does not use the key lets Tab move the focus.
  if (window_ != nullptr) {
    window_->keyboard_navigation();
  }
}

void View::key_up(std::string_view /*unused*/) {}

bool View::context_menu_requested(gfx::Point /*unused*/) { return false; }

void View::window_activated(bool /*unused*/) {}

void View::pulse() {}

void View::frame_moved(gfx::Point /*unused*/) {}

void View::frame_resized(float /*unused*/, float /*unused*/) {}

void View::attach(Window* window) {
  // As Haiku: attached_to_window() before the children, all_attached()
  // after them.
  window_ = window;
  window->add_handler(this);
  // As in Haiku, the next handler of a view is its parent.
  if (parent_ != nullptr) {
    set_next_handler(parent_);
  }
  // NewGUI: attached_to_window() may take the view out of the window again,
  // and destroy it. The attach ends then: the window must not keep a view
  // that left it as a listener, and a view that is gone is not touched.
  const details::ViewWatch watch(this);
  attached_to_window();
  if (watch.left_window()) {
    return;
  }
  if (flags_.has(ViewFlag::pulse_needed)) {
    window->need_pulse();
  }
  if (!event_mask_.is_empty()) {
    window->set_event_mask(this, event_mask_);
  }
  // Children added in attached_to_window() are attached already (Haiku's
  // fAttached); by index, since a hook may change the children. NewGUI: a
  // hook that removes its view or an earlier sibling moves the rest
  // forward; the walk then starts over, past the children attached
  // already, as the one of detach() does. Every child of an attached view
  // is attached that way, so that the window hears when it leaves.
  std::size_t i = 0;
  while (i < children_.size()) {
    View* child = children_[i].get();
    if (child->window_ != nullptr) {
      i++;
      continue;
    }
    child->attach(window);
    // a child's hook took this view out of the window
    if (watch.left_window()) {
      return;
    }
    if (i < children_.size() && children_[i].get() == child) {
      i++;
    } else {
      i = 0;
    }
  }
  all_attached();
}

void View::detach() {
  // NewGUI: the detach hooks may take the view out of its parent
  // (remove_self()), which does not detach it a second time, and destroy
  // it, which makes the window forget it (~View()): a view that is gone is
  // not touched afterwards.
  const details::ViewWatch watch(this);
  detaching_ = true;
  detached_from_window();
  if (watch.destroyed()) {
    return;
  }
  // by index, since a hook may change the children; one removed in a hook
  // is detached already. NewGUI: a hook that removes an earlier sibling
  // moves the rest forward; the walk then starts over, past the children
  // detached already (finding 12 of the defect analysis of 2026-12-06).
  std::size_t i = 0;
  while (i < children_.size()) {
    View* child = children_[i].get();
    if (child->window_ == nullptr || child->detaching_) {
      i++;
      continue;
    }
    child->detach();
    // a child's hook destroyed this view
    if (watch.destroyed()) {
      return;
    }
    if (i < children_.size() && children_[i].get() == child) {
      i++;
    } else {
      i = 0;
    }
  }
  all_detached();
  if (watch.destroyed()) {
    return;
  }
  details::ViewWatch::view_left_window(this);
  window_->view_detached(this);
  (void)window_->remove_handler(this);
  window_ = nullptr;
  detaching_ = false;
}

void View::forget_window() {
  for (const std::unique_ptr<View>& child : children_) {
    if (child->window_ != nullptr) {
      child->forget_window();
    }
  }
  details::ViewWatch::view_left_window(this);
  window_->view_detached(this);
  (void)window_->remove_handler(this);
  window_ = nullptr;
  detaching_ = false;
}

void View::set_view_cursor(const Cursor& cursor) {
  if (!cursor.init_check().has_value()) {
    return;
  }
  if (cursor_ != nullptr && *cursor_ == cursor) {
    return;
  }
  cursor_ = std::make_unique<Cursor>(cursor);
  // shown at once if the mouse is over this view (Haiku's
  // AS_SET_VIEW_CURSOR)
  if (window_ != nullptr) {
    window_->view_cursor_changed(this);
  }
}

void View::clear_view_cursor() {
  if (cursor_ == nullptr) {
    return;
  }
  cursor_.reset();
  if (window_ != nullptr) {
    window_->view_cursor_changed(this);
  }
}

const Cursor* View::view_cursor() const { return cursor_.get(); }

// Ported from Haiku: src/kits/interface/View.cpp (commit b1d497bb69), the
// tool tip members: set_tool_tip(), tool_tip(), and show_tool_tip(),
// hide_tool_tip() and get_tool_tip_at() after the accessibility and record
// and replay members, which are NewGUI's own.

void View::set_tool_tip(std::string_view text) {
  if (text.empty()) {
    set_tool_tip(std::shared_ptr<widgets::ToolTip>());
    return;
  }

  if (auto* text_tip = dynamic_cast<widgets::TextToolTip*>(tool_tip_.get())) {
    text_tip->set_text(text);
  } else {
    set_tool_tip(std::make_shared<widgets::TextToolTip>(text));
  }
}

void View::set_tool_tip(std::shared_ptr<widgets::ToolTip> tip) {
  if (tool_tip_ == tip) {
    return;
  }
  if (tip == nullptr) {
    hide_tool_tip();
  }

  tool_tip_ = std::move(tip);
}

std::shared_ptr<widgets::ToolTip> View::tool_tip() const { return tool_tip_; }

void View::get_accessible_info(accessibility::AccessibleInfo* info) const {
  if (info == nullptr) {
    return;
  }
  info->name = accessible_name_;
  info->description = accessible_description_;
  info->live = live_region_;
  if (info->description.empty()) {
    if (const auto* tip =
            dynamic_cast<const widgets::TextToolTip*>(tool_tip_.get())) {
      info->description = tip->text();
    }
  }
  if (flags().has(ViewFlag::navigable)) {
    info->states |= accessibility::AccessibleState::focusable;
    info->actions |= accessibility::AccessibleAction::focus;
  }
}

std::expected<void, Error> View::perform_accessible_action(
    accessibility::AccessibleAction action, const Message& /* data*/) {
  if (action == accessibility::AccessibleAction::focus &&
      flags().has(ViewFlag::navigable)) {
    make_focus(true);
    return {};
  }
  return failure(ErrorCode::not_supported,
                 "the view does not take this action");
}

void View::get_accessible_items(
    std::vector<accessibility::AccessibleItem>* /* items*/) const {}

std::expected<void, Error> View::perform_accessible_item_action(
    std::int32_t /* index*/, accessibility::AccessibleAction /* action*/,
    const Message& /* data*/) {
  return failure(ErrorCode::not_supported, "the view has no items");
}

void View::set_live_region(accessibility::AccessibleLive live) {
  live_region_ = live;
}

accessibility::AccessibleLive View::live_region() const { return live_region_; }

void View::set_accessible_name(std::string_view name) {
  accessible_name_ = name;
}

const std::string& View::accessible_name() const { return accessible_name_; }

void View::set_accessible_description(std::string_view description) {
  accessible_description_ = description;
}

const std::string& View::accessible_description() const {
  return accessible_description_;
}

void View::set_input_private(bool is_private) { input_private_ = is_private; }

bool View::is_input_private() const { return input_private_; }

void View::show_tool_tip(std::shared_ptr<widgets::ToolTip> tip) {
  if (tip == nullptr || window_ == nullptr) {
    return;
  }

  // NewGUI: where the window saw the mouse last (Haiku's GetMouse())
  const gfx::Point where =
      window_->last_mouse_.value_or(convert_to_screen(gfx::Point{0, 0}));
  widgets::ToolTipManager::show_tip(std::move(tip), where, this);
}

void View::hide_tool_tip() {
  // NewGUI: only the tip shown for this view, also one of get_tool_tip_at()
  // (Haiku hides whichever tip shows and notes that as open)
  if (window_ != nullptr && window_->tool_tip_ != nullptr &&
      window_->tool_tip_->owner() == this) {
    window_->tool_tip_->hide();
  }
}

bool View::get_tool_tip_at(gfx::Point /* point*/,
                           std::shared_ptr<widgets::ToolTip>* tip) {
  // A programming error: asserted and ignored (ADR-138).
  assert(tip != nullptr && "View::get_tool_tip_at(): tip is nullptr");
  if (tip == nullptr) {
    return false;
  }
  *tip = tool_tip_;
  return tool_tip_ != nullptr;
}

// Ported from Haiku: src/kits/interface/View.cpp (commit b1d497bb69), the
// layout part, from set_layout() to drop_layout(). NewGUI: the view owns its
// layout (unique_ptr); the layout data are members instead of a
// BView::LayoutData; a top-level view tells its window to lay out before the
// next frame instead of posting B_LAYOUT_WINDOW.

layout::Layout* View::set_layout(std::unique_ptr<layout::Layout> layout) {
  flags_ |= ViewFlag::supports_layout;

  // unset and delete the old layout
  drop_layout();

  layout_ = std::move(layout);

  if (layout_) {
    layout_->set_owner(this);

    // add all children
    for (const std::unique_ptr<View>& child : children_) {
      (void)layout_->add_view(child.get());
    }
  }

  // NewGUI: the last step; layout_invalidated() is a hook, which may destroy
  // this view, and then nothing is touched afterwards.
  const details::ViewWatch watch(this);
  invalidate_layout();
  if (watch.destroyed()) {
    return nullptr;
  }
  return layout_.get();
}

layout::Layout* View::get_layout() const { return layout_.get(); }

gfx::Size View::min_size() {
  float width = 0.0F;
  float height = 0.0F;
  get_preferred_size(&width, &height);

  return layout::LayoutUtils::compose_size(
      min_size_, (layout_ ? layout_->min_size() : gfx::Size{width, height}));
}

gfx::Size View::max_size() {
  return layout::LayoutUtils::compose_size(
      max_size_,
      (layout_ ? layout_->max_size()
               : gfx::Size{layout::size_unlimited, layout::size_unlimited}));
}

gfx::Size View::preferred_size() {
  float width = 0.0F;
  float height = 0.0F;
  get_preferred_size(&width, &height);

  return layout::LayoutUtils::compose_size(
      preferred_size_,
      (layout_ ? layout_->preferred_size() : gfx::Size{width, height}));
}

layout::Alignment View::layout_alignment() {
  return layout::LayoutUtils::compose_alignment(
      alignment_,
      (layout_ ? layout_->alignment()
               : layout::Alignment{
                     .horizontal = layout::HorizontalAlignment::center,
                     .vertical = layout::VerticalAlignment::middle}));
}

void View::get_preferred_size(float* width, float* height) {
  if (width != nullptr) {
    *width = bounds().width();
  }
  if (height != nullptr) {
    *height = bounds().height();
  }
}

void View::resize_to_preferred() {
  // NewGUI: a view with a layout takes the layout's preferred size within
  // its limits, as Window::resize_to_preferred() (API consistency analysis
  // 2026-12-16T15-02-14, finding 65); Haiku took get_preferred_size(), the
  // current bounds, so nothing changed
  if (layout_ != nullptr) {
    const gfx::Size preferred = preferred_size();
    const gfx::Size min = min_size();
    const gfx::Size max = max_size();
    resize_to(std::max(std::min(preferred.w, max.w), min.w),
              std::max(std::min(preferred.h, max.h), min.h));
    return;
  }

  float width = 0.0F;
  float height = 0.0F;
  get_preferred_size(&width, &height);

  resize_to(width, height);
}

// NewGUI: the explicit values lay out anew only when they change (ADR-140)
void View::set_explicit_min_size(gfx::Size size) {
  if (std::exchange(min_size_, size) != size) {
    invalidate_layout();
  }
}

void View::set_explicit_max_size(gfx::Size size) {
  if (std::exchange(max_size_, size) != size) {
    invalidate_layout();
  }
}

void View::set_explicit_preferred_size(gfx::Size size) {
  if (std::exchange(preferred_size_, size) != size) {
    invalidate_layout();
  }
}

void View::set_explicit_size(gfx::Size size) {
  if (min_size_ == size && max_size_ == size && preferred_size_ == size) {
    return;
  }
  min_size_ = size;
  max_size_ = size;
  preferred_size_ = size;
  invalidate_layout();
}

void View::set_explicit_alignment(layout::Alignment alignment) {
  if (std::exchange(alignment_, alignment) != alignment) {
    invalidate_layout();
  }
}

gfx::Size View::explicit_min_size() const { return min_size_; }

gfx::Size View::explicit_max_size() const { return max_size_; }

gfx::Size View::explicit_preferred_size() const { return preferred_size_; }

layout::Alignment View::explicit_alignment() const { return alignment_; }

bool View::has_height_for_width() {
  return layout_ ? layout_->has_height_for_width() : false;
}

void View::get_height_for_width(float width, float* min, float* max,
                                float* preferred) {
  if (layout_) {
    layout_->get_height_for_width(width, min, max, preferred);
  }
}

void View::invalidate_layout(bool descendants) {
  if (!min_max_valid_ || layout_in_progress_ ||
      layout_invalidation_disabled_ > 0) {
    return;
  }

  layout_valid_ = false;
  min_max_valid_ = false;
  // NewGUI: layout_invalidated() is a hook. It may change the siblings or
  // destroy its view: each child still there when its turn comes hears the
  // invalidation once, those added meanwhile are new and laid out with the
  // next pass anyway, and a view that is gone is not touched afterwards.
  const details::ViewWatch watch(this);
  layout_invalidated(descendants);
  if (watch.destroyed()) {
    return;
  }

  if (descendants) {
    for_each_child_still_there(watch, children_, [descendants](View* child) {
      child->invalidate_layout(descendants);
    });
    if (watch.destroyed()) {
      return;
    }
  }

  if (layout_) {
    layout_->invalidate_layout(descendants);
  } else {
    invalidate_parent_layout();
  }
  if (watch.destroyed()) {
    return;
  }

  if (parent_ == nullptr && window_ != nullptr) {
    window_->layout_invalidated();
  }
}

void View::enable_layout_invalidation() {
  if (layout_invalidation_disabled_ > 0) {
    layout_invalidation_disabled_--;
  }
}

void View::disable_layout_invalidation() { layout_invalidation_disabled_++; }

bool View::is_layout_invalidation_disabled() const {
  return layout_invalidation_disabled_ > 0;
}

bool View::is_layout_valid() const { return layout_valid_; }

void View::reset_layout_invalidation() { min_max_valid_ = true; }

layout::LayoutContext* View::layout_context() const { return layout_context_; }

void View::layout(bool force) {
  layout::LayoutContext context;
  layout_tree(force, &context);
}

void View::relayout() {
  if (layout_valid_ && !layout_in_progress_) {
    needs_relayout_ = true;
    if (layout_) {
      layout_->require_layout();
    }

    // layout() is recursive, that is if the parent view is currently laid
    // out, we don't call layout() on this view, but wait for the parent's
    // layout() to do that for us.
    if ((parent_ == nullptr) || !parent_->layout_in_progress_) {
      layout(false);
    }
  }
}

void View::layout_invalidated(bool /* descendants*/) {}

void View::do_layout() {
  if (layout_) {
    layout_->layout_within_context(false, layout_context());
  }
}

void View::layout_changed() {}

void View::layout_tree(bool force, layout::LayoutContext* context) {
  if (needs_relayout_ || !layout_valid_ || force) {
    layout_valid_ = false;

    if (layout_in_progress_) {
      return;
    }

    layout::LayoutContext* old_context = layout_context_;
    layout_context_ = context;

    // NewGUI: do_layout() and layout_changed() are hooks, and the layout
    // calls the frame hooks of the views it places. One may take this view
    // out of its parent and destroy it: it is not touched afterwards. A
    // view that was taken out and lives on, alone or with the subtree it is
    // in, gets no further hook of this pass, nor do its children: what the
    // pass set in it for its time is put back, and its layout stays
    // invalid, so that the next pass it is part of lays it out.
    const details::ViewWatch watch(this);
    const auto taken_out = [&watch] {
      return watch.left_parent() || watch.left_window();
    };
    layout_in_progress_ = true;
    do_layout();
    if (watch.destroyed()) {
      return;
    }
    layout_in_progress_ = false;
    if (taken_out()) {
      layout_valid_ = false;
      layout_context_ = old_context;
      return;
    }

    layout_valid_ = true;
    min_max_valid_ = true;
    needs_relayout_ = false;

    // layout children. NewGUI: their layout hooks may change the
    // children; each one still there is laid out once, those added
    // meanwhile with the next layout, which adding them asks for
    // (ViewTest.ALayoutHookMayChangeTheSiblingsThatFollow)
    for_each_child_still_there(watch, children_,
                               [force, context, &taken_out](View* child) {
                                 if (child->hide_level_ <= 0 && !taken_out()) {
                                   child->layout_tree(force, context);
                                 }
                               });
    if (watch.destroyed()) {
      return;
    }
    if (taken_out()) {
      layout_valid_ = false;
      layout_context_ = old_context;
      return;
    }

    layout_changed();
    if (watch.destroyed()) {
      return;
    }

    layout_context_ = old_context;

    // invalidate the drawn content, if requested
    if (flags_.has(ViewFlag::invalidate_after_layout)) {
      invalidate();
    }
  }
}

void View::invalidate_parent_layout() {
  if (parent_ == nullptr) {
    return;
  }

  layout::Layout* layout = layout_.get();
  layout::Layout* layout_parent =
      (layout != nullptr) ? layout->layout() : nullptr;
  if (layout_parent != nullptr) {
    layout_parent->invalidate_layout();
  } else if (!layout_items_.empty()) {
    // NewGUI: a copy, since invalidation may not change the list, but
    // should not depend on that.
    const std::vector<layout::LayoutItem*> items = layout_items_;
    for (layout::LayoutItem* item : items) {
      item->layout()->invalidate_layout();
    }
  } else {
    parent_->invalidate_layout();
  }
}

bool View::will_layout() const {
  if (layout_in_progress_) {
    return false;
  }
  if (needs_relayout_ || !layout_valid_ || !min_max_valid_) {
    return true;
  }
  return false;
}

void View::remove_layout_items_from_layout() {
  // Removes the items from their layouts and destroys them.
  while (!layout_items_.empty()) {
    layout::LayoutItem* item = layout_items_.back();
    const std::unique_ptr<layout::LayoutItem> removed = item->remove_self();
    if (!removed) {
      // not in a layout: cannot be registered, but do not loop
      std::erase(layout_items_, item);
    }
  }
}

void View::register_layout_item(layout::LayoutItem* item) {
  layout_items_.push_back(item);
}

void View::deregister_layout_item(layout::LayoutItem* item) {
  std::erase(layout_items_, item);
}

int View::hide_level() const { return hide_level_; }

void View::drop_layout() {
  if (layout_) {
    // The layout's last invalidation must not reach the view, which may
    // be in its destructor; set_layout() invalidates afterwards anyway.
    disable_layout_invalidation();
    layout_->set_owner(nullptr);
    layout_.reset();
    enable_layout_invalidation();
  }
}

Handler* View::resolve_specifier(Message* message, std::int32_t index,
                                 const Message& specifier, std::uint32_t form,
                                 std::string_view property) {
  // Ported from Haiku: src/kits/interface/View.cpp (commit b1d497bb69).
  const std::int32_t match =
      PropertyInfo(view_properties).find_match(*message, index, form, property);
  if (match >= 0 && match <= 3) {
    return this;
  }
  if (match != 4) {
    return Handler::resolve_specifier(message, index, specifier, form,
                                      property);
  }
  View* child = nullptr;
  if (form == name_specifier) {
    child = find_view(specifier.get_string("name", ""));
  } else {
    child =
        child_at(details::specified_index(specifier, form, count_children()));
  }
  if (child == nullptr) {
    reply_scripting_error(
        *message,
        form == name_specifier
            ? Error{.code = ErrorCode::not_found,
                    .message = "no view \"" +
                               std::string(specifier.get_string("name", "")) +
                               "\""}
            : Error{.code = ErrorCode::out_of_range,
                    .message = "view index out of range"});
    return nullptr;
  }
  (void)message->pop_specifier();
  return child;
}

std::expected<void, Error> View::get_supported_suites(Message* data) {
  if (data == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message for the suites");
  }
  if (auto added = data->add_string("suites", "suite/vnd.Be-view"); !added) {
    return added;
  }
  if (auto added = data->add_message(
          "messages", PropertyInfo(view_properties).to_message());
      !added) {
    return added;
  }
  return Handler::get_supported_suites(data);
}

}  // namespace ngui
