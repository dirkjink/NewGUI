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

  const auto modifiers = modifiers_of(*message);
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
  const auto modifiers =
      current != nullptr ? modifiers_of(*current) : ModifierFlags{};
  if (modifiers.has(Modifier::shift)) {
    delta *= large_step;
  } else {
    delta *= small_step * 3;
  }

  scroll_bar->set_value(scroll_bar->value() + delta);

  return true;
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
  MouseState state{.location = {0, 0}, .buttons = {}};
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
