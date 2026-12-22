/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/scoped_default.hpp"
#include <libngui/text/font.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/text/unicode_block.hpp>

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <utility>

namespace {

using namespace ngui;
using namespace ngui::text;

// tests/data/fonts/README.md: only the Hebrew letters
// א ב ג ו ל ם ע ש (U+05D0-05D2, U+05D5, U+05DC, U+05DD, U+05E2, U+05E9).
const std::string hebrew =
    std::string(LIBNGUI_TEST_FONTS_DIR) + "/NotoSansHebrew-Subset.ttf";

TEST(FontBlockTest, TheBundledFontHasTheLatinGreekAndCyrillicBlocks) {
  // What is tested: blocks() and includes_block() of the plain font of the
  // bundled text system (Noto Sans).
  // Success criteria: Its blocks include Basic Latin, Latin-1 Supplement,
  // Basic Greek and Cyrillic, not CJK Unified Ideographs or Hiragana;
  // includes_block() is true for A to Z and false for the emoticons
  // (U+1F600 to U+1F64F, beyond Haiku's list).
  // Why it matters: Programs choose a font for a script by its blocks
  // (Haiku's BFont::Blocks()).
  //
  // Given
  const auto text = std::move(*FontTextSystem::create_bundled());
  const test::ScopedDefault<text::TextSystem> scoped_text(text.get());
  const text::Font font;

  // When
  const text::UnicodeBlock blocks = font.blocks();
  const bool latin = font.includes_block(0x41, 0x5a);
  const bool emoticons = font.includes_block(0x1f600, 0x1f64f);

  // Then
  EXPECT_TRUE(blocks.includes(text::basic_latin_block |
                              text::latin1_supplement_block |
                              text::basic_greek_block | text::cyrillic_block));
  EXPECT_FALSE(blocks.includes(text::cjk_unified_ideographs_block));
  EXPECT_FALSE(blocks.includes(text::hiragana_block));
  EXPECT_TRUE(latin);
  EXPECT_FALSE(emoticons);
}

TEST(FontBlockTest, ALoadedFontHasOnlyItsOwnCodePoints) {
  // What is tested: blocks() and includes_block() of the Hebrew test font,
  // which has eight letters only.
  // Success criteria: Its blocks are Hebrew Extended (U+05D0-05FF) and no
  // Latin or Arabic block; includes_block() is true for alef alone and for
  // a range around ש, false for dalet and he (U+05D3-05D4, not in it) and
  // for the Arabic block.
  // Why it matters: includes_block() asks for the code points themselves,
  // not just for the block of the first one.
  //
  // Given
  const auto text = std::move(*FontTextSystem::create_bundled());
  const test::ScopedDefault<text::TextSystem> scoped_text(text.get());
  text::Font font;
  ASSERT_TRUE(font.load_font(hebrew).has_value());

  // When
  const text::UnicodeBlock blocks = font.blocks();
  const bool alef = font.includes_block(0x05d0, 0x05d0);
  const bool around_shin = font.includes_block(0x05e3, 0x05ef);
  const bool dalet_and_he = font.includes_block(0x05d3, 0x05d4);
  const bool arabic = font.includes_block(0x0600, 0x06ff);

  // Then
  EXPECT_TRUE(blocks.includes(text::hebrew_extended_block));
  EXPECT_FALSE(blocks.includes(text::basic_latin_block));
  EXPECT_FALSE(blocks.includes(text::basic_arabic_block));
  EXPECT_FALSE(blocks.includes(text::arabic_extended_block));
  EXPECT_TRUE(alef);
  EXPECT_TRUE(around_shin);
  EXPECT_FALSE(dalet_and_he);
  EXPECT_FALSE(arabic);
}

}  // namespace
