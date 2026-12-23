/*
 * Copyright 2001-2015, Haiku, Inc. All Rights Reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/StatusBar.cpp (commit b1d497bb69),
 * without archiving and scripting. NewGUI:
 * - The geometry is Haiku's in half-open rectangles; sizes are pixel counts,
 *   Haiku's plus 1.
 * - The bar color follows the palette until set_bar_color(); the background
 *   is the parent's view color (Haiku: AdoptParentColors(), low color), and
 *   the view fills nothing itself.
 * - Text is measured with TextSystem::get_default() and drawn with the
 *   DrawContext's text system, in the view's font (the plain role until
 *   View::set_font()).
 *
 * Authors (Haiku):
 *      Marc Flerackers (mflerackers@androme.be)
 *      Axel Dörfler, axeld@pinc-software.de
 *      Stephan Aßmus <superstippi@gmx.de>
 *      Joseph Groover <looncraz@looncraz.net>
 */

#include <libngui/widgets/status_bar.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/private/view_text.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace ngui::widgets {

StatusBar::StatusBar(gfx::Rect frame, std::string_view name,
                     std::string_view label, std::string_view trailing_label)
    : View(frame, name, follow_left_top,
           ViewFlag::will_draw | ViewFlag::frame_events),
      label_(label),
      trailing_label_(trailing_label) {
  // Haiku's _InitObject(): B_TRANSPARENT_COLOR; the parent shows
  // through, not BView's white
  set_view_color(std::nullopt);
}

StatusBar::StatusBar(std::string_view name, std::string_view label,
                     std::string_view trailing_label)
    : View(name, ViewFlag::will_draw | ViewFlag::frame_events),
      label_(label),
      trailing_label_(trailing_label) {
  // Haiku's _InitObject(): B_TRANSPARENT_COLOR; the parent shows
  // through, not BView's white
  set_view_color(std::nullopt);
}

void StatusBar::attached_to_window() {
  View::attached_to_window();

  // resize so that the height fits
  float width = 0.0F;
  float height = 0.0F;
  get_preferred_size(&width, &height);
  resize_to(bounds().width(), height);
}

void StatusBar::frame_resized(float new_width, float new_height) {
  View::frame_resized(new_width, new_height);
  invalidate();
}

void StatusBar::get_preferred_size(float* width, float* height) {
  if (width != nullptr) {
    // attached_to_window() might not have been called yet
    *width = std::ceil(string_width(label_)) +
             std::ceil(string_width(trailing_label_)) +
             std::ceil(string_width(text_)) +
             std::ceil(string_width(trailing_text_)) + 5 +
             1;  // NewGUI: pixel counts
  }

  if (height != nullptr) {
    float label_height = 0;
    if (has_text()) {
      const text::FontHeight font_height = details::ViewText::height(
          own_font(), text::TextSystem::get_default());
      label_height = std::ceil(font_height.ascent + font_height.descent) + 6;
    }

    *height = label_height + bar_height() + 1;  // NewGUI: pixel counts
  }
}

gfx::Size StatusBar::min_size() {
  float width = 0.0F;
  float height = 0.0F;
  get_preferred_size(&width, &height);

  return layout::LayoutUtils::compose_size(explicit_min_size(),
                                           gfx::Size{width, height});
}

gfx::Size StatusBar::max_size() {
  float width = 0.0F;
  float height = 0.0F;
  get_preferred_size(&width, &height);

  return layout::LayoutUtils::compose_size(
      explicit_max_size(), gfx::Size{layout::size_unlimited, height});
}

gfx::Size StatusBar::preferred_size() {
  float width = 0.0F;
  float height = 0.0F;
  get_preferred_size(&width, &height);

  return layout::LayoutUtils::compose_size(explicit_preferred_size(),
                                           gfx::Size{width, height});
}

