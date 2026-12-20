/*
 * Copyright 2001-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/TextView.cpp (commit b1d497bb69), the
 * part of TextView that handles the geometry queries (line_at() to
 * scroll_to_offset()), the text rect and insets, tabs, whether the view can be
 * selected and edited, word wrap, the size, max_bytes(), the disallowed
 * characters, the alignment and the preferred size.
 *
 * The rest of the class is in text_view.cpp, whose header lists the changes to
 * the original; each is marked with "NewGUI:" in the code.
 *
 * Authors (Haiku):
 *      Hiroshi Lockheimer (BTextView is based on his STEngine)
 *      John Scipione, jscipione@gmail.com
 *      Ingo Weinhold, ingo_weinhold@gmx.de
 *      Stephan Aßmus, superstippi@gmx.de
 *      Axel Dörfler, axeld@pinc-software.de
 *      Oliver Tappe, zooey@hirschkaefer.de
 *      Stefano Ceccherini, stefano.ceccherini@gmail.com
 *      Marc Flerackers, mflerackers@androme.be
 */

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/clipboard.hpp>
#include <libngui/clock.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/insets.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/region.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/byte_view.hpp>
#include <libngui/private/utf8_text.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_layout.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/private/text_style_buffer.hpp>
#include <libngui/widgets/private/text_undo_buffer.hpp>
#include <libngui/widgets/private/text_view_internal.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

namespace {

// Whether \a value is a Unicode scalar value: a code point that is no
// surrogate, the only values UTF-8 text can hold.
constexpr bool is_scalar_value(std::uint32_t value) {
  return value <= 0x10ffff && (value < 0xd800 || value > 0xdfff);
}

}  // namespace

std::int32_t TextView::line_at(std::int32_t offset) const {
  return layout_.line_at_offset(
      static_cast<std::size_t>(std::clamp(offset, 0, text_length())));
}

std::int32_t TextView::line_at(gfx::Point point) const {
  return layout_.line_at_y(point.y - text_rect_.y0);
}

gfx::Point TextView::point_at(std::int32_t offset) const {
  const gfx::Point point = layout_.point_at(
      static_cast<std::size_t>(std::clamp(offset, 0, text_length())));
  return {std::round(point.x + text_rect_.x0),
          std::round(point.y + text_rect_.y0)};
}

float TextView::caret_height(std::int32_t offset) const {
  return layout_.caret_height(
      static_cast<std::size_t>(std::clamp(offset, 0, text_length())));
}

std::int32_t TextView::offset_at(gfx::Point point) const {
  return static_cast<std::int32_t>(
      layout_.offset_at({point.x - text_rect_.x0, point.y - text_rect_.y0}));
}

std::int32_t TextView::offset_at(std::int32_t line) const {
  if (line < 0) {
    return 0;
  }

  if (line >= count_lines()) {
    return text_length();
  }

  return static_cast<std::int32_t>(layout_.line_at(line).start);
}

void TextView::find_word(std::int32_t offset, std::int32_t* from_offset,
                         std::int32_t* to_offset) {
  if (offset < 0) {
    if (from_offset != nullptr) {
      *from_offset = 0;
    }
    if (to_offset != nullptr) {
      *to_offset = 0;
    }
    return;
  }

  if (offset > text_length()) {
    if (from_offset != nullptr) {
      *from_offset = text_length();
    }
    if (to_offset != nullptr) {
      *to_offset = text_length();
    }
    return;
  }

  if (from_offset != nullptr) {
    *from_offset = previous_word_boundary(offset);
  }

  if (to_offset != nullptr) {
    *to_offset = next_word_boundary(offset);
  }
}

float TextView::line_width(std::int32_t line_number) const {
  if (line_number < 0 || line_number >= count_lines()) {
    return 0;
  }

  return layout_.line_at(line_number).width;
}

float TextView::line_height(std::int32_t line_number) const {
  float line_height = text_height(line_number, line_number);
  if (line_height == 0.0F) {
    // We probably don't have text content yet. Take the null style's
    // height (Haiku's _NullStyleHeight()).
    text::FontHeight font_height{};
    font_height = styles_->null_style().font.height();
    line_height = std::ceil(font_height.ascent + font_height.descent + 1);
  }
  return line_height;
}

