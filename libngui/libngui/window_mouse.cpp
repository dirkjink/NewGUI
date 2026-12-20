/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of Window that handles the mouse in a window: rubber bands, tool tip
// timing, the wheel and the mouse to menus and views, the cursor and the
// context menu. The other parts are in window.cpp and the other window_*.cpp
// files.

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/material.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/private/application_private.hpp>
#include <libngui/private/byte_view.hpp>
#include <libngui/private/cursor_state.hpp>
#include <libngui/private/drag_data.hpp>
#include <libngui/private/frame_trace.hpp>
#include <libngui/private/looper_port.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/private/window_internal.hpp>
#include <libngui/private/window_list.hpp>
#include <libngui/property_info.hpp>
#include <libngui/remote/private/recorder.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/private/menu_private.hpp>
#include <libngui/widgets/private/tool_tip_popup.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/widgets/tool_tip.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <format>
#include <functional>
#include <future>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace ngui {

namespace {

// \a rect with its edges in order (a rubber band drawn up or left), one
// pixel at least.
gfx::Rect ordered(const gfx::Rect& rect) {
  const float x0 = std::min(rect.x0, rect.x1);
  const float y0 = std::min(rect.y0, rect.y1);
  return {x0, y0, std::max({rect.x0, rect.x1, x0 + 1}),
          std::max({rect.y0, rect.y1, y0 + 1})};
}

// The mouse buttons \a message names as held down; none if it names none.
std::optional<MouseButtons> buttons_of(const Message& message) {
  if (!message.has_int32("buttons")) {
    return std::nullopt;
  }
  return mouse_buttons_of(message);
}

}  // namespace

void Window::begin_rect_tracking(gfx::Rect rect, ngui::RectTracking style) {
  if (rect_tracking_.has_value()) {
    add_dirty(ordered(rect_tracking_->rect));
  }
  rect_tracking_ = RectTracking{.rect = rect, .style = style};
  add_dirty(ordered(rect));
}

void Window::end_rect_tracking() {
  if (!rect_tracking_.has_value()) {
    return;
  }
  add_dirty(ordered(rect_tracking_->rect));
  rect_tracking_.reset();
}

void Window::track_rect(gfx::Point screen) {
  // the rectangle follows the mouse: moved by its motion, or its corner
  // to it (Haiku's app_server)
  if (!rect_tracking_.has_value() || !last_mouse_.has_value()) {
    return;
  }
  const gfx::Point before = {last_mouse_->x - frame_.x0,
                             last_mouse_->y - frame_.y0};
  const gfx::Point now = {screen.x - frame_.x0, screen.y - frame_.y0};
  gfx::Rect& rect = rect_tracking_->rect;
  const gfx::Rect old = rect;
  if (rect_tracking_->style == ngui::RectTracking::whole_rect) {
    const float dx = now.x - before.x;
    const float dy = now.y - before.y;
    rect = {rect.x0 + dx, rect.y0 + dy, rect.x1 + dx, rect.y1 + dy};
  } else {
    rect.x1 = now.x;
    rect.y1 = now.y;
  }
  add_dirty(ordered(old));
  add_dirty(ordered(rect));
}