void StatusBar::draw(look::DrawContext& context) {
  const gfx::Color background_color = background(context);

  const text::TextSystem& text_system = context.text;
  const text::FontHeight font_height =
      details::ViewText::height(own_font(), text_system);
  const gfx::Rect outer_frame = compute_bar_frame().inset_by_copy(-2, -2);

  // NewGUI: the background is the parent's (no view color)

  // Draw labels/texts

  {
    // update labels
    std::string left_text = label_ + text_;
    std::string right_text = trailing_text_ + trailing_label_;

    const float base_line = std::ceil(font_height.ascent) + 1;
    // Haiku leaves the last pixel free
    const float text_right = outer_frame.x1 - 1;
    float text_divider = text_right;

    if (!right_text.empty()) {
      const std::string original = right_text;
      right_text = details::ViewText::truncate(
          own_font(), text_system, right_text, text_right - outer_frame.x0,
          text::TruncationMode::beginning);
      text::TextSystem::report_truncation(original, right_text);
      text_divider -=
          details::ViewText::width(own_font(), text_system, right_text);
    }

    if (!left_text.empty()) {
      const float width = std::max(0.0F, text_divider - outer_frame.x0);
      const std::string original = left_text;
      left_text = details::ViewText::truncate(
          own_font(), text_system, left_text, width, text::TruncationMode::end);
      text::TextSystem::report_truncation(original, left_text);
    }

    gfx::Color text_color = context.palette.get(look::ColorRole::panel_text);

    if (background_color !=
        context.palette.get(look::ColorRole::panel_background)) {
      if (look::details::perceived_brightness(background_color) > 127) {
        text_color = gfx::Color::from_rgba8(0, 0, 0, 255);
      } else {
        text_color = gfx::Color::from_rgba8(255, 255, 255, 255);
      }
    }

    const gfx::Paint paint{.color = text_color};
    if (!left_text.empty()) {
      const text::ShapedText shaped =
          details::ViewText::shape(own_font(), text_system, left_text);
      shaped.draw(context.canvas, {outer_frame.x0, base_line}, paint);
    }

    if (!right_text.empty()) {
      const text::ShapedText shaped =
          details::ViewText::shape(own_font(), text_system, right_text);
      shaped.draw(context.canvas, {text_divider, base_line}, paint);
    }
  }

  // Draw bar

  gfx::Rect frame = outer_frame;
  const gfx::Color bar_color =
      bar_color_.value_or(context.palette.get(look::ColorRole::status_bar));
  look().draw_status_bar(context, frame, background_color, bar_color,
                         bar_position(compute_bar_frame()));
}

