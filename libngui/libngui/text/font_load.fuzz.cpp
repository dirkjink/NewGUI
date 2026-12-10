/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/gfx/shape.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/unicode_block.hpp>

NGUI_FUZZ_TARGET(FontLoad) {
  // What is tested: BFont::LoadFont() with arbitrary bytes as a font file
  // (the first byte chooses the face, 0 to 3), with a new bundled text
  // system each time; if it loads, the font measures and shapes a text of
  // Latin, Hebrew, Hangul and an emoji, tells its Unicode blocks and is
  // unloaded twice.
  // Success criteria: No crash or sanitizer report. A failed load leaves
  // the plain font. A loaded font has a family and style that Styles()
  // lists; its height, widths, bounds and glyph shapes are finite, one per
  // character; IncludesBlock() of each block's range agrees with Blocks();
  // the first unload succeeds and gives the plain font, the second gives
  // NotFound.
  // Why it matters: Programs load fonts from files and memory they do not
  // control; the name, style and post tables are read by NewGUI's own
  // code.
  //
  // Given
  if (data.empty()) {
    return;
  }
  const auto text = std::move(*ngui::text::FontTextSystem::CreateBundled());
  ngui::TextSystem::SetDefault(text.get());
  const auto bytes = std::as_bytes(data.subspan(1));
  ngui::BFont font;
  const std::string_view sample = "Aא한\U0001f600 ";

  // When
  const auto loaded = font.LoadFont(bytes, data[0] % 4);
  if (!loaded) {
    const bool plain = font == ngui::BFont::Plain();
    ngui::TextSystem::SetDefault(nullptr);
    NGUI_FUZZ_CHECK(plain);
    return;
  }
  std::string family;
  std::string style;
  font.GetFamilyAndStyle(&family, &style);
  const bool listed = text->Style(family, style).has_value();
  ngui::FontHeight height;
  font.GetHeight(&height);
  const float width = font.StringWidth(sample);
  const std::vector<float> escapements = font.GetEscapements(sample);
  const ngui::gfx::Rect bounds = font.BoundingBox();
  const auto shapes = font.GetGlyphShapes(sample);
  const ngui::BUnicodeBlock blocks = font.Blocks();
  bool blocksAgree = true;
  for (const ngui::BUnicodeBlockRange& range : ngui::kUnicodeBlockRanges) {
    blocksAgree = blocksAgree && font.IncludesBlock(range.start, range.end) ==
                                     blocks.Includes(range.block);
  }
  const auto unloaded = font.UnloadFont();
  const bool plain = font == ngui::BFont::Plain();
  const auto again = font.UnloadFont();
  ngui::TextSystem::SetDefault(nullptr);

  // Then
  NGUI_FUZZ_CHECK(!family.empty() && !style.empty() && listed);
  NGUI_FUZZ_CHECK(std::isfinite(height.ascent) &&
                  std::isfinite(height.descent) &&
                  std::isfinite(height.leading));
  NGUI_FUZZ_CHECK(std::isfinite(width));
  NGUI_FUZZ_CHECK(escapements.size() == 5 && shapes.size() == 5);
  for (const float escapement : escapements) {
    NGUI_FUZZ_CHECK(std::isfinite(escapement));
  }
  NGUI_FUZZ_CHECK(std::isfinite(bounds.x0) && std::isfinite(bounds.y0) &&
                  std::isfinite(bounds.x1) && std::isfinite(bounds.y1));
  NGUI_FUZZ_CHECK(blocksAgree);
  NGUI_FUZZ_CHECK(unloaded.has_value() && plain);
  NGUI_FUZZ_CHECK(!again.has_value() &&
                  again.error().code == ngui::ErrorCode::NotFound);
}
