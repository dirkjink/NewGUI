/*
 * Copyright 2001-2009, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/SeparatorView.cpp (commit
 * b1d497bb69), without archiving. NewGUI: half-open rectangles and pixel
 * counts (Haiku's sizes plus 1); the label measured and drawn with the
 * bold font of the text system, upright also on a vertical line (Haiku
 * turns it by 90 degrees; the Canvas's quarter-turn glyph runs could, not
 * used yet); with no view color the parent shows through
 * (Haiku: transparent, then filled with the parent's color).
 *
 * Authors (Haiku):
 *      Stephan Aßmus <superstippi@gmx.de>
 *      Ingo Weinhold <ingo_weinhold@gmx.de>
 */

#include <libngui/widgets/separator.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>

#include <libngui/private/view_text.hpp>

namespace ngui::widgets {

namespace {

constexpr float min_border_length = 5.0f;

}  // namespace

Separator::Separator(BOrientation orientation, BBorderStyle border)
    : BView(std::string_view{},
            BViewFlag::WillDraw | BViewFlag::FullUpdateOnResize) {
  init({}, nullptr, orientation,
       {BHorizontalAlignment::Center, BVerticalAlignment::Middle}, border);
}

Separator::Separator(std::string_view name, std::string_view label,
                     BOrientation orientation, BBorderStyle border,
                     BAlignment alignment)
    : BView(name, BViewFlag::WillDraw | BViewFlag::FullUpdateOnResize) {
  init(label, nullptr, orientation, alignment, border);
}

Separator::Separator(std::string_view name, std::unique_ptr<BView> label_view,
                     BOrientation orientation, BBorderStyle border,
                     BAlignment alignment)
    : BView(name, BViewFlag::WillDraw | BViewFlag::FullUpdateOnResize) {
  init({}, std::move(label_view), orientation, alignment, border);
}

Separator::Separator(std::string_view label, BOrientation orientation,
                     BBorderStyle border, BAlignment alignment)
    : BView(std::string_view{},
            BViewFlag::WillDraw | BViewFlag::FullUpdateOnResize) {
  init(label, nullptr, orientation, alignment, border);
}

Separator::Separator(std::unique_ptr<BView> label_view,
                     BOrientation orientation, BBorderStyle border,
                     BAlignment alignment)
    : BView(std::string_view{},
            BViewFlag::WillDraw | BViewFlag::FullUpdateOnResize) {
  init({}, std::move(label_view), orientation, alignment, border);
}

Separator::~Separator() = default;

void Separator::Draw(look::DrawContext& context) {
  gfx::Color bg_color = context.palette.get(look::ColorRole::panel_background);
  if (BView* parent = Parent()) {
    if (parent->ViewColor().has_value()) {
      bg_color = *parent->ViewColor();
    }
  }

  gfx::Canvas& canvas = context.canvas;
  const gfx::Rect label_bounds = this->label_bounds();
  const bool has_label = !label_bounds.is_empty();

  gfx::Rect bounds = Bounds();
  const float border_size = this->border_size();
  if (border_size > 0.0f) {
    canvas.save();
    if (has_label) {
      canvas.clip_out_rect(label_bounds);
    }
    if (orientation_ == BOrientation::Horizontal) {
      bounds.y0 = std::floor((bounds.y0 + bounds.y1 - border_size) / 2);
      bounds.y1 = bounds.y0 + border_size;
      Look().draw_border(context, bounds, bg_color, border_, {},
                         look::Border::top);
    } else {
      bounds.x0 = std::floor((bounds.x0 + bounds.x1 - border_size) / 2);
      bounds.x1 = bounds.x0 + border_size;
      Look().draw_border(context, bounds, bg_color, border_, {},
                         look::Border::left);
    }
    canvas.restore();
  }

  if (!label_.empty()) {
    const text::FontHeight font_height =
        detail::ViewText::Height(context.font, context.text, _FontRole());
    const gfx::Paint paint{
        .color = context.palette.get(look::ColorRole::panel_text)};
    const text::ShapedText shaped = detail::ViewText::Shape(
        context.font, context.text, label_, _FontRole());
    shaped.draw(
        canvas,
        {label_bounds.x0, label_bounds.y0 + std::ceil(font_height.ascent)},
        paint);
  }
}

void Separator::GetPreferredSize(float* width, float* height) {
  float preferred_width = 0.0f;
  float preferred_height = 0.0f;

  if (label_view_ != nullptr) {
    label_view_->GetPreferredSize(&preferred_width, &preferred_height);
  } else if (!label_.empty()) {
    const text::TextSystem& text = text::TextSystem::get_default();
    preferred_width =
        detail::ViewText::Width(_OwnFont(), text, label_, _FontRole());
    const text::FontHeight font_height =
        detail::ViewText::Height(_OwnFont(), text, _FontRole());
    // NewGUI: a pixel count
    preferred_height =
        std::ceil(font_height.ascent) + std::ceil(font_height.descent) + 1;
    // NewGUI: not swapped for a vertical line, the label stays upright
  }

  const float border_size = this->border_size();

  // Add some room for the border
  if (orientation_ == BOrientation::Horizontal) {
    preferred_width += min_border_length * 2.0f;
    preferred_height = std::max(preferred_height, border_size);
  } else {
    preferred_height += min_border_length * 2.0f;
    preferred_width = std::max(preferred_width, border_size);
  }

  if (width != nullptr) {
    *width = preferred_width;
  }

  if (height != nullptr) {
    *height = preferred_height;
  }
}

gfx::Size Separator::MinSize() {
  gfx::Size size;
  GetPreferredSize(&size.w, &size.h);
  return layout::LayoutUtils::compose_size(ExplicitMinSize(), size);
}

gfx::Size Separator::MaxSize() {
  gfx::Size size(MinSize());
  if (orientation_ == BOrientation::Horizontal) {
    size.w = layout::size_unlimited;
  } else {
    size.h = layout::size_unlimited;
  }

  return layout::LayoutUtils::compose_size(ExplicitMaxSize(), size);
}

gfx::Size Separator::PreferredSize() {
  gfx::Size size;
  GetPreferredSize(&size.w, &size.h);

  return layout::LayoutUtils::compose_size(ExplicitPreferredSize(), size);
}

void Separator::set_orientation(BOrientation orientation) {
  if (orientation == orientation_) {
    return;
  }

  orientation_ = orientation;

  // NewGUI: the label stays upright (Haiku rotates the font by 90 degrees)

  Invalidate();
  InvalidateLayout();
}

BOrientation Separator::orientation() const { return orientation_; }

void Separator::set_alignment(BAlignment alignment) {
  if (alignment == alignment_) {
    return;
  }

  alignment_ = alignment;

  Invalidate();
  InvalidateLayout();
}

BAlignment Separator::alignment() const { return alignment_; }

void Separator::set_border_style(BBorderStyle border) {
  if (border == border_) {
    return;
  }

  border_ = border;

  Invalidate();
}

BBorderStyle Separator::border_style() const { return border_; }

void Separator::set_label(std::string_view label) {
  if (label_ == label) {
    return;
  }

  label_ = label;

  Invalidate();
  InvalidateLayout();
}

std::unique_ptr<BView> Separator::set_label(std::unique_ptr<BView> label_view) {
  if (label_view_ == label_view.get()) {
    return label_view;
  }

  std::unique_ptr<BView> previous;
  if (label_view_ != nullptr) {
    previous = RemoveChild(label_view_);
  }

  label_view_ = label_view.get();

  if (label_view_ != nullptr) {
    AddChild(std::move(label_view));
  }

  InvalidateLayout();
  return previous;
}

const std::string& Separator::label() const { return label_; }

BView* Separator::label_view() const { return label_view_; }

// #pragma mark - accessibility

void Separator::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  BView::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  if (label_.empty()) {
    info->role = accessibility::AccessibleRole::none;
    return;
  }
  info->role = accessibility::AccessibleRole::label;
  if (info->name.empty()) {
    info->name = label_;
  }
}

