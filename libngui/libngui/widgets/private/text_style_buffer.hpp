/*
 * Copyright 2001-2006, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The styles of a TextView's text (W5f): Haiku's BTextView::StyleBuffer
// with its "null style", the style of text inserted without styles of its
// own. Internal.

#include <optional>
#include <vector>

#include <libngui/gfx/color.hpp>
#include <libngui/support_defs.hpp>
#include <libngui/text/font.hpp>

namespace ngui::widgets::details {

// A font and a color; no color is the text view's text color (NewGUI:
// Haiku keeps a color in every style).
struct TextStyle {
  text::Font font;
  std::optional<gfx::Color> color;

  bool operator==(const TextStyle& other) const = default;
};

// A style from an offset on (Haiku's STEStyleRun).
struct TextStyleRunEntry {
  int32 offset;
  TextStyle style;
};

// Ported from Haiku: src/kits/interface/textview_support/StyleBuffer.cpp
// (commit b1d497bb69). NewGUI: one vector of runs, styles compared by value
// (Haiku: run descriptions pointing into a buffer of shared style
// records); no ascent and descent per record (the TextLayout measures).
class TextStyleBuffer {
 public:
  TextStyleBuffer(const text::Font& font, std::optional<gfx::Color> color);

  void invalidate_null_style();
  bool is_valid_null_style() const;
  // The null style becomes the style at \a offset, if it is not
  // valid.
  void sync_null_style(int32 offset);
  void set_null_style(text::FontModeFlags mode, const text::Font* font,
                      const std::optional<gfx::Color>* color, int32 offset);
  const TextStyle& null_style() const;

  // \a font and \a color, as far as \a mode says, from \a from to
  // \a to of a text of \a text_length; an empty range sets the null
  // style.
  void set_style_range(int32 from, int32 to, int32 text_length,
                       text::FontModeFlags mode, const text::Font* font,
                       const std::optional<gfx::Color>* color);
  TextStyle get_style(int32 offset) const;
  // The runs from \a start to \a end (inclusive, as Haiku's), their
  // offsets relative to \a start.
  std::vector<TextStyleRunEntry> get_style_range(int32 start, int32 end) const;
  void remove_style_range(int32 from, int32 to);
  // The font common to \a from to \a to: \a mode keeps what all
  // runs share; \a same_color whether they have one color.
  void continuous_get_style(text::Font* font, text::FontModeFlags* mode,
                            std::optional<gfx::Color>* color, bool* same_color,
                            int32 from, int32 to) const;

  // NewGUI: every style in \a from's family and style (the null
  // style too) in \a to's, keeping its size and the rest.
  void replace_font(const text::Font& from, const text::Font& to);
  int32 offset_to_run(int32 offset) const;
  void bump_offset(int32 delta, int32 index);
  int32 num_runs() const;
  const TextStyleRunEntry& run_at(int32 index) const;

 private:
  void remove_runs(int32 index, int32 count = 1);

  std::vector<TextStyleRunEntry> runs_;
  TextStyle null_style_;
  bool valid_null_style_ = true;
};

}  // namespace ngui::widgets::details
