/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of View that handles the geometry of a view: its frame, moving,
// resizing and scrolling it, converting coordinates, its resizing mode and
// flags, following its parent, and showing and hiding it. The other parts are
// in view.cpp and the other view_*.cpp files.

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
#include <libngui/view.hpp>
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

}  // namespace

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
    details::for_each_child_still_there(
        watch, children_,
        [dw, dh](View* child) { child->parent_resized(dw, dh); });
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

}  // namespace ngui
