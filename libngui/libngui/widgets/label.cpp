/*
 * Copyright 2001-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/StringView.cpp (commit b1d497bb69),
 * without archiving and scripting. NewGUI: sizes are pixel counts (Haiku's
 * plus 1); draw() places the lines on the same pixels as Haiku, whose
 * inclusive bounds() end one pixel before the half-open ones; measured and
 * drawn in the view's font (View::set_font(); the plain one without).
 *
 * Authors (Haiku):
 *      Stephan Aßmus <superstippi@gmx.de>
 *      Axel Dörfler, axeld@pinc-software.de
 *      Frans van Nispen (xlr8@tref.nl)
 *      Ingo Weinhold <ingo_weinhold@gmx.de>
 */

#include <algorithm>
#include <cstddef>
#include <libngui/widgets/label.hpp>
#include <optional>
#include <string_view>

#include <cmath>
#include <vector>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>

#include <libngui/private/view_text.hpp>

namespace ngui::widgets {

namespace {

// The lines of \a text, as BString::Split("\n", false).
std::vector<std::string_view> split_lines(std::string_view text) {
  std::vector<std::string_view> lines;
  std::size_t start = 0;
  while (true) {
    const std::size_t end = text.find('\n', start);
    if (end == std::string_view::npos) {
      lines.push_back(text.substr(start));
      break;
    }
    lines.push_back(text.substr(start, end - start));
    start = end + 1;
  }
  return lines;
}

}  // namespace

Label::Label(gfx::Rect frame, std::string_view name, std::string_view text,
             ResizingMode resizing_mode, ViewFlags flags)
    : View(frame, name, resizing_mode, flags | ViewFlag::full_update_on_resize),
      text_(text),
      preferred_size_{label_width(text) + 1, -1} {}

Label::Label(std::string_view name, std::string_view text, ViewFlags flags)
    : View(name, flags | ViewFlag::full_update_on_resize),
      text_(text),
      preferred_size_{label_width(text) + 1, -1} {}

void Label::attached_to_window() {
  // Haiku takes the parent's view color (and the panel text color as high
  // color, which draw() uses): its role if it has one, so that the label
  // follows the palette when the look or the scheme changes.
  adopt_parent_colors();

  View::attached_to_window();
}

void Label::get_preferred_size(float* width, float* height) {
  validate_preferred_size();

  if (width != nullptr) {
    *width = preferred_size_.w;
  }

  if (height != nullptr) {
    *height = preferred_size_.h;
  }
}

gfx::Size Label::min_size() {
  return layout::LayoutUtils::compose_size(explicit_min_size(),
                                           validate_preferred_size());
}

gfx::Size Label::max_size() {
  return layout::LayoutUtils::compose_size(explicit_max_size(),
                                           validate_preferred_size());
}

gfx::Size Label::preferred_size() {
  return layout::LayoutUtils::compose_size(explicit_preferred_size(),
                                           validate_preferred_size());
}

void Label::resize_to_preferred() {
  float width = 0.0F;
  float height = 0.0F;
  get_preferred_size(&width, &height);

  // Resize the width only for B_ALIGN_LEFT (if its large enough already, that
  // is)
  if (bounds().width() > width &&
      alignment() != layout::HorizontalAlignment::left) {
    width = bounds().width();
  }

  View::resize_to(width, height);
}

layout::Alignment Label::layout_alignment() {
  return layout::LayoutUtils::compose_alignment(
      explicit_alignment(),
      layout::Alignment{.horizontal = align_,
                        .vertical = layout::VerticalAlignment::middle});
}

void Label::draw(look::DrawContext& context) {
  if (text_.empty()) {
    return;
  }

  const text::TextSystem& text = context.text;
  const text::FontHeight font_height =
      ngui::details::ViewText::height(own_font(), text);

  const gfx::Rect bounds = this->bounds();
  // Haiku's inclusive bounds: the last column and row of pixels.
  const float bounds_width = bounds.width() - 1;
  const float bounds_bottom = bounds.y1 - 1;

  const std::vector<std::string_view> lines = split_lines(text_);
  const gfx::Paint paint{.color =
                             context.palette.get(look::ColorRole::panel_text)};
  for (std::size_t i = 0; i < lines.size(); i++) {
    std::string line(lines[i]);
    float width = ngui::details::ViewText::width(own_font(), text, line);
    if (truncation_.has_value() && width > bounds_width) {
      // The string needs to be truncated
      // TODO: we should cache this
      const std::string original = line;
      line = ngui::details::ViewText::truncate(own_font(), text, line,
                                               bounds_width, *truncation_);
      text::TextSystem::report_truncation(original, line);
      width = ngui::details::ViewText::width(own_font(), text, line);
    }

    const float y =
        (bounds.y0 + bounds_bottom - std::ceil(font_height.descent)) -
        (std::ceil(font_height.ascent + font_height.descent +
                   font_height.leading) *
         static_cast<float>(lines.size() - i - 1));
    float x = 0.0F;
    switch (align_) {
      case layout::HorizontalAlignment::right:
        x = bounds_width - width;
        break;

      case layout::HorizontalAlignment::center:
        x = (bounds_width - width) / 2.0F;
        break;

      default:
        x = 0.0F;
        break;
    }

    const text::ShapedText shaped =
        ngui::details::ViewText::shape(own_font(), text, line);
    shaped.draw(context.canvas, {x, y}, paint);
  }
}

void Label::set_text(std::string_view new_text) {
  if (new_text == text_) {
    return;
  }

  text_ = new_text;

  const float new_string_width = label_width(text_) + 1;
  if (preferred_size_.w != new_string_width) {
    preferred_size_.w = new_string_width;
    invalidate_layout();
  }

  invalidate();
}

const std::string& Label::text() const { return text_; }

void Label::set_alignment(layout::HorizontalAlignment alignment) {
  align_ = alignment;
  invalidate();
}

layout::HorizontalAlignment Label::alignment() const { return align_; }

void Label::set_truncation(std::optional<text::TruncationMode> truncation) {
  if (truncation_ != truncation) {
    truncation_ = truncation;
    invalidate();
  }
}

std::optional<text::TruncationMode> Label::truncation() const {
  return truncation_;
}

void Label::set_font(const text::Font& font, text::FontModeFlags mode) {
  View::set_font(font, mode);

  // NewGUI: a pixel count, as set_text()
  preferred_size_.w = label_width(text_) + 1;

  invalidate();
  invalidate_layout();
}

void Label::layout_invalidated(bool /* descendants*/) {
  // invalidate cached preferred size
  preferred_size_.h = -1;
}

gfx::Size Label::validate_preferred_size() {
  if (preferred_size_.h < 0) {
    // NewGUI: the width too. Haiku measured it only in SetText() and
    // SetFont(); here the font follows the look until set_font(), and a
    // window lays out anew when the look changes (msg_look_changed).
    preferred_size_.w = label_width(text_) + 1;

    // height
    const text::FontHeight font_height = ngui::details::ViewText::height(
        own_font(), text::TextSystem::get_default());

    const float lines = static_cast<float>(split_lines(text_).size());
    preferred_size_.h = std::ceil(font_height.ascent + font_height.descent +
                                  font_height.leading) *
                        lines;
    // NewGUI: a pixel count
    preferred_size_.h += 1;

    reset_layout_invalidation();
  }

  return preferred_size_;
}

float Label::label_width(std::string_view text) {
  if (text.empty()) {
    return 0.0F;
  }

  float max_width = 0.0F;
  for (const std::string_view line : split_lines(text)) {
    const float width = ngui::details::ViewText::width(
        own_font(), text::TextSystem::get_default(), line);
    max_width = std::max(max_width, width);
  }

  return max_width;
}

// #pragma mark - accessibility

void Label::get_accessible_info(accessibility::AccessibleInfo* info) const {
  View::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::label;
  if (info->name.empty()) {
    info->name = text();
  }
}

}  // namespace ngui::widgets
