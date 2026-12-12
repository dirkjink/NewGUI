/*
 * Copyright 2004-2015, Axel Dörfler, axeld@pinc-software.de.
 * Copyright 2009 Stephan Aßmus, superstippi@gmx.de.
 * Copyright 2014-2015 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/ScrollView.cpp (commit
 * b1d497bb69), without archiving and scripting. NewGUI (see ScrollView.h):
 * - The geometry is Haiku's: computed with inclusive rectangles and
 *   Haiku's sizes (compat::BRect, pixels - 1) and converted where views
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

#include <algorithm>

#include <libngui/app_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/window.hpp>

#include <libngui/compat/private/compat_view.hpp>

namespace ngui::widgets {

using compat::BRect;
using compat::FromBRect;

namespace {

constexpr float fancy_border_size = 2;
constexpr float plain_border_size = 1;

BRect to_brect(const gfx::Rect& rect) {
  return BRect(rect.x0, rect.y0, rect.x1 - 1, rect.y1 - 1);
}

// Haiku's sizes (pixels - 1) of a view.
float haiku_preferred_width(widgets::ScrollBar* bar) {
  return bar->PreferredSize().w - 1;
}

float haiku_preferred_height(widgets::ScrollBar* bar) {
  return bar->PreferredSize().h - 1;
}

// Moves \a view to the inclusive \a rect and makes it as large.
void place_view(BView* view, const BRect& rect) {
  view->MoveTo({rect.left, rect.top});
  view->ResizeTo(rect.Width() + 1, rect.Height() + 1);
}

/*! This method returns the size of the specified border.
 */
float border_size_of(BBorderStyle border) {
  if (border == BBorderStyle::Fancy) {
    return fancy_border_size;
  }
  if (border == BBorderStyle::Plain) {
    return plain_border_size;
  }

  return 0;
}

