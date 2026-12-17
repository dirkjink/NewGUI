/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"

#include <cmath>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/shape.hpp>  // IWYU pragma: keep, deletes a Shape
#include <libngui/text/font.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/text/unicode_block.hpp>

LIBNGUI_FUZZ_TARGET(FontLoad) {
  // What is tested: Font::load_font() with arbitrary bytes as a font file
  // (the first byte chooses the face, 0 to 3), with a new bundled text
  // system each time; if it loads, the font measures and shapes a text of
  // Latin, Hebrew, Hangul and an emoji, tells its Unicode blocks and is
  // unloaded twice.
  // Success criteria: No crash or sanitizer report. A failed load leaves
  // the plain font. A loaded font has a family and style that styles()
  // lists; its height, widths, bounds and glyph shapes are finite, one per
  // character; includes_block() of each block's range agrees with blocks();
  // the first unload succeeds and gives the plain font, the second gives
  // not_found.
  // Why it matters: Programs load fonts from files and memory they do not
  // control; the name, style and post tables are read by NewGUI's own
  // code.
  //
  // Given
  if (data.empty()) {
    return;
  }
  const auto text = std::move(*ngui::text::FontTextSystem::create_bundled());
  ngui::text::TextSystem::set_default(text.get());
  const auto bytes = std::as_bytes(data.subspan(1));
  ngui::text::Font font;
  const std::string_view sample = "Aא한\U0001f600 ";

  // When
  const auto loaded = font.load_font(bytes, data[0] % 4);
  if (!loaded) {
    const bool plain = font == ngui::text::Font::plain();
    ngui::text::TextSystem::set_default(nullptr);
    LIBNGUI_FUZZ_CHECK(plain);
    return;
  }
  std::string family;
  std::string style;
  family = font.family();
  style = font.style();
  const bool listed = text->style(family, style).has_value();
  ngui::text::FontHeight height{};
  height = font.height();
  const float width = font.string_width(sample);
  const std::vector<float> escapements = font.get_escapements(sample);
  const ngui::gfx::Rect bounds = font.bounding_box();
  const auto shapes = font.get_glyph_shapes(sample);
  const ngui::text::UnicodeBlock blocks = font.blocks();
  bool blocks_agree = true;
  for (const ngui::text::UnicodeBlockRange& range :
       ngui::text::unicode_block_ranges) {
    blocks_agree =
        blocks_agree && font.includes_block(range.start, range.end) ==
                            blocks.includes(range.block);
  }
  const auto unloaded = font.unload_font();
  const bool plain = font == ngui::text::Font::plain();
  const auto again = font.unload_font();
  ngui::text::TextSystem::set_default(nullptr);

  // Then
  LIBNGUI_FUZZ_CHECK(!family.empty() && !style.empty() && listed);
  LIBNGUI_FUZZ_CHECK(std::isfinite(height.ascent) &&
                     std::isfinite(height.descent) &&
                     std::isfinite(height.leading));
  LIBNGUI_FUZZ_CHECK(std::isfinite(width));
  LIBNGUI_FUZZ_CHECK(escapements.size() == 5 && shapes.size() == 5);
  for (const float escapement : escapements) {
    LIBNGUI_FUZZ_CHECK(std::isfinite(escapement));
  }
  LIBNGUI_FUZZ_CHECK(std::isfinite(bounds.x0) && std::isfinite(bounds.y0) &&
                     std::isfinite(bounds.x1) && std::isfinite(bounds.y1));
  LIBNGUI_FUZZ_CHECK(blocks_agree);
  LIBNGUI_FUZZ_CHECK(unloaded.has_value() && plain);
  LIBNGUI_FUZZ_CHECK(!again.has_value() &&
                     again.error().code == ngui::ErrorCode::not_found);
}