float TextView::text_height(std::int32_t start_line,
                            std::int32_t end_line) const {
  const std::int32_t num_lines = count_lines();
  start_line = std::clamp(start_line, 0, num_lines - 1);
  end_line = std::clamp(end_line, 0, num_lines - 1);

  // NewGUI: the empty line after a final line break is a line of its own
  const float bottom = end_line + 1 < num_lines
                           ? layout_.line_at(end_line + 1).top
                           : layout_.height();
  return std::ceil(bottom - layout_.line_at(start_line).top);
}

void TextView::get_text_region(std::int32_t start_offset,
                               std::int32_t end_offset,
                               gfx::Region* out_region) const {
  if (out_region == nullptr) {
    return;
  }

  out_region->make_empty();

  start_offset = std::clamp(start_offset, 0, text_length());
  end_offset = std::clamp(end_offset, 0, text_length());

  // return an empty region if the range is invalid
  if (start_offset >= end_offset) {
    return;
  }

  const gfx::Point start_pt = point_at(start_offset);
  const float start_line_height = std::ceil(caret_height(start_offset));
  const gfx::Point end_pt = point_at(end_offset);
  const float end_line_height = std::ceil(caret_height(end_offset));

  if (layout_.has_right_to_left()) {
    // NewGUI: right-to-left runs; the range in pieces as it is on the
    // screen (TextLayout::selection_rects())
    for (const gfx::Rect& rect :
         layout_.selection_rects(static_cast<std::size_t>(start_offset),
                                 static_cast<std::size_t>(end_offset))) {
      const gfx::Rect placed{rect.x0 + text_rect_.x0, rect.y0 + text_rect_.y0,
                             rect.x1 + text_rect_.x0, rect.y1 + text_rect_.y0};
      if (placed.x1 > placed.x0 && placed.y1 > placed.y0) {
        out_region->include(gfx::IntRect::rounded_from(placed));
      }
    }
    return;
  }

  const gfx::Rect bounds = this->bounds();
  const float left =
      std::min(text_rect_.x0, bounds.x0 + layout_data_.left_inset);
  const float right =
      std::max(text_rect_.x1, bounds.x1 - layout_data_.right_inset);
  const auto include = [out_region](float x0, float y0, float x1, float y1) {
    if (x1 > x0 && y1 > y0) {
      out_region->include(gfx::IntRect::rounded_from({x0, y0, x1, y1}));
    }
  };

  if (start_pt.y == end_pt.y) {
    // this is a one-line region
    include(start_pt.x, start_pt.y, end_pt.x, end_pt.y + end_line_height);
  } else {
    // more than one line in the specified offset range
    include(start_pt.x, start_pt.y, right, start_pt.y + start_line_height);

    // if the start_pt line and the end_pt line are not adjacent
    // fill the gap
    if (start_pt.y + start_line_height < end_pt.y) {
      include(left, start_pt.y + start_line_height, right, end_pt.y);
    }

    include(left, end_pt.y, end_pt.x, end_pt.y + end_line_height);
  }
}

void TextView::scroll_to_offset(std::int32_t offset) {
  // NewGUI: a text that does not wrap is not realigned
  const gfx::Rect bounds = this->bounds();
  const gfx::Point point = point_at(offset);
  const float line_height = caret_height(offset);
  gfx::Point scroll_by{0, 0};

  // horizontal (Haiku's inclusive right edge, one less)
  const float bounds_right = bounds.x1 - 1;
  if (point.x < bounds.x0) {
    scroll_by.x = point.x - bounds_right;
  } else if (point.x > bounds_right) {
    scroll_by.x = point.x - bounds.x0;
  }

  // prevent from scrolling out of view
  if (scroll_by.x != 0.0F) {
    const float right_max = text_rect_.x1 - 1 + layout_data_.right_inset;
    if (bounds_right + scroll_by.x > right_max) {
      scroll_by.x = right_max - bounds_right;
    }
    const float left_min = text_rect_.x0 - layout_data_.left_inset;
    if (bounds.x0 + scroll_by.x < left_min) {
      scroll_by.x = left_min - bounds.x0;
    }
  }

  // vertical
  const float bounds_bottom = bounds.y1 - 1;
  if (count_lines() > 1) {
    // scroll in Y only if multiple lines!
    if (point.y < bounds.y0 - layout_data_.top_inset) {
      scroll_by.y = point.y - bounds.y0 - layout_data_.top_inset;
    } else if (point.y + line_height >
               bounds_bottom + layout_data_.bottom_inset) {
      scroll_by.y =
          point.y + line_height - bounds_bottom + layout_data_.bottom_inset;
    }
  }

  if (scroll_by.x != 0 || scroll_by.y != 0) {
    this->scroll_by(scroll_by.x, scroll_by.y);
  }
}

