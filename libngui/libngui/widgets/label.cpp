/*
 * Copyright 2001-2015, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/StringView.cpp (commit b1d497bb69),
 * without archiving and scripting. NewGUI: sizes are pixel counts (Haiku's
 * plus 1); Draw() places the lines on the same pixels as Haiku, whose
 * inclusive Bounds() end one pixel before the half-open ones; measured and
 * drawn in the view's font (BView::SetFont(); the plain one without).
 *
 * Authors (Haiku):
 *      Stephan Aßmus <superstippi@gmx.de>
 *      Axel Dörfler, axeld@pinc-software.de
 *      Frans van Nispen (xlr8@tref.nl)
 *      Ingo Weinhold <ingo_weinhold@gmx.de>
 */

#include <libngui/widgets/label.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/layout/layout_utils.hpp>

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
             BResizingMode resizing_mode, BViewFlags flags)
    : BView(frame, name, resizing_mode, flags | BViewFlag::FullUpdateOnResize),
      text_(text),
      preferred_size_{label_width(text) + 1, -1} {}

Label::Label(std::string_view name, std::string_view text, BViewFlags flags)
    : BView(name, flags | BViewFlag::FullUpdateOnResize),
      text_(text),
      preferred_size_{label_width(text) + 1, -1} {}

Label::~Label() {}

void Label::AttachedToWindow() {
  // Haiku takes the parent's view color (and the panel text color as high
  // color, which Draw() uses): its role if it has one, so that the label
  // follows the palette when the look or the scheme changes.
  AdoptParentColors();

  BView::AttachedToWindow();
}

void Label::GetPreferredSize(float* width, float* height) {
  validate_preferred_size();

  if (width) {
    *width = preferred_size_.w;
  }

  if (height) {
    *height = preferred_size_.h;
  }
}

gfx::Size Label::MinSize() {
  return layout::LayoutUtils::compose_size(ExplicitMinSize(),
                                           validate_preferred_size());
}

gfx::Size Label::MaxSize() {
  return layout::LayoutUtils::compose_size(ExplicitMaxSize(),
                                           validate_preferred_size());
}

gfx::Size Label::PreferredSize() {
  return layout::LayoutUtils::compose_size(ExplicitPreferredSize(),
                                           validate_preferred_size());
}

void Label::ResizeToPreferred() {
  float width, height;
  GetPreferredSize(&width, &height);

  // Resize the width only for B_ALIGN_LEFT (if its large enough already, that
  // is)
  if (Bounds().width() > width && alignment() != BHorizontalAlignment::Left) {
    width = Bounds().width();
  }

  BView::ResizeTo(width, height);
}

BAlignment Label::LayoutAlignment() {
  return layout::LayoutUtils::compose_alignment(
      ExplicitAlignment(), BAlignment{align_, BVerticalAlignment::Middle});
}

void Label::Draw(look::DrawContext& context) {
  if (text_.empty()) {
    return;
  }

  const text::TextSystem& text = context.text;
  const text::FontHeight font_height =
      detail::ViewText::Height(_OwnFont(), text);

  const gfx::Rect bounds = Bounds();
  // Haiku's inclusive bounds: the last column and row of pixels.
  const float bounds_width = bounds.width() - 1;
  const float bounds_bottom = bounds.y1 - 1;

  const std::vector<std::string_view> lines = split_lines(text_);
  const gfx::Paint paint{.color =
                             context.palette.get(look::ColorRole::panel_text)};
  for (std::size_t i = 0; i < lines.size(); i++) {
    std::string line(lines[i]);
    float width = detail::ViewText::Width(_OwnFont(), text, line);
    if (truncation_.has_value() && width > bounds_width) {
      // The string needs to be truncated
      // TODO: we should cache this
      const std::string original = line;
      line = detail::ViewText::Truncate(_OwnFont(), text, line, bounds_width,
                                        *truncation_);
      text::TextSystem::report_truncation(original, line);
      width = detail::ViewText::Width(_OwnFont(), text, line);
    }

    float y = (bounds.y0 + bounds_bottom - std::ceil(font_height.descent)) -
              std::ceil(font_height.ascent + font_height.descent +
                        font_height.leading) *
                  static_cast<float>(lines.size() - i - 1);
    float x;
    switch (align_) {
      case BHorizontalAlignment::Right:
        x = bounds_width - width;
        break;

      case BHorizontalAlignment::Center:
        x = (bounds_width - width) / 2.0f;
        break;

      default:
        x = 0.0f;
        break;
    }

    const text::ShapedText shaped =
        detail::ViewText::Shape(_OwnFont(), text, line);
    shaped.draw(context.canvas, {x, y}, paint);
  }
}

void Label::set_text(std::string_view new_text) {
  if (new_text == text_) {
    return;
  }

  text_ = new_text;

  float new_string_width = label_width(text_) + 1;
  if (preferred_size_.w != new_string_width) {
    preferred_size_.w = new_string_width;
    InvalidateLayout();
  }

  Invalidate();
}

const std::string& Label::text() const { return text_; }

void Label::set_alignment(BHorizontalAlignment alignment) {
  align_ = alignment;
  Invalidate();
}

BHorizontalAlignment Label::alignment() const { return align_; }

void Label::set_truncation(std::optional<text::TruncationMode> truncation) {
  if (truncation_ != truncation) {
    truncation_ = truncation;
    Invalidate();
  }
}

std::optional<text::TruncationMode> Label::truncation() const {
  return truncation_;
}

void Label::SetFont(const text::Font& font, text::FontModeFlags mode) {
  BView::SetFont(font, mode);

  // NewGUI: a pixel count, as set_text()
  preferred_size_.w = label_width(text_) + 1;

  Invalidate();
  InvalidateLayout();
}

void Label::LayoutInvalidated(bool /* descendants*/) {
  // invalidate cached preferred size
  preferred_size_.h = -1;
}

gfx::Size Label::validate_preferred_size() {
  if (preferred_size_.h < 0) {
    // height
    const text::FontHeight font_height =
        detail::ViewText::Height(_OwnFont(), text::TextSystem::get_default());

    const float lines = static_cast<float>(split_lines(text_).size());
    preferred_size_.h = std::ceil(font_height.ascent + font_height.descent +
                                  font_height.leading) *
                        lines;
    // NewGUI: a pixel count
    preferred_size_.h += 1;

    ResetLayoutInvalidation();
  }

  return preferred_size_;
}

float Label::label_width(std::string_view text) {
  if (text.empty()) {
    return 0.0f;
  }

  float max_width = 0.0f;
  for (std::string_view line : split_lines(text)) {
    float width = detail::ViewText::Width(
        _OwnFont(), text::TextSystem::get_default(), line);
    if (max_width < width) {
      max_width = width;
    }
  }

  return max_width;
}

// #pragma mark - accessibility

void Label::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  BView::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::label;
  if (info->name.empty()) {
    info->name = text();
  }
}

}  // namespace ngui::widgets