void inset_borders(BRect& frame, BBorderStyle border, look::BorderFlags borders,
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

/*! This static method is used to calculate the frame that the
    scroll_view will cover depending on the frame of its target
    and which border style is used.
    It is used in the constructor and at other places.
*/
BRect compute_frame(BRect frame, widgets::ScrollBar* horizontal,
                    widgets::ScrollBar* vertical, BBorderStyle border,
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
    const float min_height = vertical->MinSize().h - 1;
    if (frame.Height() > 0 && frame.Height() < min_height) {
      frame.bottom += min_height - frame.Height();
    }
  }
  if (horizontal != nullptr) {
    const float min_width = horizontal->MinSize().w - 1;
    if (frame.Width() > 0 && frame.Width() < min_width) {
      frame.right += min_width - frame.Width();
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

/*! This method changes the "flags" argument as passed on to
    the BView constructor.
*/
BViewFlags modify_flags(BViewFlags flags, BView* target, BBorderStyle border) {
  if (target != nullptr && target->Flags().has(BViewFlag::SupportsLayout) &&
      !target->Flags().has(BViewFlag::ScrollViewAware)) {
    flags |= BViewFlag::FrameEvents;
  }

  // We either need B_FULL_UPDATE_ON_RESIZE or B_FRAME_EVENTS if we have
  // to draw a border.
  if (border != BBorderStyle::None) {
    flags |= BViewFlag::WillDraw;
    if (!flags.has(BViewFlag::FullUpdateOnResize)) {
      flags |= BViewFlag::FrameEvents;
    }
  }

  return flags;
}

}  // namespace

ScrollView::ScrollView(std::string_view name, std::unique_ptr<BView> target,
                       BResizingMode resizing_mode, BViewFlags flags,
                       bool horizontal, bool vertical, BBorderStyle border)
    : BView(gfx::Rect{}, name, resizing_mode,
            modify_flags(flags, target.get(), border)),
      border_(border) {
  init(std::move(target), horizontal, vertical);
}

ScrollView::ScrollView(std::string_view name, std::unique_ptr<BView> target,
                       BViewFlags flags, bool horizontal, bool vertical,
                       BBorderStyle border)
    : BView(name, modify_flags(flags, target.get(), border)), border_(border) {
  init(std::move(target), horizontal, vertical);
}

ScrollView::~ScrollView() {}

// #pragma mark - Hook methods

void ScrollView::Draw(look::DrawContext& context) {
  look::ControlStateFlags flags;
  if (highlighted_ && Window() != nullptr && Window()->IsActive()) {
    flags |= look::ControlState::focused;
  }

  gfx::Rect rect(Bounds());
  const gfx::Color base =
      context.palette.get(look::ColorRole::panel_background);

  gfx::Rect vertical_scroll_bar_frame{0, 0, 0, 0};
  if (vertical_scroll_bar_) {
    vertical_scroll_bar_frame = vertical_scroll_bar_->Frame();
  }

  gfx::Rect horizontal_scroll_bar_frame{0, 0, 0, 0};
  if (horizontal_scroll_bar_) {
    horizontal_scroll_bar_frame = horizontal_scroll_bar_->Frame();
  }

  Look().draw_scroll_view_frame(context, rect, vertical_scroll_bar_frame,
                                horizontal_scroll_bar_frame, base, border_,
                                flags, borders_);
}

void ScrollView::FrameResized(float new_width, float new_height) {
  BView::FrameResized(new_width, new_height);

  const BRect bounds = to_brect(Bounds());

  if (target_ != nullptr && target_->Flags().has(BViewFlag::SupportsLayout) &&
      !target_->Flags().has(BViewFlag::ScrollViewAware)) {
    // NewGUI: Haiku's size (pixels - 1)
    const gfx::Size preferred = target_->PreferredSize();
    const gfx::Size size{preferred.w - 1, preferred.h - 1};
    const float font_size =
        text::TextSystem::get_default().font_size(text::FontRole::plain);
    if (horizontal_scroll_bar_ != nullptr) {
      float delta = size.w - bounds.Width(),
            proportion = bounds.Width() / size.w;
      if (delta < 0) {
        delta = 0;
      }

      horizontal_scroll_bar_->set_range(0, delta);
      horizontal_scroll_bar_->set_steps(font_size * 1.33f, bounds.Width());
      horizontal_scroll_bar_->set_proportion(proportion);
    }
    if (vertical_scroll_bar_ != nullptr) {
      float delta = size.h - bounds.Height(),
            proportion = bounds.Height() / size.h;
      if (delta < 0) {
        delta = 0;
      }

      vertical_scroll_bar_->set_range(0, delta);
      vertical_scroll_bar_->set_steps(font_size * 1.33f, bounds.Height());
      vertical_scroll_bar_->set_proportion(proportion);
    }
  }

  // NewGUI: the whole view is recorded anew (11.4).
  if (border_ != BBorderStyle::None) {
    Invalidate();
  }
}

void ScrollView::WindowActivated(bool active) {
  if (highlighted_) {
    Invalidate();
  }

  BView::WindowActivated(active);
}

// #pragma mark - Size methods

void ScrollView::GetPreferredSize(float* width, float* height) {
  gfx::Size size = PreferredSize();

  if (width) {
    *width = size.w;
  }

  if (height) {
    *height = size.h;
  }
}

void ScrollView::ResizeToPreferred() {
  if (Window() == nullptr) {
    return;
  }
  BView::ResizeToPreferred();
}

namespace {

// Haiku's _ComputeSize(): the size of the scroll view for a target of
// \a target_size; both are Haiku's sizes.
gfx::Size compute_size(gfx::Size target_size, widgets::ScrollBar* horizontal,
                       widgets::ScrollBar* vertical, BBorderStyle border,
                       look::BorderFlags borders) {
  BRect frame = compute_frame(BRect(0, 0, target_size.w, target_size.h),
                              horizontal, vertical, border, borders);

  return {frame.Width(), frame.Height()};
}

// From Haiku's size to a pixel count, unlimited sizes kept.
gfx::Size pixel_count(gfx::Size size) {
  return {std::min(size.w + 1, layout::size_unlimited),
          std::min(size.h + 1, layout::size_unlimited)};
}

}  // namespace

gfx::Size ScrollView::MinSize() {
  const gfx::Size target =
      target_ != nullptr
          ? gfx::Size{target_->MinSize().w - 1, target_->MinSize().h - 1}
          : gfx::Size{16, 16};
  gfx::Size size = pixel_count(compute_size(
      target, horizontal_scroll_bar_, vertical_scroll_bar_, border_, borders_));

  return layout::LayoutUtils::compose_size(ExplicitMinSize(), size);
}

gfx::Size ScrollView::MaxSize() {
  const gfx::Size target =
      target_ != nullptr
          ? gfx::Size{target_->MaxSize().w - 1, target_->MaxSize().h - 1}
          : gfx::Size{layout::size_unlimited, layout::size_unlimited};
  gfx::Size size = pixel_count(compute_size(
      target, horizontal_scroll_bar_, vertical_scroll_bar_, border_, borders_));

  return layout::LayoutUtils::compose_size(ExplicitMaxSize(), size);
}

gfx::Size ScrollView::PreferredSize() {
  const gfx::Size target = target_ != nullptr
                               ? gfx::Size{target_->PreferredSize().w - 1,
                                           target_->PreferredSize().h - 1}
                               : gfx::Size{32, 32};
  gfx::Size size = pixel_count(compute_size(
      target, horizontal_scroll_bar_, vertical_scroll_bar_, border_, borders_));

  return layout::LayoutUtils::compose_size(ExplicitPreferredSize(), size);
}

// #pragma mark - ScrollView methods

widgets::ScrollBar* ScrollView::ScrollBar(BOrientation direction) const {
  if (direction == BOrientation::Horizontal) {
    return horizontal_scroll_bar_;
  }

  return vertical_scroll_bar_;
}

void ScrollView::set_border(BBorderStyle border) {
  if (border_ == border) {
    return;
  }

  if (Flags().has(BViewFlag::SupportsLayout)) {
    border_ = border;
    SetFlags(modify_flags(Flags(), target_, border));

    DoLayout();
    Invalidate();
    return;
  }

  float offset = border_size_of(border_) - border_size_of(border);
  float resize = 2 * offset;

  float horizontal_gap = 0, vertical_gap = 0;
  float change = 0;
  if (border == BBorderStyle::None || border_ == BBorderStyle::None) {
    if (horizontal_scroll_bar_ != nullptr) {
      vertical_gap = border != BBorderStyle::None ? 1.0f : -1.0f;
    }
    if (vertical_scroll_bar_ != nullptr) {
      horizontal_gap = border != BBorderStyle::None ? 1.0f : -1.0f;
    }

    change = border != BBorderStyle::None ? -1.0f : 1.0f;
    if (horizontal_scroll_bar_ == nullptr || vertical_scroll_bar_ == nullptr) {
      change *= 2;
    }
  }

  border_ = border;

  BResizingMode saved_resizing_mode;
  if (target_ != nullptr) {
    saved_resizing_mode = target_->ResizingMode();
    target_->SetResizingMode(kFollowLeftTop);
  }

  MoveBy(offset, offset);
  ResizeBy(-resize - horizontal_gap, -resize - vertical_gap);

  if (target_ != nullptr) {
    target_->MoveBy(-offset, -offset);
    target_->SetResizingMode(saved_resizing_mode);
  }

  if (horizontal_scroll_bar_ != nullptr) {
    horizontal_scroll_bar_->MoveBy(-offset - vertical_gap,
                                   offset + vertical_gap);
    horizontal_scroll_bar_->ResizeBy(resize + horizontal_gap - change, 0);
  }
  if (vertical_scroll_bar_ != nullptr) {
    vertical_scroll_bar_->MoveBy(offset + horizontal_gap,
                                 -offset - horizontal_gap);
    vertical_scroll_bar_->ResizeBy(0, resize + vertical_gap - change);
  }

  SetFlags(modify_flags(Flags(), target_, border));
}

BBorderStyle ScrollView::border() const { return border_; }

void ScrollView::set_borders(look::BorderFlags borders) {
  if (borders_ == borders || !Flags().has(BViewFlag::SupportsLayout)) {
    return;
  }

  borders_ = borders;
  DoLayout();
  Invalidate();
}

look::BorderFlags ScrollView::borders() const { return borders_; }

std::expected<void, Error> ScrollView::set_border_highlighted(bool highlight) {
  if (highlighted_ == highlight) {
    return {};
  }

  if (border_ != BBorderStyle::Fancy) {
    // highlighting only works for B_FANCY_BORDER
    return std::unexpected(Error{ErrorCode::not_supported,
                                 "only a fancy border can be highlighted"});
  }

  highlighted_ = highlight;

  if (horizontal_scroll_bar_ != nullptr) {
    horizontal_scroll_bar_->set_border_highlighted(highlight);
  }
  if (vertical_scroll_bar_ != nullptr) {
    vertical_scroll_bar_->set_border_highlighted(highlight);
  }

  Invalidate();

  return {};
}

bool ScrollView::is_border_highlighted() const { return highlighted_; }

std::unique_ptr<BView> ScrollView::set_target(std::unique_ptr<BView> target) {
  if (target_ == target.get()) {
    return nullptr;
  }

  std::unique_ptr<BView> old;
  if (target_ != nullptr) {
    target_->TargetedByScrollView(nullptr);
    old = RemoveChild(target_);
    // we are not supposed to delete the view
  }

  target_ = target.get();
  if (horizontal_scroll_bar_ != nullptr) {
    horizontal_scroll_bar_->set_target(target_);
  }
  if (vertical_scroll_bar_ != nullptr) {
    vertical_scroll_bar_->set_target(target_);
  }

  if (target != nullptr) {
    float border_size = border_size_of(border_);
    target_->MoveTo({borders_.has(look::Border::left) ? border_size : 0,
                     borders_.has(look::Border::top) ? border_size : 0});

    // Haiku's _InnerFrame()
    BRect inner_frame = to_brect(Bounds());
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
    target_->ResizeTo(inner_frame.Width() + 1, inner_frame.Height() + 1);
    target_->TargetedByScrollView(this);
    AddChild(std::move(target), ChildAt(0));
    // This way, we are making sure that the target will
    // be added top most in the list (which is important
    // for unarchiving)
  }

  SetFlags(modify_flags(Flags(), target_, border_));

  return old;
}

BView* ScrollView::target() const { return target_; }

//	#pragma mark - Protected methods

void ScrollView::LayoutInvalidated(bool /* descendants*/) {}

namespace {

// Haiku's _AlignScrollBars().
void align_scroll_bars(widgets::ScrollBar* horizontal_bar,
                       widgets::ScrollBar* vertical_bar, BBorderStyle border,
                       BRect target_frame) {
  const bool horizontal = horizontal_bar != nullptr;
  const bool vertical = vertical_bar != nullptr;
  if (horizontal) {
    BRect rect = target_frame;
    rect.top = rect.bottom + 1;
    rect.bottom = rect.top + haiku_preferred_height(horizontal_bar);
    if (border != BBorderStyle::None || vertical) {
      // extend scrollbar so that it overlaps one pixel with vertical
      // scrollbar
      rect.right++;
    }

    if (border != BBorderStyle::None) {
      // the scrollbar draws part of the surrounding frame on the left
      rect.left--;
    }

    place_view(horizontal_bar, rect);
  }

  if (vertical) {
    BRect rect = target_frame;
    rect.left = rect.right + 1;
    rect.right = rect.left + haiku_preferred_width(vertical_bar);
    if (border != BBorderStyle::None || horizontal) {
      // extend scrollbar so that it overlaps one pixel with vertical
      // scrollbar
      rect.bottom++;
    }

    if (border != BBorderStyle::None) {
      // the scrollbar draws part of the surrounding frame on the left
      rect.top--;
    }

    place_view(vertical_bar, rect);
  }
}

}  // namespace

void ScrollView::DoLayout() {
  if (!Flags().has(BViewFlag::SupportsLayout)) {
    return;
  }

  // If the user set a layout, we let the base class version call its
  // hook.
  if (GetLayout() != nullptr) {
    BView::DoLayout();
    return;
  }

  // NewGUI: the target under the bars when they lie over it (18.15)
  if (target_ != nullptr) {
    place_view(target_, to_brect(target_frame(overlay_)));
  }

  align_scroll_bars(horizontal_scroll_bar_, vertical_scroll_bar_, border_,
                    to_brect(target_frame(false)));
}

void ScrollView::AllAttached() {
  BView::AllAttached();
  // the bars ask the window's look, so after they are attached
  update_overlay();
}

void ScrollView::message_received(Message* message) {
  if (message->what == msg_look_changed) {
    update_overlay();
  }
  BView::message_received(message);
}

// #pragma mark - Private methods

// Where the target lies: Haiku's _InnerFrame(), beside the bars, or with
// \a overlay the whole inside of the border, the bars over it (18.15).
gfx::Rect ScrollView::target_frame(bool overlay) const {
  BRect inner_frame = to_brect(Bounds());
  inset_borders(inner_frame, border_, borders_);
  if (overlay) {
    return FromBRect(inner_frame);
  }
  float border_size = border_size_of(border_);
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
  return FromBRect(inner_frame);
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
        (void)AddChild(scroll_bar->RemoveSelf());
      }
    }
  }
  place_view(target_, to_brect(target_frame(overlay)));
  align_scroll_bars(horizontal_scroll_bar_, vertical_scroll_bar_, border_,
                    to_brect(target_frame(false)));
  Invalidate();
}

