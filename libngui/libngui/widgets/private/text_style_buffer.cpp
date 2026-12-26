// SPDX-FileCopyrightText: 2001-2006 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Marc Flerackers <mflerackers@androme.be>
// SPDX-FileContributor: Stefano Ceccherini <burton666@libero.it>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/textview_support/StyleBuffer.cpp
// (commit b1d497bb69); the differences are at details::TextStyleBuffer.

#include <libngui/widgets/private/text_style_buffer.hpp>

#include <libngui/gfx/color.hpp>
#include <libngui/text/font.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ngui::widgets::details {

namespace {

void set_style_from_mode(text::FontModeFlags mode, const text::Font* from_font,
                         text::Font* to_font,
                         const std::optional<gfx::Color>* from_color,
                         std::optional<gfx::Color>* to_color) {
  if (from_font != nullptr && to_font != nullptr) {
    if (mode.has(text::FontMode::family_and_style)) {
      std::string family;
      std::string style;
      family = from_font->family();
      style = from_font->style();
      (void)to_font->set_family_and_style(family, style);
    }

    if (mode.has(text::FontMode::face)) {
      (void)to_font->set_face(from_font->face());
    }

    if (mode.has(text::FontMode::size)) {
      to_font->set_size(from_font->size());
    }

    // NewGUI: no shear and false bold width
  }

  if (from_color != nullptr && to_color != nullptr &&
      (mode.is_empty() || mode == text::font_all)) {
    *to_color = *from_color;
  }
}

// Haiku's FixupMode(): clears from \a mode what the styles do not share.
// NewGUI: family and style are compared by name (Haiku compared the whole
// fonts, so that different sizes cleared B_FONT_FAMILY_AND_STYLE too), and
// the face is compared as well (Haiku left B_FONT_FACE set whatever the
// faces; TextStyleBufferTest.WhatTheFirstRunsDoNotShareStaysCleared).
void fixup_mode(const TextStyle& first_style, const TextStyle& other_style,
                text::FontModeFlags& mode, bool& same_color) {
  if (mode.has(text::FontMode::family_and_style)) {
    std::string first_family;
    std::string first_style_name;
    std::string other_family;
    std::string other_style_name;
    first_family = first_style.font.family();
    first_style_name = first_style.font.style();
    other_family = other_style.font.family();
    other_style_name = other_style.font.style();
    if (first_family != other_family || first_style_name != other_style_name) {
      mode &= ~text::FontModeFlags(text::FontMode::family_and_style);
    }
  }
  if (mode.has(text::FontMode::face)) {
    if (first_style.font.face() != other_style.font.face()) {
      mode &= ~text::FontModeFlags(text::FontMode::face);
    }
  }
  if (mode.has(text::FontMode::size)) {
    if (first_style.font.size() != other_style.font.size()) {
      mode &= ~text::FontModeFlags(text::FontMode::size);
    }
  }
  if (first_style.color != other_style.color) {
    same_color = false;
  }
}

// continuous_get_style()'s answer: \a style, \a mode and \a one_color
// into those of the out parameters that are not nullptr.
void put_style(const TextStyle& style, text::FontModeFlags mode, bool one_color,
               text::Font* out_font, text::FontModeFlags* io_mode,
               std::optional<gfx::Color>* out_color, bool* same_color) {
  if (io_mode != nullptr) {
    *io_mode = mode;
  }
  if (out_font != nullptr) {
    *out_font = style.font;
  }
  if (out_color != nullptr) {
    *out_color = style.color;
  }
  if (same_color != nullptr) {
    *same_color = one_color;
  }
}

}  // namespace

TextStyleBuffer::TextStyleBuffer(const text::Font& font,
                                 std::optional<gfx::Color> color)
    : null_style_{.font = font, .color = color} {}

void TextStyleBuffer::invalidate_null_style() { valid_null_style_ = false; }

bool TextStyleBuffer::is_valid_null_style() const { return valid_null_style_; }

void TextStyleBuffer::sync_null_style(std::int32_t offset) {
  if (valid_null_style_ || runs_.empty()) {
    return;
  }

  null_style_ = runs_[static_cast<std::size_t>(offset_to_run(offset))].style;

  valid_null_style_ = true;
}

void TextStyleBuffer::set_null_style(text::FontModeFlags mode,
                                     const text::Font* font,
                                     const std::optional<gfx::Color>* color,
                                     std::int32_t offset) {
  if (!valid_null_style_ && !runs_.empty()) {
    null_style_ =
        runs_[static_cast<std::size_t>(offset_to_run(offset - 1))].style;
  }

  set_style_from_mode(mode, font, &null_style_.font, color, &null_style_.color);

  valid_null_style_ = true;
}