// #pragma mark - protected/private

void Separator::DoLayout() {
  BView::DoLayout();

  if (label_view_ == nullptr) {
    return;
  }

  const gfx::Rect bounds = max_label_bounds();
  const gfx::Rect frame = layout::LayoutUtils::align_in_frame(
      bounds, label_view_->MaxSize(), alignment_);

  label_view_->MoveTo({frame.x0, frame.y0});
  label_view_->ResizeTo(frame.width(), frame.height());
}

void Separator::init(std::string_view label, std::unique_ptr<BView> label_view,
                     BOrientation orientation, BAlignment alignment,
                     BBorderStyle border) {
  label_.clear();
  label_view_ = nullptr;

  orientation_ = BOrientation::Horizontal;
  alignment_ = alignment;
  border_ = border;

  // Haiku's SetFont(be_bold_font): the bold role while the program sets no
  // font
  _SetFontRole(text::FontRole::bold);
  SetViewColor(std::nullopt);

  set_label(label);
  (void)set_label(std::move(label_view));
  set_orientation(orientation);
}

float Separator::border_size() const {
  // TODO: Get these values from the BControlLook class.
  switch (border_) {
    case BBorderStyle::Plain:
      return 1.0f;

    case BBorderStyle::Fancy:
      return 2.0f;

    case BBorderStyle::None:
    default:
      return 0.0f;
  }
}