void ScrollView::init(std::unique_ptr<BView> target, bool horizontal,
                      bool vertical) {
  target_ = target.get();
  horizontal_scroll_bar_ = nullptr;
  vertical_scroll_bar_ = nullptr;
  highlighted_ = false;
  borders_ = look::all_borders;

  SetViewUIColor(look::ColorRole::panel_background);

  if (horizontal) {
    horizontal_scroll_bar_ = static_cast<widgets::ScrollBar*>(
        AddChild(std::make_unique<widgets::ScrollBar>(
            gfx::Rect{0, 0, 15, 15}, "_HSB_", target_, 0.0f, 1000.0f,
            BOrientation::Horizontal)));
  }

  if (vertical) {
    vertical_scroll_bar_ = static_cast<widgets::ScrollBar*>(
        AddChild(std::make_unique<widgets::ScrollBar>(
            gfx::Rect{0, 0, 15, 15}, "_VSB_", target_, 0.0f, 1000.0f,
            BOrientation::Vertical)));
  }

  if (!Flags().has(BViewFlag::SupportsLayout)) {
    BRect frame = compute_frame(
        target_ != nullptr ? to_brect(target_->Frame()) : BRect(0, 0, 16, 16),
        horizontal_scroll_bar_, vertical_scroll_bar_, border_,
        look::all_borders);
    place_view(this, frame);
  }

  BRect target_frame;
  if (target_) {
    // layout target and add it
    target_->TargetedByScrollView(this);
    target_->MoveTo({0, 0});

    if (border_ != BBorderStyle::None) {
      target_->MoveBy(border_size_of(border_), border_size_of(border_));
    }

    AddChild(std::move(target));
    target_frame = to_brect(target_->Frame());
  } else {
    // no target specified
    target_frame = to_brect(Bounds());
    if (horizontal) {
      target_frame.bottom -= haiku_preferred_height(horizontal_scroll_bar_) + 1;
    }
    if (vertical) {
      target_frame.right -= haiku_preferred_width(vertical_scroll_bar_) + 1;
    }
    if (border_ == BBorderStyle::Fancy) {
      target_frame.bottom--;
      target_frame.right--;
    }
  }

  align_scroll_bars(horizontal_scroll_bar_, vertical_scroll_bar_, border_,
                    target_frame);
}

// #pragma mark - accessibility

void ScrollView::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  BView::GetAccessibleInfo(info);
  if (info != nullptr) {
    info->role = accessibility::AccessibleRole::scroll_view;
  }
}

}  // namespace ngui::widgets