const TextStyle& TextStyleBuffer::null_style() const { return null_style_; }

void TextStyleBuffer::replace_font(const text::Font& from,
                                   const text::Font& to) {
  std::string from_family;
  std::string from_style;
  std::string to_family;
  std::string to_style;
  from_family = from.family();
  from_style = from.style();
  to_family = to.family();
  to_style = to.style();
  const auto replace = [&](text::Font& font) {
    std::string family;
    std::string style;
    family = font.family();
    style = font.style();
    if (family == from_family && style == from_style) {
      (void)font.set_family_and_style(to_family, to_style);
    }
  };
  for (TextStyleRunEntry& run : runs_) {
    replace(run.style.font);
  }
  replace(null_style_.font);
}

void TextStyleBuffer::set_style_range(std::int32_t from_offset,
                                      std::int32_t to_offset,
                                      std::int32_t text_len,
                                      text::FontModeFlags mode,
                                      const text::Font* font,
                                      const std::optional<gfx::Color>* color) {
  // Copies, as Haiku's pointers into the null style stay valid while it
  // changes.
  const TextStyle null_style = null_style_;
  if (font == nullptr) {
    font = &null_style.font;
  }

  if (color == nullptr) {
    color = &null_style.color;
  }

  if (from_offset == to_offset) {
    set_null_style(mode, font, color, from_offset);
    return;
  }

  // NewGUI: within the text; a reversed range styles nothing
  to_offset = std::min(to_offset, text_len);
  if (from_offset >= to_offset) {
    return;
  }

  if (runs_.empty()) {
    // the first run: the font and color as given
    runs_.push_back({.offset = from_offset,
                     .style = TextStyle{.font = *font, .color = *color}});
    return;
  }

  std::int32_t offset = from_offset;
  std::int32_t run_index = offset_to_run(offset);
  TextStyle last_style;
  while (offset < to_offset) {
    const TextStyleRunEntry run_desc =
        runs_[static_cast<std::size_t>(run_index)];
    std::int32_t run_end = text_len;
    if (run_index < num_runs() - 1) {
      // NOLINTNEXTLINE(bugprone-misplaced-widening-cast): a valid index in int
      run_end = runs_[static_cast<std::size_t>(run_index + 1)].offset;
    }

    TextStyle style = run_desc.style;
    set_style_from_mode(mode, font, &style.font, color, &style.color);
    last_style = style;

    if (run_desc.offset == offset && run_index > 0 &&
        runs_[static_cast<std::size_t>(run_index - 1)].style == style) {
      remove_runs(run_index);
      run_index--;
    }

    if (style != run_desc.style) {
      if (offset > run_desc.offset) {
        runs_.insert(runs_.begin() + run_index + 1,
                     {.offset = offset, .style = style});
        run_index++;
      } else {
        runs_[static_cast<std::size_t>(run_index)].style = style;
      }

      if (to_offset < run_end) {
        runs_.insert(runs_.begin() + run_index + 1,
                     {.offset = to_offset, .style = run_desc.style});
      }
    }

    run_index++;
    offset = run_end;
  }

  if (offset == to_offset && run_index < num_runs() &&
      runs_[static_cast<std::size_t>(run_index)].style == last_style) {
    remove_runs(run_index);
  }
}

TextStyle TextStyleBuffer::get_style(std::int32_t offset) const {
  if (runs_.empty()) {
    return null_style_;
  }

  return runs_[static_cast<std::size_t>(offset_to_run(offset))].style;
}

std::vector<TextStyleRunEntry> TextStyleBuffer::get_style_range(
    std::int32_t start_offset, std::int32_t end_offset) const {
  if (runs_.empty()) {
    return {{.offset = 0, .style = null_style_}};
  }

  const std::int32_t start_index = offset_to_run(start_offset);
  const std::int32_t end_index = offset_to_run(end_offset);

  std::int32_t num_styles = end_index - start_index + 1;
  num_styles = std::max(num_styles, 1);

  std::vector<TextStyleRunEntry> result;
  for (std::int32_t index = 0; index < num_styles; index++) {
    const std::int32_t run_index = start_index + index;
    TextStyleRunEntry run = runs_[static_cast<std::size_t>(run_index)];
    run.offset -= start_offset;
    run.offset = std::max(run.offset, 0);
    result.push_back(run);
  }

  return result;
}