gfx::DisplayListRef Window::with_tracking(gfx::DisplayListRef content) const {
  if (!rect_tracking_.has_value() || content == nullptr) {
    return content;
  }
  // a dotted frame of one pixel: dark dashes on light (Haiku inverts a
  // dotted pattern; a list cannot invert)
  const gfx::Rect bounds = this->bounds();
  const gfx::Rect rect = ordered(rect_tracking_->rect);
  if (!rect.is_finite()) {
    return content;
  }
  gfx::Canvas canvas(bounds);
  canvas.draw_list(content, {0, 0});
  const gfx::Paint light{.color = gfx::Color{1, 1, 1, 1}};
  const gfx::Paint dark{.color = gfx::Color{0, 0, 0, 1}};
  const float width = std::max(rect.width(), 1.0F);
  const float height = std::max(rect.height(), 1.0F);
  const std::array<gfx::Rect, 4> edges = {
      gfx::Rect{rect.x0, rect.y0, rect.x0 + width, rect.y0 + 1},
      gfx::Rect{rect.x0, rect.y0 + height - 1, rect.x0 + width,
                rect.y0 + height},
      gfx::Rect{rect.x0, rect.y0, rect.x0 + 1, rect.y0 + height},
      gfx::Rect{rect.x0 + width - 1, rect.y0, rect.x0 + width,
                rect.y0 + height}};
  constexpr float dash = 2;
  for (const gfx::Rect& edge : edges) {
    // NewGUI: only the part in the window, with a counted number of
    // dashes in step with the edge's start, so that a huge rectangle
    // ends
    const gfx::Rect shown = edge & bounds;
    const bool across = edge.width() >= edge.height();
    const double start = across ? edge.x0 : edge.y0;
    if (shown.is_empty() || !std::isfinite(start)) {
      continue;
    }
    canvas.fill_rect(shown, light);
    const double from = across ? shown.x0 : shown.y0;
    const double to = across ? shown.x1 : shown.y1;
    constexpr double period = 2 * dash;
    const double first = from - std::fmod(from - start, period);
    const auto count =
        static_cast<std::int64_t>(std::ceil((to - first) / period));
    for (std::int64_t i = 0; i < count; i++) {
      const double at =
          std::max(first + (static_cast<double>(i) * period), from);
      const double end =
          std::min(first + (static_cast<double>(i) * period) + dash, to);
      if (end <= at) {
        continue;
      }
      const auto dash_start = static_cast<float>(at);
      const auto dash_end = static_cast<float>(end);
      canvas.fill_rect(across
                           ? gfx::Rect{dash_start, edge.y0, dash_end, edge.y1}
                           : gfx::Rect{edge.x0, dash_start, edge.x1, dash_end},
                       dark);
    }
  }
  return canvas.finish();
}

void Window::wheel_to_menus(const Message* message) {
  const auto modifiers = modifiers_of(*message);
  menu_tracking_->track_wheel(message->get_float("be:wheel_delta_y", 0),
                              modifiers.has(Modifier::shift));
}

void Window::mouse_moved_for_tool_tip(gfx::Point screen) {
  // Haiku's ToolTipView gets every mouse move: a sticky tip follows, another
  // one hides.
  if (tool_tip_ != nullptr) {
    tool_tip_->mouse_moved(screen);
  }

  // Haiku's app_server sends B_MOUSE_IDLE once the mouse has rested for the
  // show delay; one runner checks, and runs again for the time left.
  last_move_ = Clock::get_default().now();
  idle_pending_ = true;
  if (idle_runner_ == nullptr) {
    idle_runner_ = std::make_unique<MessageRunner>(
        Messenger(this), Message(widgets::details::mouse_idle_check),
        widgets::ToolTipManager::show_delay(), 1);
  }
}

void Window::mouse_idle_check() {
  idle_runner_.reset();
  if (!idle_pending_) {
    return;
  }
  const Clock::Time delay = widgets::ToolTipManager::show_delay();
  const Clock::Time rested = Clock::get_default().now() - last_move_;
  if (rested < delay) {
    idle_runner_ = std::make_unique<MessageRunner>(
        Messenger(this), Message(widgets::details::mouse_idle_check),
        delay - rested, 1);
    return;
  }
  idle_pending_ = false;

  // To the view the mouse events go to; not while menus are open.
  View* target = capture_ != nullptr ? capture_ : mouse_view_;
  if (menu_tracking_ != nullptr || target == nullptr ||
      !last_mouse_.has_value()) {
    return;
  }
  Message idle(msg_mouse_idle);
  (void)idle.add_point("where", target->convert_from_screen(*last_mouse_));
  target->message_received(&idle);
}

void Window::check_tool_tip_owner(const View* under) {
  // The mouse left the view whose tip is shown (Haiku's HideToolTip() on
  // B_EXITED_VIEW and B_OUTSIDE_VIEW); a view's tip also stays over its
  // children.
  if (tool_tip_ == nullptr || tool_tip_->popup() == nullptr) {
    return;
  }
  for (const View* view = under; view != nullptr; view = view->parent()) {
    if (view == tool_tip_->owner()) {
      return;
    }
  }
  tool_tip_->hide();
}