void TextView::scroll_to_selection() { scroll_to_offset(sel_start_); }

void TextView::highlight(std::int32_t start_offset, std::int32_t end_offset) {
  // get real
  start_offset = std::clamp(start_offset, 0, text_length());
  end_offset = std::clamp(end_offset, 0, text_length());

  if (start_offset >= end_offset) {
    return;
  }

  // NewGUI: views are redrawn whole
  invalidate();
}

void TextView::set_text_rect(gfx::Rect rect) {
  if (rect == text_rect_) {
    return;
  }

  if (!wrap_) {
    rect.x1 = bounds().x1;
    rect.y1 = bounds().y1;
  }

  update_insets(rect);

  text_rect_ = rect;

  reset_text_rect();
}

gfx::Rect TextView::text_rect() const { return text_rect_; }

void TextView::set_insets(float left, float top, float right, float bottom) {
  if (layout_data_.left_inset == left && layout_data_.top_inset == top &&
      layout_data_.right_inset == right &&
      layout_data_.bottom_inset == bottom) {
    return;
  }

  layout_data_.left_inset = left;
  layout_data_.top_inset = top;
  layout_data_.right_inset = right;
  layout_data_.bottom_inset = bottom;

  layout_data_.overridden = true;

  invalidate_layout();
  // NewGUI: the text moves at once (Haiku waited for the layout)
  reset_text_rect();
}

gfx::Insets TextView::insets() const {
  return {.left = layout_data_.left_inset,
          .top = layout_data_.top_inset,
          .right = layout_data_.right_inset,
          .bottom = layout_data_.bottom_inset};
}

void TextView::set_tab_width(float width) {
  if (width == tab_width_) {
    return;
  }

  tab_width_ = width;

  refresh();
}

float TextView::tab_width() const { return tab_width_; }

void TextView::make_selectable(bool selectable) {
  if (selectable == selectable_) {
    return;
  }

  selectable_ = selectable;

  if (active_ && window() != nullptr) {
    if (sel_start_ != sel_end_) {
      highlight(sel_start_, sel_end_);
    } else if (selectable_) {
      show_caret();
    } else {
      hide_caret();
    }
  }
}

bool TextView::is_selectable() const { return selectable_; }

void TextView::make_editable(bool editable) {
  if (editable == editable_) {
    return;
  }

  // Haiku's HasSystemColors()
  float tint = look::no_tint;
  const bool system_colors =
      view_color_role(&tint) == look::ColorRole::document_background &&
      (tint == look::no_tint || tint == uneditable_tint()) &&
      !text_color_.has_value() &&
      text_ui_color_ == look::ColorRole::document_text;

  // NewGUI: a view that cannot be edited takes no messages of an input
  // method, so a composition could neither change nor end. It ends here and
  // its text stays, as when the view loses the focus.
  if (!editable) {
    cancel_input_method();
  }

  editable_ = editable;

  if (system_colors) {
    adopt_system_colors();
  }

  // NewGUI: the null style stays valid (Haiku invalidated it here, because
  // its text controls recolor the text through the styles when they are
  // enabled; NewGUI's set the text color, which no style holds), so that
  // the style set_font_and_color() gave the caret still styles what is
  // typed next.

  if (window() != nullptr && active_) {
    if (!editable_ && !selectable_) {
      hide_caret();
    }
  }
  invalidate();
}

bool TextView::is_editable() const { return editable_; }

void TextView::set_word_wrap(bool wrap) {
  if (wrap == wrap_) {
    return;
  }

  wrap_ = wrap;
  reset_text_rect();

  // NewGUI: without wrapping the text view is as wide as its text, so its
  // size for the layout changes (Haiku kept the old one until the layout
  // was invalidated otherwise)
  invalidate_layout();

  if (editable_ || selectable_) {
    scroll_to_offset(caret_offset_);
  }
}

