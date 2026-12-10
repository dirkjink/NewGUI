/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/text/unicode_block.hpp>

#include <cstddef>
#include <cstdint>

#include <gtest/gtest.h>

#include <libngui/text/font.hpp>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;

TEST(UnicodeBlockTest, BlocksCombineAsSets) {
  // What is tested: The union and intersection of the Latin and Hebrew
  // blocks, Includes() and comparison.
  // Success criteria: The union includes both and the intersection with
  // one of them is that one; a block does not include the union; no block
  // is empty.
  // Why it matters: Programs pick fonts by testing Blocks() against the
  // blocks they need (Haiku's unicode_block).
  //
  // Given
  const BUnicodeBlock latin = kBasicLatinBlock;
  const BUnicodeBlock hebrew = kHebrewExtendedBlock;

  // When
  const BUnicodeBlock both = latin | hebrew;
  const BUnicodeBlock common = both & hebrew;

  // Then
  EXPECT_TRUE(both.Includes(latin));
  EXPECT_TRUE(both.Includes(hebrew));
  EXPECT_EQ(common, hebrew);
  EXPECT_FALSE(latin.Includes(both));
  EXPECT_NE(latin, BUnicodeBlock());
  EXPECT_TRUE(latin.Includes(BUnicodeBlock()));
}

TEST(UnicodeBlockTest, TheRangesAscendAndHaveABlockEach) {
  // What is tested: kUnicodeBlockRanges.
  // Success criteria: Each range starts after the one before ends and has
  // at least one code point; each has a block of its own, which no other
  // range has.
  // Why it matters: BFont::Blocks() walks the ranges and the font's code
  // points side by side; it relies on the order.
  //
  // Given
  const auto& ranges = kUnicodeBlockRanges;

  // When / Then
  for (std::size_t i = 0; i < ranges.size(); i++) {
    EXPECT_LE(ranges[i].start, ranges[i].end) << i;
    EXPECT_GE(ranges[i].Count(), 1u) << i;
    if (i > 0) {
      EXPECT_GT(ranges[i].start, ranges[i - 1].end) << i;
    }
    for (std::size_t j = 0; j < i; j++) {
      EXPECT_EQ(ranges[i].block & ranges[j].block, BUnicodeBlock())
          << i << " " << j;
    }
  }
}

TEST(UnicodeBlockTest, ATextSystemThatCannotTellHasAllBlocks) {
  // What is tested: Blocks() and IncludesBlock() of the plain font with a
  // text system that does not know the code points of its fonts.
  // Success criteria: Blocks() has all blocks, IncludesBlock() is false.
  // Why it matters: As Haiku's when the app_server cannot answer: a
  // program that asks does not drop the font, one that checks does not
  // count on it.
  //
  // Given
  const test::FixedTextSystem text;
  TextSystem::SetDefault(&text);
  const BFont font;

  // When
  const BUnicodeBlock blocks = font.Blocks();
  const bool latin = font.IncludesBlock(0x41, 0x5a);
  TextSystem::SetDefault(nullptr);

  // Then
  for (const BUnicodeBlockRange& range : kUnicodeBlockRanges) {
    EXPECT_TRUE(blocks.Includes(range.block))
        << static_cast<std::uint32_t>(range.start);
  }
  EXPECT_FALSE(latin);
}

}  // namespace
