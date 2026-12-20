/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of Window that handles the layout and size limits of a window,
// showing and hiding it, its frame on the screen, view transactions, alignment,
// the screen area, conversion to and from the screen, zoom, title, flags and
// activation. The other parts are in window.cpp and the other window_*.cpp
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

// Ported from Haiku: src/kits/interface/Window.cpp (commit b1d497bb69), the
// layout part. NewGUI: there is no app_server, so set_size_limits() keeps the
// limits itself, passes them to the platform window and resizes into them;
// layout runs before a frame instead of on B_LAYOUT_WINDOW.

layout::Layout* Window::set_layout(std::unique_ptr<layout::Layout> layout) {
  return root_->set_layout(std::move(layout));
}

layout::Layout* Window::get_layout() const { return root_->get_layout(); }

layout::LayoutItem* Window::add_child(
    std::unique_ptr<layout::LayoutItem> child) {
  return root_->add_child(std::move(child));
}

void Window::invalidate_layout(bool descendants) {
  root_->invalidate_layout(descendants);
}

void Window::layout(bool force) {
  update_size_limits();

  // Do the actual layout
  root_->layout(force);
}

void Window::resize_to_preferred() {
  layout(false);

  float width = root_->preferred_size().w;
  width = std::min(width, root_->max_size().w);
  width = std::max(width, root_->min_size().w);

  float height = root_->preferred_size().h;
  height = std::min(height, root_->max_size().h);
  height = std::max(height, root_->min_size().h);

  if (get_layout() != nullptr && get_layout()->has_height_for_width()) {
    get_layout()->get_height_for_width(width, nullptr, nullptr, &height);
  }

  resize_to(width, height);
}

void Window::set_size_limits(float min_width, float max_width, float min_height,
                             float max_height) {
  // NewGUI: a limit that is NaN keeps its value (ADR-138); every comparison
  // below would let it through
  min_width = std::isnan(min_width) ? min_size_.w : min_width;
  max_width = std::isnan(max_width) ? max_size_.w : max_width;
  min_height = std::isnan(min_height) ? min_size_.h : min_height;
  max_height = std::isnan(max_height) ? max_size_.h : max_height;
  if (min_width > max_width || min_height > max_height) {
    return;
  }

  // what the app_server does: no size below 0, the maximum at least the
  // minimum
  min_width = std::max(min_width, 0.0F);
  min_height = std::max(min_height, 0.0F);
  max_width = std::max(max_width, min_width);
  max_height = std::max(max_height, min_height);
  min_size_ = {min_width, min_height};
  max_size_ = {max_width, max_height};
  if (platform_window_ != nullptr) {
    // with NewGUI's frame, the limits of the whole window
    const gfx::Rect outer = platform_frame(frame_);
    const float extra_width = outer.width() - frame_.width();
    const float extra_height = outer.height() - frame_.height();
    platform_window_->set_size_limits(
        {min_size_.w + extra_width, min_size_.h + extra_height},
        {max_size_.w + extra_width, max_size_.h + extra_height});
  }

  // what the app_server does: the window is resized into the limits
  const float width = std::clamp(frame_.width(), min_width, max_width);
  const float height = std::clamp(frame_.height(), min_height, max_height);
  if (width != frame_.width() || height != frame_.height()) {
    resize_to(width, height);
  }
}

SizeLimits Window::size_limits() const {
  return {.min_width = min_size_.w,
          .max_width = max_size_.w,
          .min_height = min_size_.h,
          .max_height = max_size_.h};
}

void Window::update_size_limits() {
  if (flags_.has(WindowFlag::auto_update_size_limits)) {
    // Get min/max constraints of the top view and enforce window
    // size limits respectively.
    const gfx::Size min_size = root_->min_size();
    const gfx::Size max_size = root_->max_size();
    set_size_limits(min_size.w, max_size.w, min_size.h, max_size.h);
  }
}

void Window::layout_invalidated() {
  // Haiku posts B_LAYOUT_WINDOW; NewGUI lays out before the next frame.
  main_update_wanted_ = true;
  schedule_update();
}

void Window::show() {
  if (hide_level_ == 0) {
    return;
  }
  if (--hide_level_ == 0) {
    // a floating_app window of an inactive application waits, a
    // floating_subset one also for a window of its subset in front
    hidden_by_feel_ =
        (feel_ == WindowFeel::floating_app && !details::app_is_active()) ||
        (feel_ == WindowFeel::floating_subset &&
         (!details::app_is_active() || !front_in_subset()));
    if (platform_window_ != nullptr && !hidden_by_feel_) {
      platform_window_->show();
    }
    add_dirty(bounds());
    update_modal();
    publish_place(true);
    tell_floating_subsets();
  }
}