void TextView::make_resizable(bool resize, View* resize_view) {
  if (resize) {
    resizable_ = true;
    container_view_ = resize_view;

    // Wrapping mode and resizable mode can't live together
    // NewGUI: refresh() draws the selection or the caret anew
    wrap_ = false;

    // We need to reset the right inset, as otherwise the auto-resize would
    // get confused about just how wide the textview needs to be.
    layout_data_.right_inset = layout_data_.left_inset;
  } else {
    resizable_ = false;
    container_view_ = nullptr;
    // NewGUI: no offscreen bitmap to renew
  }

  refresh();
}

bool TextView::is_resizable() const { return resizable_; }

bool TextView::does_word_wrap() const { return wrap_; }

void TextView::set_max_bytes(std::int32_t max) {
  const std::int32_t text_length = this->text_length();
  max_bytes_ = max;

  if (max_bytes_ < text_length) {
    std::int32_t offset = max_bytes_;
    // Delete the text after max_bytes_, but only whole graphemes (Haiku:
    // whole code points).
    const std::int32_t previous_start = previous_grapheme_start(offset);
    if (next_grapheme_start(previous_start) != offset) {
      offset = previous_start;
    }

    erase(offset, text_length);
  }
}

std::int32_t TextView::max_bytes() const { return max_bytes_; }

void TextView::disallow_char(std::uint32_t character) {
  // a value outside the domain names no character of any text (ADR-138)
  if (!is_scalar_value(character)) {
    return;
  }

  disallow_chars(character, character);
}

void TextView::allow_char(std::uint32_t character) {
  allow_chars(character, character);
}

void TextView::disallow_chars(std::uint32_t first, std::uint32_t last) {
  if (last < first) {
    return;  // names no code point
  }

  // the new range takes in every range it overlaps or touches, so the
  // ranges stay sorted and apart
  CodePointRange added{.first = first, .last = last};
  std::vector<CodePointRange> ranges;
  ranges.reserve(disallowed_chars_.size() + 1);
  auto range = disallowed_chars_.begin();
  for (; range != disallowed_chars_.end() && range->last < added.first &&
         added.first - range->last > 1;
       ++range) {
    ranges.push_back(*range);
  }
  for (; range != disallowed_chars_.end() &&
         (range->first <= added.last || range->first - added.last == 1);
       ++range) {
    added.first = std::min(added.first, range->first);
    added.last = std::max(added.last, range->last);
  }
  ranges.push_back(added);
  ranges.insert(ranges.end(), range, disallowed_chars_.end());
  disallowed_chars_ = std::move(ranges);
}

void TextView::allow_chars(std::uint32_t first, std::uint32_t last) {
  if (last < first) {
    return;  // names no code point
  }

  std::vector<CodePointRange> ranges;
  ranges.reserve(disallowed_chars_.size() + 1);
  for (const CodePointRange& range : disallowed_chars_) {
    if (range.last < first || last < range.first) {
      ranges.push_back(range);
      continue;
    }
    // what the range has before and after the code points allowed again
    if (range.first < first) {
      ranges.push_back({.first = range.first, .last = first - 1});
    }
    if (last < range.last) {
      ranges.push_back({.first = last + 1, .last = range.last});
    }
  }
  disallowed_chars_ = std::move(ranges);
}

bool TextView::is_disallowed(std::uint32_t code_point) const {
  return std::ranges::any_of(
      disallowed_chars_, [code_point](const CodePointRange& range) {
        return range.first <= code_point && code_point <= range.last;
      });
}

void TextView::set_alignment(layout::HorizontalAlignment alignment) {
  // Do a reality check
  if (alignment_ != alignment &&
      (alignment == layout::HorizontalAlignment::left ||
       alignment == layout::HorizontalAlignment::right ||
       alignment == layout::HorizontalAlignment::center)) {
    alignment_ = alignment;

    // After setting new alignment, update the view/window
    reset_text_rect();
  }
}

layout::HorizontalAlignment TextView::alignment() const { return alignment_; }

void TextView::set_autoindent(bool state) { autoindent_ = state; }

bool TextView::does_autoindent() const { return autoindent_; }

void TextView::set_color_space(gfx::ColorSpace colors) {
  color_space_ = colors;
}

gfx::ColorSpace TextView::color_space() const { return color_space_; }

void TextView::resize_to_preferred() { View::resize_to_preferred(); }