void TextStyleBuffer::remove_style_range(std::int32_t from_offset,
                                         std::int32_t to_offset) {
  if (runs_.empty()) {
    return;
  }

  std::int32_t from_index = offset_to_run(from_offset);
  std::int32_t to_index = offset_to_run(to_offset) - 1;

  const std::int32_t count = to_index - from_index;
  if (count > 0) {
    remove_runs(from_index + 1, count);
    to_index = from_index;
  }

  bump_offset(from_offset - to_offset, from_index + 1);

  if (to_index == from_index && to_index < num_runs() - 1) {
    // NOLINTNEXTLINE(bugprone-misplaced-widening-cast): a valid index in int
    runs_[static_cast<std::size_t>(to_index + 1)].offset = from_offset;
  }

  if (from_index < num_runs() - 1) {
    if (runs_[static_cast<std::size_t>(from_index)].offset
        // A valid index in int.
        // NOLINTNEXTLINE(bugprone-misplaced-widening-cast)
        == runs_[static_cast<std::size_t>(from_index + 1)].offset) {
      remove_runs(from_index);
      from_index--;
    }
  }

  if (from_index >= 0 && from_index < num_runs() - 1) {
    if (runs_[static_cast<std::size_t>(from_index)].style
        // A valid index in int.
        // NOLINTNEXTLINE(bugprone-misplaced-widening-cast)
        == runs_[static_cast<std::size_t>(from_index + 1)].style) {
      remove_runs(from_index + 1);
    }
  }
}

void TextStyleBuffer::continuous_get_style(text::Font* out_font,
                                           text::FontModeFlags* io_mode,
                                           std::optional<gfx::Color>* out_color,
                                           bool* same_color,
                                           std::int32_t from_offset,
                                           std::int32_t to_offset) const {
  text::FontModeFlags mode = text::font_all;

  if (runs_.empty()) {
    put_style(null_style_, mode, true, out_font, io_mode, out_color,
              same_color);
    return;
  }

  const std::int32_t from_index = offset_to_run(from_offset);
  const std::int32_t to_index = offset_to_run(to_offset - 1);

  if (from_index == to_index) {
    const TextStyle& style = runs_[static_cast<std::size_t>(from_index)].style;

    put_style(style, mode, true, out_font, io_mode, out_color, same_color);
  } else {
    bool one_color = true;
    const TextStyle the_style = runs_[static_cast<std::size_t>(to_index)].style;

    for (std::int32_t i = from_index; i < to_index; i++) {
      fixup_mode(runs_[static_cast<std::size_t>(i)].style, the_style, mode,
                 one_color);
    }

    put_style(the_style, mode, one_color, out_font, io_mode, out_color,
              same_color);
  }
}

std::int32_t TextStyleBuffer::offset_to_run(std::int32_t offset) const {
  // Haiku's _BStyleRunDescBuffer_::OffsetToRun(): a binary search
  const auto item_count = static_cast<std::int32_t>(runs_.size());
  if (item_count <= 1) {
    return 0;
  }

  std::int32_t min_index = 0;
  std::int32_t max_index = item_count;
  std::int32_t index = 0;

  while (min_index < max_index) {
    index = (min_index + max_index) >> 1;
    if (offset >= runs_[static_cast<std::size_t>(index)].offset) {
      if (index >= item_count - 1
          // A valid index in int.
          // NOLINTNEXTLINE(bugprone-misplaced-widening-cast)
          || offset < runs_[static_cast<std::size_t>(index + 1)].offset) {
        break;
      }
      min_index = index + 1;

    } else {
      max_index = index;
    }
  }

  return index;
}

void TextStyleBuffer::bump_offset(std::int32_t delta, std::int32_t index) {
  for (std::int32_t i = std::max(index, 0); i < num_runs(); i++) {
    runs_[static_cast<std::size_t>(i)].offset += delta;
  }
}

std::int32_t TextStyleBuffer::num_runs() const {
  return static_cast<std::int32_t>(runs_.size());
}

const TextStyleRunEntry& TextStyleBuffer::run_at(std::int32_t index) const {
  return runs_[static_cast<std::size_t>(index)];
}

void TextStyleBuffer::remove_runs(std::int32_t index, std::int32_t count) {
  runs_.erase(runs_.begin() + index, runs_.begin() + index + count);
}

}  // namespace ngui::widgets::details