void Window::hide() {
  if (hide_level_++ == 0) {
    if (tool_tip_ != nullptr) {
      tool_tip_->close();
    }
    if (platform_window_ != nullptr && !hidden_by_feel_) {
      platform_window_->hide();
    }
    hidden_by_feel_ = false;
    update_modal();
    publish_place(false);
    tell_floating_subsets();
  }
}

bool Window::is_hidden() const { return hide_level_ > 0; }

gfx::Rect Window::frame() const { return frame_; }

gfx::Rect Window::bounds() const {
  return {0, 0, frame_.width(), frame_.height()};
}

void Window::move_to(gfx::Point where) {
  // NewGUI: a coordinate that is no finite number keeps its value (ADR-138)
  if (!std::isfinite(where.x)) {
    where.x = frame_.x0;
  }
  if (!std::isfinite(where.y)) {
    where.y = frame_.y0;
  }
  if (platform_window_ != nullptr) {
    const gfx::Point offset = content_offset();
    platform_window_->move_to({where.x - offset.x, where.y - offset.y});
  }
  const gfx::Point old = {frame_.x0, frame_.y0};
  frame_ = {where.x, where.y, where.x + frame_.width(),
            where.y + frame_.height()};
  publish_place(false);
  if (old.x != where.x || old.y != where.y) {
    frame_moved(where);
  }
}

void Window::resize_to(float width, float height) {
  // what the app_server does: the size stays within the limits. NewGUI: a
  // size that is NaN keeps its value (ADR-138); the limits would let it
  // through, and the root view would never have a size again
  width = std::clamp(std::isnan(width) ? frame_.width() : width, min_size_.w,
                     max_size_.w);
  height = std::clamp(std::isnan(height) ? frame_.height() : height,
                      min_size_.h, max_size_.h);
  if (decorator_ != nullptr) {
    const gfx::Point before = content_offset();
    decorator_->set_content_size({width, height});
    // a narrow window's tab may change where the content lies
    const gfx::Point after = content_offset();
    if (platform_window_ != nullptr &&
        (before.x != after.x || before.y != after.y)) {
      platform_window_->move_to({frame_.x0 - after.x, frame_.y0 - after.y});
    }
  }
  if (platform_window_ != nullptr) {
    const gfx::Rect outer = platform_frame({0, 0, width, height});
    platform_window_->resize_to({outer.width(), outer.height()});
  }
  resized(width, height, scale_);
  // the frame of the new size
  frame_changed();
}

void Window::move_by(float dx, float dy) {
  if (dx != 0 || dy != 0) {
    move_to({frame_.x0 + dx, frame_.y0 + dy});
  }
}

void Window::resize_by(float dw, float dh) {
  if (dw != 0 || dh != 0) {
    resize_to(frame_.width() + dw, frame_.height() + dh);
  }
}

void Window::center_in(const gfx::Rect& rect) {
  // Haiku's BLayoutUtils::AlignInFrame() with both centered, on whole
  // pixels
  const float x = std::round(rect.x0 + ((rect.width() - frame_.width()) / 2));
  const float y = std::round(rect.y0 + ((rect.height() - frame_.height()) / 2));
  move_to({x, y});
}

void Window::center_on_screen() {
  if (const std::optional<gfx::Rect> area = screen_area()) {
    center_in(*area);
  }
}