void Window::update_cursor(const View* under) {
  cursor_view_ = under;
  std::optional<platform::extension::CursorSpec> cursor;
  if (frame_cursor_.has_value()) {
    cursor = platform::extension::CursorSpec{.system = *frame_cursor_,
                                             .image = nullptr};
  } else if (under != nullptr && under->cursor_ != nullptr) {
    cursor = under->cursor_->shape();
  }
  details::CursorState::get_default().set_view_cursor(cursor);
}

void Window::view_cursor_changed(const View* view) {
  // Haiku's AS_SET_VIEW_CURSOR: shown at once under the mouse
  if (view == cursor_view_) {
    update_cursor(view);
  }
}

// While menus are open, their tracking gets every mouse event.
void Window::mouse_to_menus(std::uint32_t what,
                            std::optional<MouseButtons> pressed,
                            gfx::Point screen, bool exited) {
  // but a leave: it says where the mouse is not. The window system
  // sends it as the mouse goes on from a surface (a menu's popup to its
  // submenu's, to the window), and the next surface tells where the
  // mouse is. Taken for a place, its -1, -1 lies just above and left of
  // the surface: for a menu below the bar on the title before its own,
  // which the bar then opened instead (Haiku's menus ask for the mouse
  // themselves and see no leave).
  if (exited) {
    return;
  }
  // the application's cursor over menus (their views have none)
  if (what == msg_mouse_moved) {
    update_cursor(nullptr);
  }
  const MouseButtons buttons =
      pressed.value_or(what == msg_mouse_up ? MouseButtons{} : buttons_);
  buttons_ = buttons;
  menu_tracking_->track_mouse(what, screen, buttons);
}

// Whether \a root is the root of the window's or a popup's surface.
bool Window::is_surface_root(const View* root) const {
  return root == root_.get() ||
         std::ranges::any_of(
             popups_, [root](const std::unique_ptr<PopupSurface>& popup) {
               return popup->root.get() == root;
             });
}

// The press to the view that captures the mouse or else the one under it,
// and to the listeners.
void Window::mouse_down_to_views(MouseButtons buttons, View* under,
                                 gfx::Point screen) {
  buttons_ = buttons;
  View* target = capture_ != nullptr ? capture_ : under;
  if (target != nullptr) {
    target->mouse_down(target->convert_from_screen(screen));
  }
  // set_event_mask(EventMask::pointer): the listeners hear it too
  to_listeners(pointer_listeners_, target, [&screen](View& view) {
    view.mouse_down(view.convert_from_screen(screen));
  });
}

// The release to the view that captures the mouse or else the one under
// it, and to the listeners; the capture ends with the last button.
void Window::mouse_up_to_views(MouseButtons buttons, View* under,
                               gfx::Point screen) {
  buttons_ = buttons;
  View* target = capture_ != nullptr ? capture_ : under;
  if (buttons_.is_empty()) {
    capture_ = nullptr;
    key_capture_ = nullptr;
  }
  if (target != nullptr) {
    target->mouse_up(target->convert_from_screen(screen));
  }
  to_listeners(pointer_listeners_, target, [&screen](View& view) {
    view.mouse_up(view.convert_from_screen(screen));
  });
}

// The move to the listeners and to the view that captures the mouse: true
// if one does.
bool Window::mouse_moved_to_capture(View* under, gfx::Point screen,
                                    bool exited) {
  // set_event_mask(EventMask::pointer): the listeners hear it, inside or
  // outside them (not the view that captures the mouse or, without one,
  // the view under the mouse, which hears it anyway)
  to_listeners(pointer_listeners_, capture_ != nullptr ? capture_ : under,
               [&screen, exited](View& view) {
                 const gfx::Point local = view.convert_from_screen(screen);
                 view.mouse_moved(local,
                                  view.bounds().contains(local) && !exited
                                      ? MouseTransit::inside
                                      : MouseTransit::outside,
                                  nullptr);
               });
  if (capture_ != nullptr) {
    const gfx::Point local = capture_->convert_from_screen(screen);
    capture_->mouse_moved(local,
                          capture_->bounds().contains(local) && !exited
                              ? MouseTransit::inside
                              : MouseTransit::outside,
                          nullptr);
    return true;
  }
  return false;
}