void TextView::get_preferred_size(float* width, float* height) {
  validate_layout_data();

  if (width != nullptr) {
    float preferred_width = bounds().width();
    if (preferred_width < layout_data_.min.w ||
        flags().has(ViewFlag::supports_layout)) {
      preferred_width = layout_data_.min.w;
    }
    *width = preferred_width;
  }

  if (height != nullptr) {
    float preferred_height = bounds().height();
    if (preferred_height < layout_data_.min.h ||
        flags().has(ViewFlag::supports_layout)) {
      preferred_height = layout_data_.min.h;
    }
    *height = preferred_height;
  }
}

gfx::Size TextView::min_size() {
  validate_layout_data();
  return layout::LayoutUtils::compose_size(explicit_min_size(),
                                           layout_data_.min);
}

gfx::Size TextView::max_size() {
  return layout::LayoutUtils::compose_size(
      explicit_max_size(), {layout::size_unlimited, layout::size_unlimited});
}

gfx::Size TextView::preferred_size() {
  validate_layout_data();
  return layout::LayoutUtils::compose_size(explicit_preferred_size(),
                                           layout_data_.preferred);
}

bool TextView::has_height_for_width() {
  if (is_editable()) {
    return View::has_height_for_width();
  }

  // When not editable, we assume that all text is supposed to be visible.
  return true;
}

void TextView::get_height_for_width(float width, float* min, float* max,
                                    float* preferred) {
  if (is_editable()) {
    View::get_height_for_width(width, min, max, preferred);
    return;
  }

  // NewGUI: a layout of its own at that width (Haiku recalculated its
  // lines and restored the text rectangle)
  float text_width = width;
  if (layout_data_.overridden) {
    text_width -= layout_data_.left_inset + layout_data_.right_inset;
  }
  const text::TextLayout layout(text::TextSystem::get_default(), text_,
                                layout_runs(),
                                {.width = text_width,
                                 .wrap = wrap_,
                                 .tab_width = tab_width_,
                                 .alignment = alignment_,
                                 .line_breaks = line_breaks()});
  proposed_line_break_.reset();
  float height = layout.height();
  if (layout_data_.overridden) {
    height += layout_data_.top_inset + layout_data_.bottom_inset;
  }

  if (min != nullptr) {
    *min = height;
  }
  if (max != nullptr) {
    *max = layout::size_unlimited;
  }
  if (preferred != nullptr) {
    *preferred = height;
  }
}

bool TextView::is_on_empty_last_line(std::int32_t offset) const {
  return !hide_typing_ && offset == text_length() && offset > 0 &&
         byte_at(offset - 1) == '\n';
}

void TextView::update_insets(const gfx::Rect& rect) {
  // do not update insets if set_insets() was called
  if (layout_data_.overridden) {
    return;
  }

  const gfx::Rect bounds = this->bounds();

  // we disallow negative insets, as they would cause parts of the
  // text to be hidden
  layout_data_.left_inset = rect.x0 >= bounds.x0 ? rect.x0 - bounds.x0 : 0;
  layout_data_.top_inset = rect.y0 >= bounds.y0 ? rect.y0 - bounds.y0 : 0;
  layout_data_.right_inset = bounds.x1 >= rect.x1 ? bounds.x1 - rect.x1 : 0;
  layout_data_.bottom_inset = bounds.y1 >= rect.y1 ? bounds.y1 - rect.y1 : 0;

  // only add default insets if text rect is set to bounds
  if (rect == bounds && (editable_ || selectable_)) {
    const float h_padding =
        look().default_label_spacing(text::TextSystem::get_default());
    const float h_inset = std::floor(h_padding / 2.0F);
    const float v_inset = 1;
    layout_data_.left_inset += h_inset;
    layout_data_.top_inset += v_inset;
    layout_data_.right_inset += h_inset;
    layout_data_.bottom_inset += v_inset;
  }
}

float TextView::text_width() const {
  return text_rect_.width() + layout_data_.left_inset +
         layout_data_.right_inset;
}

float TextView::full_text_height() const {
  return text_rect_.height() + layout_data_.top_inset +
         layout_data_.bottom_inset;
}

float TextView::uneditable_tint() {
  // Haiku's _UneditableTint(): darker on a light document background, else
  // a little lighter (Haiku's literal 0.853, between no_tint and lighten1)
  constexpr float lighten_uneditable_tint = 0.853F;
  const gfx::Color background =
      look::Palette::current().get(look::ColorRole::document_background);
  return look::details::perceived_brightness(background) > 127
             ? look::darken1_tint
             : lighten_uneditable_tint;
}

}  // namespace ngui::widgets