void Window::move_on_screen(MoveOnScreenFlags flags) {
  const std::optional<gfx::Rect> area = screen_area();
  if (!area) {
    return;
  }
  const gfx::Rect screen = *area;
  gfx::Rect frame = decorator_frame();
  // the frame around the content
  const float left = frame_.x0 - frame.x0;
  const float top = frame_.y0 - frame.y0;
  const float right = frame.x1 - frame_.x1;
  const float bottom = frame.y1 - frame_.y1;

  if (!flags.has(MoveOnScreenFlag::do_not_resize_to_fit)) {
    // fits onto the screen
    if (frame.width() > screen.width()) {
      frame.x1 = frame.x0 + screen.width();
    }
    if (frame.height() > screen.height()) {
      frame.y1 = frame.y0 + screen.height();
    }
    resize_to(frame.width() - left - right, frame.height() - top - bottom);
  }

  const bool contained = screen.x0 <= frame.x0 && screen.y0 <= frame.y0 &&
                         frame.x1 <= screen.x1 && frame.y1 <= screen.y1;
  const bool intersects = frame.x0 < screen.x1 && screen.x0 < frame.x1 &&
                          frame.y0 < screen.y1 && screen.y0 < frame.y1;
  if ((!flags.has(MoveOnScreenFlag::move_if_partially_offscreen) &&
       !contained) ||
      !intersects) {
    // off and away
    center_on_screen();
    return;
  }

  // so that the left top corner and most of the window are visible (Haiku
  // limits at 0, NewGUI at the screen's edge)
  float x = frame.x0;
  if (x < screen.x0) {
    x = screen.x0;
  } else if (frame.x1 > screen.x1) {
    x = std::max(screen.x0, screen.x1 - frame.width());
  }
  float y = frame.y0;
  if (y < screen.y0) {
    y = screen.y0;
  } else if (frame.y1 > screen.y1) {
    y = std::max(screen.y0, screen.y1 - frame.height());
  }
  if (x != frame.x0 || y != frame.y0) {
    move_to({x + left, y + top});
  }
}

gfx::Rect Window::decorator_frame() const {
  if (decorator_ != nullptr) {
    return platform_frame(frame_);
  }
  if (platform_window_ != nullptr) {
    if (const std::optional<gfx::Rect> outer =
            platform_window_->outer_frame()) {
      return *outer;
    }
  }
  // Haiku's values without decorator settings: a border, no tab
  float border = 5.0F;
  if (window_look_ == WindowLook::no_border) {
    border = 0.0F;
  } else if (window_look_ == WindowLook::bordered) {
    border = 1.0F;
  }
  return {frame_.x0 - border, frame_.y0 - border, frame_.x1 + border,
          frame_.y1 + border};
}

bool Window::is_offscreen_window() { return false; }

bool Window::needs_update() const {
  return update_pending_ || update_deferred_;
}

void Window::begin_view_transaction() { in_view_transaction_ = true; }

void Window::end_view_transaction() {
  if (!std::exchange(in_view_transaction_, false)) {
    return;
  }
  if (!updates_disabled_ && std::exchange(update_deferred_, false)) {
    schedule_update();
  }
}

bool Window::in_view_transaction() const { return in_view_transaction_; }

void Window::flush() const {}

void Window::sync() const {}

std::expected<void, Error> Window::set_window_alignment(
    WindowAlignment mode, std::int32_t h, std::int32_t h_offset,
    std::int32_t width, std::int32_t width_offset, std::int32_t v,
    std::int32_t v_offset, std::int32_t height, std::int32_t height_offset) {
  // each step 0 (none) or more, each offset from 0 to below its step
  const auto valid = [](std::int32_t step, std::int32_t offset) {
    return step >= 0 && offset >= 0 &&
           (step == 0 ? offset == 0 : offset < step);
  };
  if (!valid(h, h_offset) || !valid(width, width_offset) ||
      !valid(v, v_offset) || !valid(height, height_offset)) {
    return failure(ErrorCode::invalid_argument,
                   "an alignment step or offset is out of range");
  }
  alignment_ = {.mode = mode,
                .h = h,
                .h_offset = h_offset,
                .width = width,
                .width_offset = width_offset,
                .v = v,
                .v_offset = v_offset,
                .height = height,
                .height_offset = height_offset};
  return {};
}

WindowAlignmentInfo Window::get_window_alignment() const { return alignment_; }

std::optional<gfx::Rect> Window::screen_area() const {
  // the screen with the window's middle, else the first; without the
  // system's panels
  const details::PlatformUse use;
  platform::extension::Platform* platform = use.get();
  if (platform == nullptr) {
    return std::nullopt;
  }
  const std::vector<platform::extension::DisplayInfo> displays =
      platform->displays();
  if (displays.empty()) {
    return std::nullopt;
  }
  const gfx::Point center = {(frame_.x0 + frame_.x1) / 2,
                             (frame_.y0 + frame_.y1) / 2};
  const platform::extension::DisplayInfo* screen = &displays.front();
  for (const platform::extension::DisplayInfo& display : displays) {
    if (display.frame.contains(center)) {
      screen = &display;
    }
  }
  return screen->usable.width() > 0 && screen->usable.height() > 0
             ? screen->usable
             : screen->frame;
}

gfx::Point Window::convert_to_screen(gfx::Point point) const {
  return {point.x + frame_.x0, point.y + frame_.y0};
}