// The move to the view under the mouse: exited and entered when that
// changed, inside otherwise.
void Window::mouse_moved_over(View* under, gfx::Point screen) {
  if (under != mouse_view_) {
    // noted before the hook: should it remove the view,
    // view_detached() clears it
    View* previous = mouse_view_;
    mouse_view_ = under;
    if (previous != nullptr) {
      previous->mouse_moved(previous->convert_from_screen(screen),
                            MouseTransit::exited, nullptr);
    }
    if (under != nullptr && mouse_view_ == under) {
      under->mouse_moved(under->convert_from_screen(screen),
                         MouseTransit::entered, nullptr);
    }
  } else if (under != nullptr) {
    under->mouse_moved(under->convert_from_screen(screen), MouseTransit::inside,
                       nullptr);
  }
}

void Window::mouse_event(Message* message, View* root) {
  // NewGUI: what the event needs is read here, before the first hook. A
  // hook may take the current message (detach_current_message()), which is
  // its own then, and destroy it: \a message is not read further down.
  const std::uint32_t what = message->what;
  const bool has_where = message->has_point("where");
  const gfx::Point where = message->get_point("where", {-1, -1});
  const bool exited = message->get_bool("be:exited", false);
  const std::optional<MouseButtons> buttons = buttons_of(*message);
  // NewGUI: the position on the screen, so that a view of another surface
  // (the window, a popup) gets it in its own coordinates.
  const gfx::Point origin = surface_origin(root);
  const gfx::Point screen = {where.x + origin.x, where.y + origin.y};
  if (what == msg_mouse_moved && has_where && root == root_.get()) {
    track_rect(screen);
  }
  if (has_where) {
    last_mouse_ = screen;
  }
  if (what == msg_mouse_moved) {
    details::CursorState::get_default().mouse_moved();
  }

  if (menu_tracking_ != nullptr) {
    mouse_to_menus(what, buttons, screen, exited);
    return;
  }

  // in root's surface
  gfx::Point at = where;

  // While something is dragged (drag_message()), the drag gets the moves;
  // the release drops it, then goes on to the views as usual.
  if (drag_ != nullptr && has_where) {
    if (what == msg_mouse_moved) {
      drag_to(screen, false);
      return;
    }
    if (what == msg_mouse_up) {
      drag_to(screen, true);
      // NewGUI: the release may have come to the drag image, whose
      // popup closed with the drag (defect analysis of 2026-11-30,
      // question Q18); it goes on in the window's own views
      if (!is_surface_root(root)) {
        root = root_.get();
        const gfx::Point root_origin = surface_origin(root);
        at = {screen.x - root_origin.x, screen.y - root_origin.y};
      }
    }
  }

  View* under =
      exited ? nullptr : details::view_at(root, root->convert_from_window(at));
  // The hooks may remove views (NewGUI): then the view under the mouse is
  // looked up anew, in a root that is still there.
  const std::uint64_t detached = views_detached_;
  if (what == msg_mouse_moved) {
    mouse_moved_for_tool_tip(screen);
    // the cursor of the view under the mouse, also while another one
    // gets the events (Haiku's Window::MouseMoved())
    update_cursor(under);
  }

  switch (what) {
    case msg_mouse_down:
      mouse_down_to_views(buttons.value_or(MouseButton::primary), under,
                          screen);
      break;
    case msg_mouse_up:
      mouse_up_to_views(buttons.value_or(MouseButtons{}), under, screen);
      break;
    case msg_mouse_moved:
      check_tool_tip_owner(under);
      if (mouse_moved_to_capture(under, screen, exited)) {
        break;
      }
      if (views_detached_ != detached) {
        under = exited || !is_surface_root(root)
                    ? nullptr
                    : details::view_at(root, root->convert_from_window(at));
      }
      mouse_moved_over(under, screen);
      break;
    default:
      break;
  }
}

// Opens the context menu of the focus view or of a parent: false if none
// opened one.
bool Window::focus_context_menu() {
  for (View* view = focus_; view != nullptr; view = view->parent()) {
    const gfx::Rect bounds = view->bounds();
    if (view->context_menu_requested(
            {(bounds.x0 + bounds.x1) / 2, (bounds.y0 + bounds.y1) / 2})) {
      return true;
    }
  }
  return false;
}

}  // namespace ngui
