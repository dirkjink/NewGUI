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

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/private/view_text.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <utility>

namespace ngui::widgets {

namespace {

constexpr float min_border_length = 5.0F;

}  // namespace

Separator::Separator(layout::Orientation orientation, BorderStyle border)
    : View(std::string_view{},
           ViewFlag::will_draw | ViewFlag::full_update_on_resize) {
  init({}, nullptr, orientation,
       {.horizontal = layout::HorizontalAlignment::center,
        .vertical = layout::VerticalAlignment::middle},
       border);
}

Separator::Separator(std::string_view name, std::string_view label,
                     layout::Orientation orientation, BorderStyle border,
                     layout::Alignment alignment)
    : View(name, ViewFlag::will_draw | ViewFlag::full_update_on_resize) {
  init(label, nullptr, orientation, alignment, border);
}

Separator::Separator(std::string_view name, std::unique_ptr<View> label_view,
                     layout::Orientation orientation, BorderStyle border,
                     layout::Alignment alignment)
    : View(name, ViewFlag::will_draw | ViewFlag::full_update_on_resize) {
  init({}, std::move(label_view), orientation, alignment, border);
}

Separator::Separator(std::string_view label, layout::Orientation orientation,
                     BorderStyle border, layout::Alignment alignment)
    : View(std::string_view{},
           ViewFlag::will_draw | ViewFlag::full_update_on_resize) {
  init(label, nullptr, orientation, alignment, border);
}

Separator::Separator(std::unique_ptr<View> label_view,
                     layout::Orientation orientation, BorderStyle border,
                     layout::Alignment alignment)
    : View(std::string_view{},
           ViewFlag::will_draw | ViewFlag::full_update_on_resize) {
  init({}, std::move(label_view), orientation, alignment, border);
}

void Separator::draw(look::DrawContext& context) {
  gfx::Color bg_color = context.palette.get(look::ColorRole::panel_background);
  if (View* parent = this->parent()) {
    if (parent->view_color().has_value()) {
      bg_color = *parent->view_color();
    }
  }

  gfx::Canvas& canvas = context.canvas;
  const gfx::Rect label_bounds = this->label_bounds();
  const bool has_label = !label_bounds.is_empty();

  gfx::Rect bounds = this->bounds();
  const float border_size = this->border_size();
  if (border_size > 0.0F) {
    canvas.save();
    if (has_label) {
      canvas.clip_out_rect(label_bounds);
    }
    if (orientation_ == layout::Orientation::horizontal) {
      bounds.y0 = std::floor((bounds.y0 + bounds.y1 - border_size) / 2);
      bounds.y1 = bounds.y0 + border_size;
      look().draw_border(context, bounds, bg_color, border_, {},
                         look::Border::top);
    } else {
      bounds.x0 = std::floor((bounds.x0 + bounds.x1 - border_size) / 2);
      bounds.x1 = bounds.x0 + border_size;
      look().draw_border(context, bounds, bg_color, border_, {},
                         look::Border::left);
    }
    canvas.restore();
  }

  // NewGUI: a label view takes the string's place, as in the sizes (API
  // consistency finding 49; Haiku drew the string under it)
  if (label_view_ == nullptr && !label_.empty()) {
    const text::FontHeight font_height = ngui::details::ViewText::height(
        context.font, context.text, font_role());
    const gfx::Paint paint{
        .color = context.palette.get(look::ColorRole::panel_text)};
    const text::ShapedText shaped = ngui::details::ViewText::shape(
        context.font, context.text, label_, font_role());
    shaped.draw(
        canvas,
        {label_bounds.x0, label_bounds.y0 + std::ceil(font_height.ascent)},
        paint);
  }
}

void Separator::get_preferred_size(float* width, float* height) {
  float preferred_width = 0.0F;
  float preferred_height = 0.0F;

  if (label_view_ != nullptr) {
    label_view_->get_preferred_size(&preferred_width, &preferred_height);
  } else if (!label_.empty()) {
    const text::TextSystem& text = text::TextSystem::get_default();
    preferred_width =
        ngui::details::ViewText::width(own_font(), text, label_, font_role());
    const text::FontHeight font_height =
        ngui::details::ViewText::height(own_font(), text, font_role());
    // NewGUI: a pixel count
    preferred_height =
        std::ceil(font_height.ascent) + std::ceil(font_height.descent) + 1;
    // NewGUI: not swapped for a vertical line, the label stays upright
  }

  const float border_size = this->border_size();

  // Add some room for the border
  if (orientation_ == layout::Orientation::horizontal) {
    preferred_width += min_border_length * 2.0F;
    preferred_height = std::max(preferred_height, border_size);
  } else {
    preferred_height += min_border_length * 2.0F;
    preferred_width = std::max(preferred_width, border_size);
  }

  if (width != nullptr) {
    *width = preferred_width;
  }

  if (height != nullptr) {
    *height = preferred_height;
  }
}

gfx::Size Separator::min_size() {
  gfx::Size size{};
  get_preferred_size(&size.w, &size.h);
  return layout::LayoutUtils::compose_size(explicit_min_size(), size);
}

gfx::Size Separator::max_size() {
  gfx::Size size(min_size());
  if (orientation_ == layout::Orientation::horizontal) {
    size.w = layout::size_unlimited;
  } else {
    size.h = layout::size_unlimited;
  }

  return layout::LayoutUtils::compose_size(explicit_max_size(), size);
}

gfx::Size Separator::preferred_size() {
  gfx::Size size{};
  get_preferred_size(&size.w, &size.h);

  return layout::LayoutUtils::compose_size(explicit_preferred_size(), size);
}

void Separator::set_orientation(layout::Orientation orientation) {
  if (orientation == orientation_) {
    return;
  }

  orientation_ = orientation;

  // NewGUI: the label stays upright (Haiku rotates the font by 90 degrees)

  invalidate();
  invalidate_layout();
}

layout::Orientation Separator::orientation() const { return orientation_; }

void Separator::set_alignment(layout::Alignment alignment) {
  if (alignment == alignment_) {
    return;
  }

  alignment_ = alignment;

  invalidate();
  invalidate_layout();
}

layout::Alignment Separator::alignment() const { return alignment_; }

void Separator::set_border_style(BorderStyle border) {
  if (border == border_) {
    return;
  }

  border_ = border;

  invalidate();
}

BorderStyle Separator::border_style() const { return border_; }

void Separator::set_label(std::string_view label) {
  if (label_ == label) {
    return;
  }

  label_ = label;

  invalidate();
  invalidate_layout();
}

std::unique_ptr<View> Separator::set_label(std::unique_ptr<View> label_view) {
  if (label_view_ == label_view.get()) {
    return label_view;
  }

  std::unique_ptr<View> previous;
  if (label_view_ != nullptr) {
    previous = remove_child(label_view_);
  }

  // label_view_ names a child: nullptr for none
  label_view_ = add_child(std::move(label_view));

  invalidate_layout();
  return previous;
}

const std::string& Separator::label() const { return label_; }

View* Separator::label_view() const { return label_view_; }

void Separator::invalidate_layout(bool descendants) {
  // View::remove_child() ends with this call, the removed view then still
  // alive and without a parent. It is the only word a view gets of a child
  // that a program takes out through the child interface, and label_view_
  // must not outlive that.
  if (label_view_ != nullptr && label_view_->parent() != this) {
    label_view_ = nullptr;
  }
  View::invalidate_layout(descendants);
}

void Separator::get_accessible_info(accessibility::AccessibleInfo* info) const {
  View::get_accessible_info(info);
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

void Separator::do_layout() {
  View::do_layout();

  if (label_view_ == nullptr) {
    return;
  }

  const gfx::Rect bounds = max_label_bounds();
  const gfx::Rect frame = layout::LayoutUtils::align_in_frame(
      bounds, label_view_->max_size(), alignment_);

  label_view_->move_to({frame.x0, frame.y0});
  label_view_->resize_to(frame.width(), frame.height());
}

void Separator::init(std::string_view label, std::unique_ptr<View> label_view,
                     layout::Orientation orientation,
                     layout::Alignment alignment, BorderStyle border) {
  // set here, not with the setters: a view that is being constructed has
  // nothing to draw or lay out anew
  label_ = label;
  orientation_ = orientation;
  alignment_ = alignment;
  border_ = border;

  // Haiku's SetFont(be_bold_font): the bold role while the program sets no
  // font
  set_font_role(text::FontRole::bold);
  set_view_color(std::nullopt);

  // label_view_ names a child: nullptr for none
  label_view_ = add_child(std::move(label_view));
}

float Separator::border_size() const {
  // fixed sizes, not asked from the look (as in Haiku)
  switch (border_) {
    case BorderStyle::plain:
      return 1.0F;

    case BorderStyle::fancy:
      return 2.0F;

    case BorderStyle::none:
    default:
      return 0.0F;
  }
}

gfx::Rect Separator::max_label_bounds() const {
  gfx::Rect bounds = this->bounds();
  if (orientation_ == layout::Orientation::horizontal) {
    bounds.inset_by(min_border_length, 0.0F);
  } else {
    bounds.inset_by(0.0F, min_border_length);
  }

  return bounds;
}

// The part of draw() that places the label: the label view's frame, or the
// string's box by the alignment (NewGUI: a separate method).
gfx::Rect Separator::label_bounds() const {
  if (label_view_ != nullptr) {
    return label_view_->frame();
  }
  if (label_.empty()) {
    return {0, 0, 0, 0};
  }

  gfx::Rect label_bounds = max_label_bounds();
  const text::TextSystem& text = text::TextSystem::get_default();
  const float label_width =
      ngui::details::ViewText::width(own_font(), text, label_, font_role());
  if (orientation_ == layout::Orientation::horizontal) {
    switch (alignment_.horizontal) {
      case layout::HorizontalAlignment::left:
      default:
        label_bounds.x1 = label_bounds.x0 + label_width;
        break;

      case layout::HorizontalAlignment::right:
        label_bounds.x0 = label_bounds.x1 - label_width;
        break;

      case layout::HorizontalAlignment::center:
        label_bounds.x0 =
            std::floor((label_bounds.x0 + label_bounds.x1 - label_width) / 2);
        label_bounds.x1 = label_bounds.x0 + label_width;
        break;
    }
  } else {
    // NewGUI: upright, centered on the line, one line high
    const text::FontHeight font_height =
        ngui::details::ViewText::height(own_font(), text, font_role());
    const float label_height =
        std::ceil(font_height.ascent) + std::ceil(font_height.descent) + 1;
    switch (alignment_.vertical) {
      case layout::VerticalAlignment::top:
      default:
        label_bounds.y1 = label_bounds.y0 + label_height;
        break;

      case layout::VerticalAlignment::bottom:
        label_bounds.y0 = label_bounds.y1 - label_height;
        break;

      case layout::VerticalAlignment::middle:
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