void StatusBar::message_received(Message* message) {
  switch (message->what) {
    case msg_look_changed:
      // NewGUI: without a layout it takes the height attached_to_window()
      // would give it now (18.7)
      if (!flags().has(ViewFlag::supports_layout)) {
        float width = 0.0F;
        float height = 0.0F;
        get_preferred_size(&width, &height);
        resize_to(bounds().width(), height);
      }
      View::message_received(message);
      break;
    case msg_update_status_bar: {
      const float delta = message->get_float("delta", 0.0F);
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
      View::message_received(message);
      break;
  }
}

void StatusBar::set_bar_color(gfx::Color color) {
  bar_color_ = color;
  invalidate();
}

void StatusBar::set_bar_height(float bar_height) {
  // NewGUI: a height that is no finite number keeps the height (ADR-138);
  // the status bar would resize itself to it
  if (!std::isfinite(bar_height)) {
    return;
  }
  const float old_height = this->bar_height();

  bar_height_ = bar_height;

  if (bar_height == old_height) {
    return;
  }

  // resize so that the height fits
  if (flags().has(ViewFlag::supports_layout)) {
    invalidate_layout();
  } else {
    float width = 0.0F;
    float height = 0.0F;
    get_preferred_size(&width, &height);
    resize_to(bounds().width(), height);
  }
}

void StatusBar::set_text(std::string_view string) {
  set_text_data(text_, string);
}

void StatusBar::set_trailing_text(std::string_view string) {
  set_text_data(trailing_text_, string);
}

void StatusBar::set_max_value(float max) {
  // No invalidate here, as in BeOS and Haiku (documented at the
  // declaration): the bar shows the new maximum with its next update.
  // NewGUI: a negative or NaN maximum is 0, and the value stays within the
  // new maximum, as current_value() promises (API consistency analysis
  // 2026-12-16T15-02-14, finding 24)
  max_ = max > 0 ? max : 0.0F;
  current_ = std::min(current_, max_);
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
  // NewGUI: copies before either label changes: the views may point into
  // the status bar's own labels, crosswise
  std::string new_label(label);
  std::string new_trailing_label(trailing_label);
  label_ = std::move(new_label);
  trailing_label_ = std::move(new_trailing_label);

  // Reset deletes and erases any text or trailing text
  text_.clear();
  trailing_text_.clear();

  current_ = 0;
  max_ = 100;

  invalidate();
}

void StatusBar::set_to(float value, std::string_view text,
                       std::string_view trailing_text) {
  // NewGUI: copies before either text changes: the views may point into
  // the status bar's own texts, crosswise
  const std::string new_text(text);
  const std::string new_trailing_text(trailing_text);
  set_text(new_text);
  set_trailing_text(new_trailing_text);

  // NewGUI: NaN keeps the value (ADR-138); it would pass both comparisons
  if (std::isnan(value)) {
    return;
  }
  if (value > max_) {
    value = max_;
  } else if (value < 0) {
    value = 0;
  }
  if (value == current_) {
    return;
  }

  const gfx::Rect bar_frame = compute_bar_frame();
  const float old_position = bar_position(bar_frame);

  current_ = value;

  const float new_position = bar_position(bar_frame);
  if (old_position == new_position) {
    return;
  }

  // NewGUI: the whole view is recorded anew (11.4), no update area.
  invalidate();
}

float StatusBar::current_value() const { return current_; }

float StatusBar::max_value() const { return max_; }

gfx::Color StatusBar::bar_color() const {
  return bar_color_.value_or(
      look::Palette::current().get(look::ColorRole::status_bar));
}

float StatusBar::bar_height() const {
  if (bar_height_.has_value()) {
    return std::ceil(*bar_height_);
  }
  // the default bar height is as height as the label; NewGUI: measured each
  // time, since the font changes with the look (Haiku keeps the first)
  const text::FontHeight font_height =
      details::ViewText::height(own_font(), text::TextSystem::get_default());
  return std::ceil(font_height.ascent + font_height.descent + 5);
}

const std::string& StatusBar::text() const { return text_; }

const std::string& StatusBar::trailing_text() const { return trailing_text_; }

const std::string& StatusBar::label() const { return label_; }

const std::string& StatusBar::trailing_label() const { return trailing_label_; }

void StatusBar::set_text_data(std::string& text, std::string_view source) {
  // If there were no changes, we don't have to do anything
  if (text == source) {
    return;
  }

  const bool old_has_text = has_text();
  text = source;

  if (old_has_text != has_text()) {
    invalidate_layout();
  }

  invalidate();
}

// Returns the inner bar frame without the surrounding bevel.
gfx::Rect StatusBar::compute_bar_frame() const {
  float top = 2;
  if (has_text()) {
    const text::FontHeight height =
        details::ViewText::height(own_font(), text::TextSystem::get_default());
    top = std::ceil(height.ascent + height.descent) + 6;
  }

  return {2, top, bounds().x1 - 2, top + bar_height() - 3};
}

float StatusBar::bar_position(const gfx::Rect& frame) const {
  if (current_ == 0) {
    return frame.x0 - 1;
  }

  return std::round(frame.x0 - 1 + (current_ * (frame.width() + 2) / max_));
}

bool StatusBar::has_text() const {
  // Force BeOS behavior where the size of the StatusBar always included
  // room for labels, even when there weren't any.
  if (!flags().has(ViewFlag::supports_layout)) {
    return true;
  }

  return !label_.empty() || !trailing_label_.empty() ||
         !trailing_text_.empty() || !text_.empty();
}

gfx::Color StatusBar::background(const look::DrawContext& context) const {
  // NewGUI: adopt_parent_colors() and the low color
  if (parent() != nullptr && parent()->view_color().has_value()) {
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access): checked above
    return *parent()->view_color();
  }

  return context.palette.get(look::ColorRole::panel_background);
}

void StatusBar::get_accessible_info(accessibility::AccessibleInfo* info) const {
  View::get_accessible_info(info);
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
