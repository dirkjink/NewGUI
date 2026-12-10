/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/text/font.hpp>

#include <memory>
#include <string>

#include <gtest/gtest.h>

#include <libngui/text/font_text_system.hpp>
#include <libngui/text/unicode_block.hpp>

namespace {

using namespace ngui;
using namespace ngui::text;

// tests/data/fonts/README.md: only the Hebrew letters
// א ב ג ו ל ם ע ש (U+05D0-05D2, U+05D5, U+05DC, U+05DD, U+05E2, U+05E9).
const std::string kHebrew =
    std::string(NGUI_TEST_FONTS_DIR) + "/NotoSansHebrew-Subset.ttf";

TEST(FontBlockTest, TheBundledFontHasTheLatinGreekAndCyrillicBlocks) {
  // What is tested: Blocks() and IncludesBlock() of the plain font of the
  // bundled text system (Noto Sans).
  // Success criteria: Its blocks include Basic Latin, Latin-1 Supplement,
  // Basic Greek and Cyrillic, not CJK Unified Ideographs or Hiragana;
  // IncludesBlock() is true for A to Z and false for the emoticons
  // (U+1F600 to U+1F64F, beyond Haiku's list).
  // Why it matters: Programs choose a font for a script by its blocks
  // (Haiku's BFont::Blocks()).
  //
  // Given
  const auto text = std::move(*FontTextSystem::CreateBundled());
  TextSystem::SetDefault(text.get());
  const BFont font;

  // When
  const BUnicodeBlock blocks = font.Blocks();
  const bool latin = font.IncludesBlock(0x41, 0x5a);
  const bool emoticons = font.IncludesBlock(0x1f600, 0x1f64f);
  TextSystem::SetDefault(nullptr);

  // Then
  EXPECT_TRUE(blocks.Includes(kBasicLatinBlock | kLatin1SupplementBlock |
                              kBasicGreekBlock | kCyrillicBlock));
  EXPECT_FALSE(blocks.Includes(kCJKUnifiedIdeographsBlock));
  EXPECT_FALSE(blocks.Includes(kHiraganaBlock));
  EXPECT_TRUE(latin);
  EXPECT_FALSE(emoticons);
}

TEST(FontBlockTest, ALoadedFontHasOnlyItsOwnCodePoints) {
  // What is tested: Blocks() and IncludesBlock() of the Hebrew test font,
  // which has eight letters only.
  // Success criteria: Its blocks are Hebrew Extended (U+05D0-05FF) and no
  // Latin or Arabic block; IncludesBlock() is true for alef alone and for
  // a range around ש, false for dalet and he (U+05D3-05D4, not in it) and
  // for the Arabic block.
  // Why it matters: IncludesBlock() asks for the code points themselves,
  // not just for the block of the first one.
  //
  // Given
  const auto text = std::move(*FontTextSystem::CreateBundled());
  TextSystem::SetDefault(text.get());
  BFont font;
  ASSERT_TRUE(font.LoadFont(kHebrew).has_value());

  // When
  const BUnicodeBlock blocks = font.Blocks();
  const bool alef = font.IncludesBlock(0x05d0, 0x05d0);
  const bool aroundShin = font.IncludesBlock(0x05e3, 0x05ef);
  const bool daletAndHe = font.IncludesBlock(0x05d3, 0x05d4);
  const bool arabic = font.IncludesBlock(0x0600, 0x06ff);
  TextSystem::SetDefault(nullptr);

  // Then
  EXPECT_TRUE(blocks.Includes(kHebrewExtendedBlock));
  EXPECT_FALSE(blocks.Includes(kBasicLatinBlock));
  EXPECT_FALSE(blocks.Includes(kBasicArabicBlock));
  EXPECT_FALSE(blocks.Includes(kArabicExtendedBlock));
  EXPECT_TRUE(alef);
  EXPECT_TRUE(aroundShin);
  EXPECT_FALSE(daletAndHe);
  EXPECT_FALSE(arabic);
}

}  // namespace