gfx::Rect Window::convert_to_screen(const gfx::Rect& rect) const {
  return {rect.x0 + frame_.x0, rect.y0 + frame_.y0, rect.x1 + frame_.x0,
          rect.y1 + frame_.y0};
}

gfx::Point Window::convert_from_screen(gfx::Point point) const {
  return {point.x - frame_.x0, point.y - frame_.y0};
}

gfx::Rect Window::convert_from_screen(const gfx::Rect& rect) const {
  return {rect.x0 - frame_.x0, rect.y0 - frame_.y0, rect.x1 - frame_.x0,
          rect.y1 - frame_.y0};
}

void Window::zoom() {
  // Haiku's BWindow::Zoom(): the smallest of the zoom limits, the size
  // limits and the screen
  float max_zoom_width = std::min(max_zoom_.w, max_size_.w);
  float max_zoom_height = std::min(max_zoom_.h, max_size_.h);

  // NewGUI: the part free of the system's panels, as Haiku removes the
  // area taken up by Deskbar
  const std::optional<gfx::Rect> screen_area = this->screen_area();
  if (!screen_area.has_value()) {
    return;
  }
  const gfx::Rect screen_frame = *screen_area;
  max_zoom_width = std::min(max_zoom_width, screen_frame.width());
  max_zoom_height = std::min(max_zoom_height, screen_frame.height());

  gfx::Rect zoom_area = screen_frame;

  // remove the area taken up by the tab and border (NewGUI: the frame
  // around the content, whatever its look draws)
  if (decorator_ != nullptr) {
    const gfx::Rect bounds = decorator_->bounds();
    zoom_area.x0 -= bounds.x0;
    zoom_area.y0 -= bounds.y0;
    zoom_area.x1 -= bounds.x1 - frame_.width();
    zoom_area.y1 -= bounds.y1 - frame_.height();
  }
  // NewGUI: a screen smaller than the frame leaves the content empty, not
  // negative
  zoom_area.x1 = std::max(zoom_area.x1, zoom_area.x0);
  zoom_area.y1 = std::max(zoom_area.y1, zoom_area.y0);

  // inset towards center (NewGUI: to the limit exactly, so that a second
  // zoom() finds the size it gave and puts the window back)
  if (zoom_area.height() > max_zoom_height) {
    zoom_area.y0 += std::floor((zoom_area.height() - max_zoom_height) / 2);
    zoom_area.y1 = zoom_area.y0 + max_zoom_height;
  }
  if (zoom_area.width() > max_zoom_width) {
    zoom_area.x0 += std::floor((zoom_area.width() - max_zoom_width) / 2);
    zoom_area.x1 = zoom_area.x0 + max_zoom_width;
  }

  // at the zoomed size already: back to the frame before
  if (previous_frame_.has_value() && frame_.width() == zoom_area.width() &&
      frame_.height() == zoom_area.height()) {
    const gfx::Rect previous = *previous_frame_;
    zoom({previous.x0, previous.y0}, previous.width(), previous.height());
    return;
  }

  // the frame to go back to on the next zoom()
  previous_frame_ = frame_;
  zoom({zoom_area.x0, zoom_area.y0}, zoom_area.width(), zoom_area.height());
}

void Window::zoom(gfx::Point origin, float width, float height) {
  move_to(origin);
  resize_to(width, height);
}

void Window::set_zoom_limits(float max_width, float max_height) {
  max_zoom_ = {max_width, max_height};
}

const std::string& Window::title() const { return title_; }

void Window::set_title(std::string_view title) {
  title_ = title;
  {
    const Messenger self(this);
    details::WindowRegistry& registry = details::window_registry();
    const std::scoped_lock lock(registry.lock);
    if (details::WindowRecord* own = registry.find(self)) {
      own->title = title_;
    }
  }
  // the window's own copy from here on: \a title may be a view into the
  // old title, which the assignment above changed
  // (WindowMiscTest.ATitleMayBePartOfTheOldOne)
  if (platform_window_ != nullptr) {
    platform_window_->set_title(title_);
  }
  if (decorator_ != nullptr) {
    decorator_->set_title(title_);
    frame_changed();
  }
}

WindowFlags Window::flags() const { return flags_; }

bool Window::is_active() const { return active_; }

void Window::activate(bool active) {
  // Haiku's app_server brings a minimized window back first
  if (active && minimized_) {
    minimize(false);
  }
  if (active && platform_window_ != nullptr) {
    platform_window_->activate();
  }
}

}  // namespace ngui
