/*
 * Copyright 2004-2015, Axel Dörfler, axeld@pinc-software.de.
 * Copyright 2009 Stephan Aßmus, superstippi@gmx.de.
 * Copyright 2014-2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/ScrollView.cpp (commit
 * b1d497bb69), without archiving and scripting. NewGUI:
 * - The geometry is Haiku's: computed with inclusive rectangles and
 *   Haiku's sizes (compat::Rect, pixels - 1) and converted where views
 *   are moved, resized or asked for their sizes (pixel counts).
 * - The whole view is recorded anew instead of invalidating the changed
 *   border areas (11.4), so the previous size is not kept.
 * - No adjustment for the resize knob of B_DOCUMENT_WINDOW_LOOK.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      Axel Dörfler, axeld@pinc-software.de
 *      John Scipione, jscpione@gmail.com
 */

#include <libngui/widgets/scroll_view.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <expected>
#include <memory>
#include <string_view>
#include <utility>

namespace ngui::widgets {

using compat::from_rect;
using compat::Rect;

namespace {

constexpr float fancy_border_size = 2;
constexpr float plain_border_size = 1;

Rect to_brect(const gfx::Rect& rect) {
  return {rect.x0, rect.y0, rect.x1 - 1, rect.y1 - 1};
}

// Haiku's sizes (pixels - 1) of a view.
float haiku_preferred_width(widgets::ScrollBar* bar) {
  return bar->preferred_size().w - 1;
}

float haiku_preferred_height(widgets::ScrollBar* bar) {
  return bar->preferred_size().h - 1;
}

// Moves \a view to the inclusive \a rect and makes it as large.
void place_view(View* view, const Rect& rect) {
  view->move_to({rect.left, rect.top});
  view->resize_to(rect.width() + 1, rect.height() + 1);
}

// This method returns the size of the specified border.
float border_size_of(BorderStyle border) {
  if (border == BorderStyle::fancy) {
    return fancy_border_size;
  }
  if (border == BorderStyle::plain) {
    return plain_border_size;
  }

  return 0;
}

void inset_borders(Rect& frame, BorderStyle border, look::BorderFlags borders,
                   bool expand = false) {
  float border_size = border_size_of(border);
  if (expand) {
    border_size = -border_size;
  }
  if (borders.has(look::Border::left)) {
    frame.left += border_size;
  }
  if (borders.has(look::Border::top)) {
    frame.top += border_size;
  }
  if (borders.has(look::Border::right)) {
    frame.right -= border_size;
  }
  if (borders.has(look::Border::bottom)) {
    frame.bottom -= border_size;
  }
}

// This static method is used to calculate the frame that the scroll_view will
// cover depending on the frame of its target and which border style is used. It
// is used in the constructor and at other places.
Rect compute_frame(Rect frame, widgets::ScrollBar* horizontal,
                   widgets::ScrollBar* vertical, BorderStyle border,
                   look::BorderFlags borders) {
  if (vertical != nullptr) {
    frame.right += haiku_preferred_width(vertical);
  }
  if (horizontal != nullptr) {
    frame.bottom += haiku_preferred_height(horizontal);
  }

  // Take the other minimum dimensions into account, too, but only if
  // the frame already has a greater-than-zero value for them. Otherwise,
  // non-layouted applications could wind up with broken layouts.
  if (vertical != nullptr) {
    const float min_height = vertical->min_size().h - 1;
    if (frame.height() > 0 && frame.height() < min_height) {
      frame.bottom += min_height - frame.height();
    }
  }
  if (horizontal != nullptr) {
    const float min_width = horizontal->min_size().w - 1;
    if (frame.width() > 0 && frame.width() < min_width) {
      frame.right += min_width - frame.width();
    }
  }

  inset_borders(frame, border, borders, true);

  if (border_size_of(border) == 0) {
    if (vertical != nullptr) {
      frame.right++;
    }
    if (horizontal != nullptr) {
      frame.bottom++;
    }
  }

  return frame;
}

// This method changes the "flags" argument as passed on to the BView
// constructor.
ViewFlags modify_flags(ViewFlags flags, View* target, BorderStyle border) {
  if (target != nullptr && target->flags().has(ViewFlag::supports_layout) &&
      !target->flags().has(ViewFlag::scroll_view_aware)) {
    flags |= ViewFlag::frame_events;
  }

  // We either need B_FULL_UPDATE_ON_RESIZE or B_FRAME_EVENTS if we have
  // to draw a border.
  if (border != BorderStyle::none) {
    flags |= ViewFlag::will_draw;
    if (!flags.has(ViewFlag::full_update_on_resize)) {
      flags |= ViewFlag::frame_events;
    }
  }

  return flags;
}

}  // namespace

ScrollView::ScrollView(std::string_view name, std::unique_ptr<View> target,
                       ResizingMode resizing_mode, ViewFlags flags,
                       bool horizontal, bool vertical, BorderStyle border)
    : View(gfx::Rect{}, name, resizing_mode,
           modify_flags(flags, target.get(), border)),
      border_(border) {
  init(std::move(target), horizontal, vertical);
}

ScrollView::ScrollView(std::string_view name, std::unique_ptr<View> target,
                       ViewFlags flags, bool horizontal, bool vertical,
                       BorderStyle border)
    : View(name, modify_flags(flags, target.get(), border)), border_(border) {
  init(std::move(target), horizontal, vertical);
}

void ScrollView::draw(look::DrawContext& context) {
  look::ControlStateFlags flags;
  if (highlighted_ && window() != nullptr && window()->is_active()) {
    flags |= look::ControlState::focused;
  }

  gfx::Rect rect(bounds());
  const gfx::Color base =
      context.palette.get(look::ColorRole::panel_background);

  gfx::Rect vertical_scroll_bar_frame{0, 0, 0, 0};
  if (vertical_scroll_bar_ != nullptr) {
    vertical_scroll_bar_frame = vertical_scroll_bar_->frame();
  }

  gfx::Rect horizontal_scroll_bar_frame{0, 0, 0, 0};
  if (horizontal_scroll_bar_ != nullptr) {
    horizontal_scroll_bar_frame = horizontal_scroll_bar_->frame();
  }

  look().draw_scroll_view_frame(context, rect, vertical_scroll_bar_frame,
                                horizontal_scroll_bar_frame, base, border_,
                                flags, borders_);
}

void ScrollView::frame_resized(float new_width, float new_height) {
  View::frame_resized(new_width, new_height);

  const Rect bounds = to_brect(this->bounds());

  if (target_ != nullptr && target_->flags().has(ViewFlag::supports_layout) &&
      !target_->flags().has(ViewFlag::scroll_view_aware)) {
    // NewGUI: Haiku's size (pixels - 1)
    const gfx::Size preferred = target_->preferred_size();
    const gfx::Size size{preferred.w - 1, preferred.h - 1};
    const float font_size =
        text::TextSystem::get_default().font_size(text::FontRole::plain);
    if (horizontal_scroll_bar_ != nullptr) {
      float delta = size.w - bounds.width();
      // NewGUI: a target without an extent shows whole (0 / 0 is NaN)
      const float proportion = size.w > 0 ? bounds.width() / size.w : 1.0F;
      delta = std::max<float>(delta, 0);

      horizontal_scroll_bar_->set_range(0, delta);
      horizontal_scroll_bar_->set_steps(font_size * 1.33F, bounds.width());
      horizontal_scroll_bar_->set_proportion(proportion);
    }
    if (vertical_scroll_bar_ != nullptr) {
      float delta = size.h - bounds.height();
      const float proportion = size.h > 0 ? bounds.height() / size.h : 1.0F;
      delta = std::max<float>(delta, 0);

      vertical_scroll_bar_->set_range(0, delta);
      vertical_scroll_bar_->set_steps(font_size * 1.33F, bounds.height());
      vertical_scroll_bar_->set_proportion(proportion);
    }
  }

  // NewGUI: the whole view is recorded anew (11.4).
  if (border_ != BorderStyle::none) {
    invalidate();
  }
}

void ScrollView::window_activated(bool active) {
  if (highlighted_) {
    invalidate();
  }

  View::window_activated(active);
}

void ScrollView::get_preferred_size(float* width, float* height) {
  const gfx::Size size = preferred_size();

  if (width != nullptr) {
    *width = size.w;
  }

  if (height != nullptr) {
    *height = size.h;
  }
}

void ScrollView::resize_to_preferred() {
  if (window() == nullptr) {
    return;
  }
  View::resize_to_preferred();
}

namespace {

// Haiku's _ComputeSize(): the size of the scroll view for a target of
// \a target_size; both are Haiku's sizes.
gfx::Size compute_size(gfx::Size target_size, widgets::ScrollBar* horizontal,
                       widgets::ScrollBar* vertical, BorderStyle border,
                       look::BorderFlags borders) {
  const Rect frame = compute_frame(Rect(0, 0, target_size.w, target_size.h),
                                   horizontal, vertical, border, borders);

  return {frame.width(), frame.height()};
}

// From Haiku's size to a pixel count, unlimited sizes kept.
gfx::Size pixel_count(gfx::Size size) {
  return {std::min(size.w + 1, layout::size_unlimited),
          std::min(size.h + 1, layout::size_unlimited)};
}

}  // namespace

gfx::Size ScrollView::min_size() {
  const gfx::Size target =
      target_ != nullptr
          ? gfx::Size{target_->min_size().w - 1, target_->min_size().h - 1}
          : gfx::Size{16, 16};
  const gfx::Size size = pixel_count(compute_size(
      target, horizontal_scroll_bar_, vertical_scroll_bar_, border_, borders_));

  return layout::LayoutUtils::compose_size(explicit_min_size(), size);
}

gfx::Size ScrollView::max_size() {
  const gfx::Size target =
      target_ != nullptr
          ? gfx::Size{target_->max_size().w - 1, target_->max_size().h - 1}
          : gfx::Size{layout::size_unlimited, layout::size_unlimited};
  const gfx::Size size = pixel_count(compute_size(
      target, horizontal_scroll_bar_, vertical_scroll_bar_, border_, borders_));

  return layout::LayoutUtils::compose_size(explicit_max_size(), size);
}

gfx::Size ScrollView::preferred_size() {
  const gfx::Size target = target_ != nullptr
                               ? gfx::Size{target_->preferred_size().w - 1,
                                           target_->preferred_size().h - 1}
                               : gfx::Size{32, 32};
  const gfx::Size size = pixel_count(compute_size(
      target, horizontal_scroll_bar_, vertical_scroll_bar_, border_, borders_));

  return layout::LayoutUtils::compose_size(explicit_preferred_size(), size);
}

widgets::ScrollBar* ScrollView::scroll_bar(
    layout::Orientation direction) const {
  if (direction == layout::Orientation::horizontal) {
    return horizontal_scroll_bar_;
  }

  return vertical_scroll_bar_;
}

void ScrollView::set_border(BorderStyle border) {
  if (border_ == border) {
    return;
  }

  if (flags().has(ViewFlag::supports_layout)) {
    border_ = border;
    set_flags(modify_flags(flags(), target_, border));

    do_layout();
    invalidate();
    return;
  }

  const float offset = border_size_of(border_) - border_size_of(border);
  const float resize = 2 * offset;

  float horizontal_gap = 0;
  float vertical_gap = 0;
  float change = 0;
  if (border == BorderStyle::none || border_ == BorderStyle::none) {
    if (horizontal_scroll_bar_ != nullptr) {
      vertical_gap = border != BorderStyle::none ? 1.0F : -1.0F;
    }
    if (vertical_scroll_bar_ != nullptr) {
      horizontal_gap = border != BorderStyle::none ? 1.0F : -1.0F;
    }

    change = border != BorderStyle::none ? -1.0F : 1.0F;
    if (horizontal_scroll_bar_ == nullptr || vertical_scroll_bar_ == nullptr) {
      change *= 2;
    }
  }

  border_ = border;

  ResizingMode saved_resizing_mode;
  if (target_ != nullptr) {
    saved_resizing_mode = target_->resizing_mode();
    target_->set_resizing_mode(follow_left_top);
  }

  move_by(offset, offset);
  resize_by(-resize - horizontal_gap, -resize - vertical_gap);

  if (target_ != nullptr) {
    target_->move_by(-offset, -offset);
    target_->set_resizing_mode(saved_resizing_mode);
  }

  if (horizontal_scroll_bar_ != nullptr) {
    horizontal_scroll_bar_->move_by(-offset - vertical_gap,
                                    offset + vertical_gap);
    horizontal_scroll_bar_->resize_by(resize + horizontal_gap - change, 0);
  }
  if (vertical_scroll_bar_ != nullptr) {
    vertical_scroll_bar_->move_by(offset + horizontal_gap,
                                  -offset - horizontal_gap);
    vertical_scroll_bar_->resize_by(0, resize + vertical_gap - change);
  }

  set_flags(modify_flags(flags(), target_, border));
}

BorderStyle ScrollView::border() const { return border_; }

void ScrollView::set_borders(look::BorderFlags borders) {
  if (borders_ == borders || !flags().has(ViewFlag::supports_layout)) {
    return;
  }

  borders_ = borders;
  do_layout();
  invalidate();
}

look::BorderFlags ScrollView::borders() const { return borders_; }

std::expected<void, Error> ScrollView::set_border_highlighted(bool highlight) {
  if (highlighted_ == highlight) {
    return {};
  }

  if (border_ != BorderStyle::fancy) {
    // highlighting only works for B_FANCY_BORDER
    return std::unexpected(
        Error{.code = ErrorCode::not_supported,
              .message = "only a fancy border can be highlighted"});
  }

  highlighted_ = highlight;

  if (horizontal_scroll_bar_ != nullptr) {
    horizontal_scroll_bar_->set_border_highlighted(highlight);
  }
  if (vertical_scroll_bar_ != nullptr) {
    vertical_scroll_bar_->set_border_highlighted(highlight);
  }

  invalidate();

  return {};
}

bool ScrollView::is_border_highlighted() const { return highlighted_; }

std::unique_ptr<View> ScrollView::set_target(std::unique_ptr<View> target) {
  if (target_ == target.get()) {
    return nullptr;
  }

  std::unique_ptr<View> old;
  if (target_ != nullptr) {
    // we are not supposed to delete the view; invalidate_layout() lets go
    // of it as it leaves
    old = remove_child(target_);
  }

  // target_ names a child: it is set once the new target is one
  View* const new_target = target.get();
  if (horizontal_scroll_bar_ != nullptr) {
    horizontal_scroll_bar_->set_target(new_target);
  }
  if (vertical_scroll_bar_ != nullptr) {
    vertical_scroll_bar_->set_target(new_target);
  }

  if (target != nullptr) {
    const float border_size = border_size_of(border_);
    new_target->move_to({borders_.has(look::Border::left) ? border_size : 0,
                         borders_.has(look::Border::top) ? border_size : 0});

    // Haiku's _InnerFrame()
    Rect inner_frame = to_brect(bounds());
    inset_borders(inner_frame, border_, borders_);
    if (horizontal_scroll_bar_ != nullptr) {
      inner_frame.bottom -= haiku_preferred_height(horizontal_scroll_bar_);
      if (border_size == 0) {
        inner_frame.bottom--;
      }
    }
    if (vertical_scroll_bar_ != nullptr) {
      inner_frame.right -= haiku_preferred_width(vertical_scroll_bar_);
      if (border_size == 0) {
        inner_frame.right--;
      }
    }
    // NewGUI: as large as the inner frame (Haiku: one pixel smaller)
    new_target->resize_to(inner_frame.width() + 1, inner_frame.height() + 1);
    new_target->targeted_by_scroll_view(this);
    target_ = add_child(std::move(target), child_at(0));
    // This way, we are making sure that the target will
    // be added top most in the list (which is important
    // for unarchiving)
  }

  set_flags(modify_flags(flags(), target_, border_));

  return old;
}

View* ScrollView::target() const { return target_; }

void ScrollView::invalidate_layout(bool descendants) {
  // View::remove_child() ends with this call, the removed view then still
  // alive and without a parent. It is the only word a view gets of a child
  // that a program takes out through the child interface, and target_ must
  // not outlive that.
  if (target_ != nullptr && target_->parent() != this) {
    release_target();
  }
  View::invalidate_layout(descendants);
}

// The target left the scroll view: neither it nor the bars refer to the
// other side any more.
void ScrollView::release_target() {
  View* const released = std::exchange(target_, nullptr);
  for (widgets::ScrollBar* bar :
       {horizontal_scroll_bar_, vertical_scroll_bar_}) {
    if (bar != nullptr && bar->target() == released) {
      bar->set_target(static_cast<View*>(nullptr));
    }
  }
  released->targeted_by_scroll_view(nullptr);
}

void ScrollView::layout_invalidated(bool /* descendants*/) {}

namespace {

// Haiku's _AlignScrollBars().
void align_scroll_bars(widgets::ScrollBar* horizontal_bar,
                       widgets::ScrollBar* vertical_bar, BorderStyle border,
                       Rect target_frame) {
  const bool horizontal = horizontal_bar != nullptr;
  const bool vertical = vertical_bar != nullptr;
  if (horizontal) {
    Rect rect = target_frame;
    rect.top = rect.bottom + 1;
    rect.bottom = rect.top + haiku_preferred_height(horizontal_bar);
    if (border != BorderStyle::none || vertical) {
      // extend scrollbar so that it overlaps one pixel with vertical
      // scrollbar
      rect.right++;
    }

    if (border != BorderStyle::none) {
      // the scrollbar draws part of the surrounding frame on the left
      rect.left--;
    }

    place_view(horizontal_bar, rect);
  }

  if (vertical) {
    Rect rect = target_frame;
    rect.left = rect.right + 1;
    rect.right = rect.left + haiku_preferred_width(vertical_bar);
    if (border != BorderStyle::none || horizontal) {
      // extend scrollbar so that it overlaps one pixel with vertical
      // scrollbar
      rect.bottom++;
    }

    if (border != BorderStyle::none) {
      // the scrollbar draws part of the surrounding frame on the left
      rect.top--;
    }

    place_view(vertical_bar, rect);
  }
}

}  // namespace

void ScrollView::do_layout() {
  if (!flags().has(ViewFlag::supports_layout)) {
    return;
  }

  // If the user set a layout, we let the base class version call its
  // hook.
  if (get_layout() != nullptr) {
    View::do_layout();
    return;
  }

  // NewGUI: the target under the bars when they lie over it (18.15)
  if (target_ != nullptr) {
    place_view(target_, to_brect(target_frame(overlay_)));
  }

  align_scroll_bars(horizontal_scroll_bar_, vertical_scroll_bar_, border_,
                    to_brect(target_frame(false)));
}

void ScrollView::all_attached() {
  View::all_attached();
  // the bars ask the window's look, so after they are attached
  update_overlay();
}

void ScrollView::message_received(Message* message) {
  if (message->what == msg_look_changed) {
    update_overlay();
  }
  View::message_received(message);
}

// Where the target lies: Haiku's _InnerFrame(), beside the bars, or with
// \a overlay the whole inside of the border, the bars over it (18.15).
gfx::Rect ScrollView::target_frame(bool overlay) const {
  Rect inner_frame = to_brect(bounds());
  inset_borders(inner_frame, border_, borders_);
  if (overlay) {
    return from_rect(inner_frame);
  }
  const float border_size = border_size_of(border_);
  if (horizontal_scroll_bar_ != nullptr) {
    inner_frame.bottom -= haiku_preferred_height(horizontal_scroll_bar_);
    if (border_size == 0) {
      inner_frame.bottom--;
    }
  }
  if (vertical_scroll_bar_ != nullptr) {
    inner_frame.right -= haiku_preferred_width(vertical_scroll_bar_);
    if (border_size == 0) {
      inner_frame.right--;
    }
  }
  return from_rect(inner_frame);
}

// NewGUI: lays the bars over the target, after it among the children so
// that they are drawn over it, or beside it again (18.15).
void ScrollView::update_overlay() {
  widgets::ScrollBar* bar = vertical_scroll_bar_ != nullptr
                                ? vertical_scroll_bar_
                                : horizontal_scroll_bar_;
  const bool overlay =
      bar != nullptr && target_ != nullptr && bar->is_overlay();
  if (overlay == overlay_) {
    return;
  }
  overlay_ = overlay;
  if (overlay) {
    for (widgets::ScrollBar* scroll_bar :
         {horizontal_scroll_bar_, vertical_scroll_bar_}) {
      if (scroll_bar != nullptr) {
        (void)add_child(scroll_bar->remove_self());
      }
    }
  }
  if (target_ != nullptr) {
    place_view(target_, to_brect(target_frame(overlay)));
  }
  align_scroll_bars(horizontal_scroll_bar_, vertical_scroll_bar_, border_,
                    to_brect(target_frame(false)));
  invalidate();
}

void ScrollView::init(std::unique_ptr<View> target, bool horizontal,
                      bool vertical) {
  // target_ names a child: it is set once the target is one
  View* const new_target = target.get();
  target_ = nullptr;
  horizontal_scroll_bar_ = nullptr;
  vertical_scroll_bar_ = nullptr;
  highlighted_ = false;
  borders_ = look::all_borders;

  set_view_color(look::ColorRole::panel_background);

  if (horizontal) {
    horizontal_scroll_bar_ = dynamic_cast<widgets::ScrollBar*>(
        add_child(std::make_unique<widgets::ScrollBar>(
            gfx::Rect{0, 0, 15, 15}, "_HSB_", new_target, 0.0F, 1000.0F,
            layout::Orientation::horizontal)));
  }

  if (vertical) {
    vertical_scroll_bar_ = dynamic_cast<widgets::ScrollBar*>(
        add_child(std::make_unique<widgets::ScrollBar>(
            gfx::Rect{0, 0, 15, 15}, "_VSB_", new_target, 0.0F, 1000.0F,
            layout::Orientation::vertical)));
  }

  if (!flags().has(ViewFlag::supports_layout)) {
    const Rect frame =
        compute_frame(new_target != nullptr ? to_brect(new_target->frame())
                                            : Rect(0, 0, 16, 16),
                      horizontal_scroll_bar_, vertical_scroll_bar_, border_,
                      look::all_borders);
    place_view(this, frame);
  }

  Rect target_frame;
  if (new_target != nullptr) {
    // layout target and add it
    new_target->targeted_by_scroll_view(this);
    new_target->move_to({0, 0});

    if (border_ != BorderStyle::none) {
      new_target->move_by(border_size_of(border_), border_size_of(border_));
    }

    target_ = add_child(std::move(target));
    target_frame = to_brect(new_target->frame());
  } else {
    // no target specified
    target_frame = to_brect(bounds());
    if (horizontal) {
      target_frame.bottom -= haiku_preferred_height(horizontal_scroll_bar_) + 1;
    }
    if (vertical) {
      target_frame.right -= haiku_preferred_width(vertical_scroll_bar_) + 1;
    }
    if (border_ == BorderStyle::fancy) {
      target_frame.bottom--;
      target_frame.right--;
    }
  }

  align_scroll_bars(horizontal_scroll_bar_, vertical_scroll_bar_, border_,
                    target_frame);
}

void ScrollView::get_accessible_info(
    accessibility::AccessibleInfo* info) const {
  View::get_accessible_info(info);
  if (info != nullptr) {
    info->role = accessibility::AccessibleRole::scroll_view;
  }
}

}  // namespace ngui::widgets
