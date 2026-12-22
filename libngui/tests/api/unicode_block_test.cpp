/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/text/unicode_block.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>

namespace {

using namespace ngui;

TEST(UnicodeBlockTest, BlocksCombineAsSets) {
  // What is tested: The union and intersection of the Latin and Hebrew
  // blocks, includes() and comparison.
  // Success criteria: The union includes both and the intersection with
  // one of them is that one; a block does not include the union; no block
  // is empty.
  // Why it matters: Programs pick fonts by testing blocks() against the
  // blocks they need (Haiku's unicode_block).
  //
  // Given
  const text::UnicodeBlock latin = text::basic_latin_block;
  const text::UnicodeBlock hebrew = text::hebrew_extended_block;

  // When
  const text::UnicodeBlock both = latin | hebrew;
  const text::UnicodeBlock common = both & hebrew;

  // Then
  EXPECT_TRUE(both.includes(latin));
  EXPECT_TRUE(both.includes(hebrew));
  EXPECT_EQ(common, hebrew);
  EXPECT_FALSE(latin.includes(both));
  EXPECT_NE(latin, text::UnicodeBlock());
  EXPECT_TRUE(latin.includes(text::UnicodeBlock()));
}

TEST(UnicodeBlockTest, TheRangesAscendAndHaveABlockEach) {
  // What is tested: unicode_block_ranges.
  // Success criteria: Each range starts after the one before ends and has
  // at least one code point; each has a block of its own, which no other
  // range has.
  // Why it matters: Font::blocks() walks the ranges and the font's code
  // points side by side; it relies on the order.
  //
  // Given
  const auto& ranges = text::unicode_block_ranges;

  // When / Then
  for (std::size_t i = 0; i < ranges.size(); i++) {
    EXPECT_LE(ranges.at(i).start, ranges.at(i).end) << i;
    EXPECT_GE(ranges.at(i).count(), 1U) << i;
    if (i > 0) {
      EXPECT_GT(ranges.at(i).start, ranges.at(i - 1).end) << i;
    }
    for (std::size_t j = 0; j < i; j++) {
      EXPECT_EQ(ranges.at(i).block & ranges.at(j).block, text::UnicodeBlock())
          << i << " " << j;
    }
  }
}

TEST(UnicodeBlockTest, ATextSystemThatCannotTellHasAllBlocks) {
  // What is tested: blocks() and includes_block() of the plain font with a
  // text system that does not know the code points of its fonts.
  // Success criteria: blocks() has all blocks, includes_block() is false.
  // Why it matters: As Haiku's when the app_server cannot answer: a
  // program that asks does not drop the font, one that checks does not
  // count on it.
  //
  // Given
  const test::FixedTextSystem text;
  const test::ScopedDefault<text::TextSystem> scoped_text(&text);
  const text::Font font;

  // When
  const text::UnicodeBlock blocks = font.blocks();
  const bool latin = font.includes_block(0x41, 0x5a);

  // Then
  for (const text::UnicodeBlockRange& range : text::unicode_block_ranges) {
    EXPECT_TRUE(blocks.includes(range.block))
        << static_cast<std::uint32_t>(range.start);
  }
  EXPECT_FALSE(latin);
}

}  // namespace
