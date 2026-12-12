/*
 * Copyright 2001-2015, Haiku, Inc. All Rights Reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/StatusBar.cpp (commit b1d497bb69),
 * without archiving and scripting. NewGUI (see status_bar.hpp):
 * - The geometry is Haiku's, computed with inclusive rectangles
 *   (compat::BRect); sizes are pixel counts, Haiku's plus 1.
 * - The bar color follows the palette until set_bar_color(); the background
 *   is the parent's view color (Haiku: AdoptParentColors(), low color), and
 *   the view fills nothing itself.
 * - Text is measured with TextSystem::get_default() and drawn with the
 *   DrawContext's text system, plain font role.
 *
 * Authors (Haiku):
 *      Marc Flerackers (mflerackers@androme.be)
 *      Axel Dörfler, axeld@pinc-software.de
 *      Stephan Aßmus <superstippi@gmx.de>
 *      Joseph Groover <looncraz@looncraz.net>
 */

#include <libngui/widgets/status_bar.hpp>

#include <algorithm>
#include <cmath>

#include <libngui/app_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/private/view_text.hpp>

namespace ngui::widgets {

using compat::BRect;
using compat::FromBRect;

namespace {

BRect to_brect(const gfx::Rect& rect) {
  return BRect(rect.x0, rect.y0, rect.x1 - 1, rect.y1 - 1);
}

}  // namespace

StatusBar::StatusBar(gfx::Rect frame, std::string_view name,
                     std::string_view label, std::string_view trailing_label)
    : BView(frame, name, kFollowLeftTop,
            BViewFlag::WillDraw | BViewFlag::FrameEvents),
      label_(label),
      trailing_label_(trailing_label) {
  // Haiku's _InitObject(): B_TRANSPARENT_COLOR; the parent shows
  // through, not BView's white
  SetViewColor(std::nullopt);
}

StatusBar::StatusBar(std::string_view name, std::string_view label,
                     std::string_view trailing_label)
    : BView(name, BViewFlag::WillDraw | BViewFlag::FrameEvents),
      label_(label),
      trailing_label_(trailing_label) {
  // Haiku's _InitObject(): B_TRANSPARENT_COLOR; the parent shows
  // through, not BView's white
  SetViewColor(std::nullopt);
}

StatusBar::~StatusBar() {}

void StatusBar::AttachedToWindow() {
  BView::AttachedToWindow();

  // resize so that the height fits
  float width, height;
  GetPreferredSize(&width, &height);
  ResizeTo(Bounds().width(), height);
}

void StatusBar::FrameResized(float new_width, float new_height) {
  BView::FrameResized(new_width, new_height);
  Invalidate();
}

void StatusBar::GetPreferredSize(float* width, float* height) {
  if (width) {
    // AttachedToWindow() might not have been called yet
    *width = std::ceil(StringWidth(label_)) +
             std::ceil(StringWidth(trailing_label_)) +
             std::ceil(StringWidth(text_)) +
             std::ceil(StringWidth(trailing_text_)) + 5 +
             1;  // NewGUI: pixel counts
  }

  if (height) {
    float label_height = 0;
    if (has_text()) {
      const text::FontHeight font_height =
          detail::ViewText::Height(_OwnFont(), text::TextSystem::get_default());
      label_height = std::ceil(font_height.ascent + font_height.descent) + 6;
    }

    *height = label_height + bar_height() + 1;  // NewGUI: pixel counts
  }
}

gfx::Size StatusBar::MinSize() {
  float width, height;
  GetPreferredSize(&width, &height);

  return layout::LayoutUtils::compose_size(ExplicitMinSize(),
                                           gfx::Size{width, height});
}

gfx::Size StatusBar::MaxSize() {
  float width, height;
  GetPreferredSize(&width, &height);

  return layout::LayoutUtils::compose_size(
      ExplicitMaxSize(), gfx::Size{layout::size_unlimited, height});
}

gfx::Size StatusBar::PreferredSize() {
  float width, height;
  GetPreferredSize(&width, &height);

  return layout::LayoutUtils::compose_size(ExplicitPreferredSize(),
                                           gfx::Size{width, height});
}

void StatusBar::Draw(look::DrawContext& context) {
  const gfx::Color background_color = background(context);

  const text::TextSystem& text_system = context.text;
  const text::FontHeight font_height =
      detail::ViewText::Height(_OwnFont(), text_system);
  BRect bar_frame = to_brect(compute_bar_frame());
  BRect outer_frame = bar_frame.InsetByCopy(-2, -2);

  // NewGUI: the background is the parent's (no view color)

  // Draw labels/texts

  BRect rect = outer_frame;
  rect.top = 0;
  rect.bottom = outer_frame.top - 1;

  {
    // update labels
    std::string left_text = label_ + text_;
    std::string right_text = trailing_text_ + trailing_label_;

    float base_line = std::ceil(font_height.ascent) + 1;
    float text_divider = rect.right;

    if (!right_text.empty()) {
      const std::string original = right_text;
      right_text = detail::ViewText::Truncate(_OwnFont(), text_system,
                                              right_text, rect.Width(),
                                              text::TruncationMode::beginning);
      text::TextSystem::report_truncation(original, right_text);
      text_divider -=
          detail::ViewText::Width(_OwnFont(), text_system, right_text);
    }

    if (!left_text.empty()) {
      float width = std::max(0.0f, text_divider - rect.left);
      const std::string original = left_text;
      left_text = detail::ViewText::Truncate(_OwnFont(), text_system, left_text,
                                             width, text::TruncationMode::end);
      text::TextSystem::report_truncation(original, left_text);
    }

    gfx::Color text_color = context.palette.get(look::ColorRole::panel_text);

    if (background_color !=
        context.palette.get(look::ColorRole::panel_background)) {
      if (compat::ToRgbColor(background_color).IsLight()) {
        text_color = gfx::Color::from_rgba8(0, 0, 0, 255);
      } else {
        text_color = gfx::Color::from_rgba8(255, 255, 255, 255);
      }
    }

    const gfx::Paint paint{.color = text_color};
    if (!left_text.empty()) {
      const text::ShapedText shaped =
          detail::ViewText::Shape(_OwnFont(), text_system, left_text);
      shaped.draw(context.canvas, {rect.left, base_line}, paint);
    }

    if (!right_text.empty()) {
      const text::ShapedText shaped =
          detail::ViewText::Shape(_OwnFont(), text_system, right_text);
      shaped.draw(context.canvas, {text_divider, base_line}, paint);
    }
  }

  // Draw bar

  gfx::Rect frame = FromBRect(outer_frame);
  const gfx::Color bar_color =
      bar_color_.value_or(context.palette.get(look::ColorRole::status_bar));
  Look().draw_status_bar(context, frame, background_color, bar_color,
                         bar_position(compute_bar_frame()));
}

void StatusBar::message_received(Message* message) {
  switch (message->what) {
    case msg_update_status_bar: {
      const float delta = message->get_float("delta", 0.0f);
      std::optional<std::string_view> text;
      std::optional<std::string_view> trailing_text;
      if (auto found = message->find_string("text")) {
        text = *found;
      }
      if (auto found = message->find_string("trailing_text")) {
        trailing_text = *found;
      }
      update(delta, text, trailing_text);
      break;
    }

    case msg_reset_status_bar: {
      const std::string label(message->get_string("label", ""));
      const std::string trailing_label(
          message->get_string("trailing_label", ""));
      reset(label, trailing_label);
      break;
    }

    default:
      BView::message_received(message);
      break;
  }
}

void StatusBar::set_bar_color(gfx::Color color) {
  bar_color_ = color;
  Invalidate();
}

void StatusBar::set_bar_height(float bar_height) {
  float old_height = this->bar_height();

  custom_bar_height_ = true;
  bar_height_ = bar_height;

  if (bar_height == old_height) {
    return;
  }

  // resize so that the height fits
  if (Flags().has(BViewFlag::SupportsLayout)) {
    InvalidateLayout();
  } else {
    float width, height;
    GetPreferredSize(&width, &height);
    ResizeTo(Bounds().width(), height);
  }
}

void StatusBar::set_text(std::string_view string) {
  set_text_data(text_, string);
}

void StatusBar::set_trailing_text(std::string_view string) {
  set_text_data(trailing_text_, string);
}

void StatusBar::set_max_value(float max) {
  // R5 and/or Zeta's SetMaxValue does not trigger an invalidate here.
  // this is probably not ideal behavior, but it does break apps in some cases
  // as observed with SpaceMonitor.
  // TODO: revisit this when we break binary compatibility
  max_ = max;
}

void StatusBar::update(float delta, std::optional<std::string_view> text,
                       std::optional<std::string_view> trailing_text) {
  // If any of these are NULL, the existing text remains (BeBook)
  // NewGUI: copies, the views may point into the texts
  const std::string new_text(text.value_or(text_));
  const std::string new_trailing_text(trailing_text.value_or(trailing_text_));
  StatusBar::set_to(current_ + delta, new_text, new_trailing_text);
}

void StatusBar::reset(std::string_view label, std::string_view trailing_label) {
  // Reset replaces the label and trailing label with copies of the
  // strings passed as arguments. If either argument is NULL, the
  // label or trailing label will be deleted and erased.
  label_ = label;
  trailing_label_ = trailing_label;

  // Reset deletes and erases any text or trailing text
  text_.clear();
  trailing_text_.clear();

  current_ = 0;
  max_ = 100;

  Invalidate();
}

void StatusBar::set_to(float value, std::string_view text,
                       std::string_view trailing_text) {
  set_text(text);
  set_trailing_text(trailing_text);

  if (value > max_) {
    value = max_;
  } else if (value < 0) {
    value = 0;
  }
  if (value == current_) {
    return;
  }

  const gfx::Rect bar_frame = compute_bar_frame();
  float old_position = bar_position(bar_frame);

  current_ = value;

  float new_position = bar_position(bar_frame);
  if (old_position == new_position) {
    return;
  }

  // NewGUI: the whole view is recorded anew (11.4), no update area.
  Invalidate();
}

float StatusBar::current_value() const { return current_; }

float StatusBar::max_value() const { return max_; }

gfx::Color StatusBar::bar_color() const {
  return bar_color_.value_or(
      look::Palette::current().get(look::ColorRole::status_bar));
}

float StatusBar::bar_height() const {
  if (!custom_bar_height_ && bar_height_ == -1) {
    // the default bar height is as height as the label
    const text::FontHeight font_height =
        detail::ViewText::Height(_OwnFont(), text::TextSystem::get_default());
    bar_height_ = font_height.ascent + font_height.descent + 5;
  }

  return std::ceil(bar_height_);
}

const std::string& StatusBar::text() const { return text_; }

const std::string& StatusBar::trailing_text() const { return trailing_text_; }

const std::string& StatusBar::label() const { return label_; }

const std::string& StatusBar::trailing_label() const { return trailing_label_; }

// #pragma mark - private

void StatusBar::set_text_data(std::string& text, std::string_view source) {
  // If there were no changes, we don't have to do anything
  if (text == source) {
    return;
  }

  bool old_has_text = has_text();
  text = source;

  if (old_has_text != has_text()) {
    InvalidateLayout();
  }

  Invalidate();
}

/*!
    Returns the inner bar frame without the surrounding bevel.
*/
gfx::Rect StatusBar::compute_bar_frame() const {
  float top = 2;
  if (has_text()) {
    const text::FontHeight height =
        detail::ViewText::Height(_OwnFont(), text::TextSystem::get_default());
    top = std::ceil(height.ascent + height.descent) + 6;
  }

  const BRect bounds = to_brect(Bounds());
  return FromBRect(BRect(2, top, bounds.right - 2, top + bar_height() - 4));
}

float StatusBar::bar_position(const gfx::Rect& frame) const {
  const BRect bar_frame = to_brect(frame);
  if (current_ == 0) {
    return bar_frame.left - 1;
  }

  return std::round(bar_frame.left - 1 +
                    (current_ * (bar_frame.Width() + 3) / max_));
}

bool StatusBar::has_text() const {
  // Force BeOS behavior where the size of the StatusBar always included
  // room for labels, even when there weren't any.
  if (!Flags().has(BViewFlag::SupportsLayout)) {
    return true;
  }

  return !label_.empty() || !trailing_label_.empty() ||
         !trailing_text_.empty() || !text_.empty();
}

gfx::Color StatusBar::background(const look::DrawContext& context) const {
  // NewGUI: AdoptParentColors() and the low color
  if (Parent() != nullptr && Parent()->ViewColor().has_value()) {
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access): checked above
    return *Parent()->ViewColor();
  }

  return context.palette.get(look::ColorRole::panel_background);
}

// #pragma mark - accessibility

void StatusBar::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  BView::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::progress_indicator;
  if (info->name.empty()) {
    info->name = label();
  }
  info->value = text();
  info->numeric_value = current_value();
  info->minimum = 0.0;
  info->maximum = max_value();
}

}  // namespace ngui::widgets