gfx::Rect Separator::max_label_bounds() const {
  gfx::Rect bounds = Bounds();
  if (orientation_ == BOrientation::Horizontal) {
    bounds.inset_by(min_border_length, 0.0f);
  } else {
    bounds.inset_by(0.0f, min_border_length);
  }

  return bounds;
}

// The part of Draw() that places the label: the label view's frame, or the
// string's box by the alignment (NewGUI: a separate method).
gfx::Rect Separator::label_bounds() const {
  if (label_view_ != nullptr) {
    return label_view_->Frame();
  }
  if (label_.empty()) {
    return {0, 0, 0, 0};
  }

  gfx::Rect label_bounds = max_label_bounds();
  const text::TextSystem& text = text::TextSystem::get_default();
  const float label_width =
      detail::ViewText::Width(_OwnFont(), text, label_, _FontRole());
  if (orientation_ == BOrientation::Horizontal) {
    switch (alignment_.horizontal) {
      case BHorizontalAlignment::Left:
      default:
        label_bounds.x1 = label_bounds.x0 + label_width;
        break;

      case BHorizontalAlignment::Right:
        label_bounds.x0 = label_bounds.x1 - label_width;
        break;

      case BHorizontalAlignment::Center:
        label_bounds.x0 =
            std::floor((label_bounds.x0 + label_bounds.x1 - label_width) / 2);
        label_bounds.x1 = label_bounds.x0 + label_width;
        break;
    }
  } else {
    // NewGUI: upright, centered on the line, one line high
    const text::FontHeight font_height =
        detail::ViewText::Height(_OwnFont(), text, _FontRole());
    const float label_height =
        std::ceil(font_height.ascent) + std::ceil(font_height.descent) + 1;
    switch (alignment_.vertical) {
      case BVerticalAlignment::Top:
      default:
        label_bounds.y1 = label_bounds.y0 + label_height;
        break;

      case BVerticalAlignment::Bottom:
        label_bounds.y0 = label_bounds.y1 - label_height;
        break;

      case BVerticalAlignment::Middle:
        label_bounds.y0 =
            std::floor((label_bounds.y0 + label_bounds.y1 - label_height) / 2);
        label_bounds.y1 = label_bounds.y0 + label_height;
        break;
    }
    label_bounds.x0 =
        std::floor((label_bounds.x0 + label_bounds.x1 - label_width) / 2);
    label_bounds.x1 = label_bounds.x0 + label_width;
  }
  return label_bounds;
}

}  // namespace ngui::widgets
