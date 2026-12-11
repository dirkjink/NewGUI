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

namespace ngui {

namespace {

constexpr float kMinBorderLength = 5.0f;

}  // namespace

BSeparatorView::BSeparatorView(BOrientation orientation, BBorderStyle border)
    : BView(std::string_view{},
            BViewFlag::WillDraw | BViewFlag::FullUpdateOnResize) {
  _Init({}, nullptr, orientation,
        {BHorizontalAlignment::Center, BVerticalAlignment::Middle}, border);
}

BSeparatorView::BSeparatorView(std::string_view name, std::string_view label,
                               BOrientation orientation, BBorderStyle border,
                               BAlignment alignment)
    : BView(name, BViewFlag::WillDraw | BViewFlag::FullUpdateOnResize) {
  _Init(label, nullptr, orientation, alignment, border);
}

BSeparatorView::BSeparatorView(std::string_view name,
                               std::unique_ptr<BView> labelView,
                               BOrientation orientation, BBorderStyle border,
                               BAlignment alignment)
    : BView(name, BViewFlag::WillDraw | BViewFlag::FullUpdateOnResize) {
  _Init({}, std::move(labelView), orientation, alignment, border);
}

BSeparatorView::BSeparatorView(std::string_view label, BOrientation orientation,
                               BBorderStyle border, BAlignment alignment)
    : BView(std::string_view{},
            BViewFlag::WillDraw | BViewFlag::FullUpdateOnResize) {
  _Init(label, nullptr, orientation, alignment, border);
}

BSeparatorView::BSeparatorView(std::unique_ptr<BView> labelView,
                               BOrientation orientation, BBorderStyle border,
                               BAlignment alignment)
    : BView(std::string_view{},
            BViewFlag::WillDraw | BViewFlag::FullUpdateOnResize) {
  _Init({}, std::move(labelView), orientation, alignment, border);
}

BSeparatorView::~BSeparatorView() = default;

void BSeparatorView::Draw(look::DrawContext& context) {
  gfx::Color bgColor = context.palette.get(look::ColorRole::panel_background);
  if (BView* parent = Parent()) {
    if (parent->ViewColor().has_value()) {
      bgColor = *parent->ViewColor();
    }
  }

  gfx::Canvas& canvas = context.canvas;
  const gfx::Rect labelBounds = _LabelBounds();
  const bool hasLabel = !labelBounds.is_empty();

  gfx::Rect bounds = Bounds();
  const float borderSize = _BorderSize();
  if (borderSize > 0.0f) {
    canvas.save();
    if (hasLabel) {
      canvas.clip_out_rect(labelBounds);
    }
    if (fOrientation == BOrientation::Horizontal) {
      bounds.y0 = std::floor((bounds.y0 + bounds.y1 - borderSize) / 2);
      bounds.y1 = bounds.y0 + borderSize;
      Look().draw_border(context, bounds, bgColor, fBorder, {},
                         look::Border::top);
    } else {
      bounds.x0 = std::floor((bounds.x0 + bounds.x1 - borderSize) / 2);
      bounds.x1 = bounds.x0 + borderSize;
      Look().draw_border(context, bounds, bgColor, fBorder, {},
                         look::Border::left);
    }
    canvas.restore();
  }

  if (!fLabel.empty()) {
    const text::FontHeight fontHeight =
        detail::ViewText::Height(context.font, context.text, _FontRole());
    const gfx::Paint paint{
        .color = context.palette.get(look::ColorRole::panel_text)};
    const text::ShapedText shaped = detail::ViewText::Shape(
        context.font, context.text, fLabel, _FontRole());
    shaped.draw(canvas,
                {labelBounds.x0, labelBounds.y0 + std::ceil(fontHeight.ascent)},
                paint);
  }
}

void BSeparatorView::GetPreferredSize(float* _width, float* _height) {
  float width = 0.0f;
  float height = 0.0f;

  if (fLabelView != nullptr) {
    fLabelView->GetPreferredSize(&width, &height);
  } else if (!fLabel.empty()) {
    const text::TextSystem& text = text::TextSystem::get_default();
    width = detail::ViewText::Width(_OwnFont(), text, fLabel, _FontRole());
    const text::FontHeight fontHeight =
        detail::ViewText::Height(_OwnFont(), text, _FontRole());
    // NewGUI: a pixel count
    height = std::ceil(fontHeight.ascent) + std::ceil(fontHeight.descent) + 1;
    // NewGUI: not swapped for a vertical line, the label stays upright
  }

  const float borderSize = _BorderSize();

  // Add some room for the border
  if (fOrientation == BOrientation::Horizontal) {
    width += kMinBorderLength * 2.0f;
    height = std::max(height, borderSize);
  } else {
    height += kMinBorderLength * 2.0f;
    width = std::max(width, borderSize);
  }

  if (_width != nullptr) {
    *_width = width;
  }

  if (_height != nullptr) {
    *_height = height;
  }
}

gfx::Size BSeparatorView::MinSize() {
  gfx::Size size;
  GetPreferredSize(&size.w, &size.h);
  return layout::LayoutUtils::compose_size(ExplicitMinSize(), size);
}

gfx::Size BSeparatorView::MaxSize() {
  gfx::Size size(MinSize());
  if (fOrientation == BOrientation::Horizontal) {
    size.w = layout::size_unlimited;
  } else {
    size.h = layout::size_unlimited;
  }

  return layout::LayoutUtils::compose_size(ExplicitMaxSize(), size);
}

gfx::Size BSeparatorView::PreferredSize() {
  gfx::Size size;
  GetPreferredSize(&size.w, &size.h);

  return layout::LayoutUtils::compose_size(ExplicitPreferredSize(), size);
}

void BSeparatorView::SetOrientation(BOrientation orientation) {
  if (orientation == fOrientation) {
    return;
  }

  fOrientation = orientation;

  // NewGUI: the label stays upright (Haiku rotates the font by 90 degrees)

  Invalidate();
  InvalidateLayout();
}

BOrientation BSeparatorView::Orientation() const { return fOrientation; }

void BSeparatorView::SetAlignment(BAlignment alignment) {
  if (alignment == fAlignment) {
    return;
  }

  fAlignment = alignment;

  Invalidate();
  InvalidateLayout();
}

BAlignment BSeparatorView::Alignment() const { return fAlignment; }

void BSeparatorView::SetBorderStyle(BBorderStyle border) {
  if (border == fBorder) {
    return;
  }

  fBorder = border;

  Invalidate();
}

BBorderStyle BSeparatorView::BorderStyle() const { return fBorder; }

void BSeparatorView::SetLabel(std::string_view label) {
  if (fLabel == label) {
    return;
  }

  fLabel = label;

  Invalidate();
  InvalidateLayout();
}

std::unique_ptr<BView> BSeparatorView::SetLabel(
    std::unique_ptr<BView> labelView) {
  if (fLabelView == labelView.get()) {
    return labelView;
  }

  std::unique_ptr<BView> previous;
  if (fLabelView != nullptr) {
    previous = RemoveChild(fLabelView);
  }

  fLabelView = labelView.get();

  if (fLabelView != nullptr) {
    AddChild(std::move(labelView));
  }

  InvalidateLayout();
  return previous;
}

const std::string& BSeparatorView::Label() const { return fLabel; }

BView* BSeparatorView::LabelView() const { return fLabelView; }

// #pragma mark - accessibility

void BSeparatorView::GetAccessibleInfo(
    accessibility::AccessibleInfo* info) const {
  BView::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  if (fLabel.empty()) {
    info->role = accessibility::AccessibleRole::none;
    return;
  }
  info->role = accessibility::AccessibleRole::label;
  if (info->name.empty()) {
    info->name = fLabel;
  }
}

// #pragma mark - protected/private

void BSeparatorView::DoLayout() {
  BView::DoLayout();

  if (fLabelView == nullptr) {
    return;
  }

  const gfx::Rect bounds = _MaxLabelBounds();
  const gfx::Rect frame = layout::LayoutUtils::align_in_frame(
      bounds, fLabelView->MaxSize(), fAlignment);

  fLabelView->MoveTo({frame.x0, frame.y0});
  fLabelView->ResizeTo(frame.width(), frame.height());
}

void BSeparatorView::_Init(std::string_view label,
                           std::unique_ptr<BView> labelView,
                           BOrientation orientation, BAlignment alignment,
                           BBorderStyle border) {
  fLabel.clear();
  fLabelView = nullptr;

  fOrientation = BOrientation::Horizontal;
  fAlignment = alignment;
  fBorder = border;

  // Haiku's SetFont(be_bold_font): the bold role while the program sets no
  // font
  _SetFontRole(text::FontRole::bold);
  SetViewColor(std::nullopt);

  SetLabel(label);
  (void)SetLabel(std::move(labelView));
  SetOrientation(orientation);
}

float BSeparatorView::_BorderSize() const {
  // TODO: Get these values from the BControlLook class.
  switch (fBorder) {
    case BBorderStyle::Plain:
      return 1.0f;

    case BBorderStyle::Fancy:
      return 2.0f;

    case BBorderStyle::None:
    default:
      return 0.0f;
  }
}

gfx::Rect BSeparatorView::_MaxLabelBounds() const {
  gfx::Rect bounds = Bounds();
  if (fOrientation == BOrientation::Horizontal) {
    bounds.inset_by(kMinBorderLength, 0.0f);
  } else {
    bounds.inset_by(0.0f, kMinBorderLength);
  }

  return bounds;
}

// The part of Draw() that places the label: the label view's frame, or the
// string's box by the alignment (NewGUI: a separate method).
gfx::Rect BSeparatorView::_LabelBounds() const {
  if (fLabelView != nullptr) {
    return fLabelView->Frame();
  }
  if (fLabel.empty()) {
    return {0, 0, 0, 0};
  }

  gfx::Rect labelBounds = _MaxLabelBounds();
  const text::TextSystem& text = text::TextSystem::get_default();
  const float labelWidth =
      detail::ViewText::Width(_OwnFont(), text, fLabel, _FontRole());
  if (fOrientation == BOrientation::Horizontal) {
    switch (fAlignment.horizontal) {
      case BHorizontalAlignment::Left:
      default:
        labelBounds.x1 = labelBounds.x0 + labelWidth;
        break;

      case BHorizontalAlignment::Right:
        labelBounds.x0 = labelBounds.x1 - labelWidth;
        break;

      case BHorizontalAlignment::Center:
        labelBounds.x0 =
            std::floor((labelBounds.x0 + labelBounds.x1 - labelWidth) / 2);
        labelBounds.x1 = labelBounds.x0 + labelWidth;
        break;
    }
  } else {
    // NewGUI: upright, centered on the line, one line high
    const text::FontHeight fontHeight =
        detail::ViewText::Height(_OwnFont(), text, _FontRole());
    const float labelHeight =
        std::ceil(fontHeight.ascent) + std::ceil(fontHeight.descent) + 1;
    switch (fAlignment.vertical) {
      case BVerticalAlignment::Top:
      default:
        labelBounds.y1 = labelBounds.y0 + labelHeight;
        break;

      case BVerticalAlignment::Bottom:
        labelBounds.y0 = labelBounds.y1 - labelHeight;
        break;

      case BVerticalAlignment::Middle:
        labelBounds.y0 =
            std::floor((labelBounds.y0 + labelBounds.y1 - labelHeight) / 2);
        labelBounds.y1 = labelBounds.y0 + labelHeight;
        break;
    }
    labelBounds.x0 =
        std::floor((labelBounds.x0 + labelBounds.x1 - labelWidth) / 2);
    labelBounds.x1 = labelBounds.x0 + labelWidth;
  }
  return labelBounds;
}

}  // namespace ngui
