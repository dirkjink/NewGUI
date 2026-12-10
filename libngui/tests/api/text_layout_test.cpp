/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/text/text_layout.hpp>

#include <array>
#include <chrono>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using ngui::test::FixedTextSystem;

// FixedTextSystem with a taller bold font: ascent 15.
class TallBold : public FixedTextSystem {
 public:
  FontHeight Height(FontRole role) const override {
    return role == FontRole::Bold ? FontHeight{15, 3, 1} : FontHeight{9, 3, 1};
  }
};

// The [start, end) of each line.
std::vector<std::pair<std::size_t, std::size_t>> Lines(
    const TextLayout& layout) {
  std::vector<std::pair<std::size_t, std::size_t>> lines;
  lines.reserve(static_cast<std::size_t>(layout.CountLines()));
  for (int32 i = 0; i < layout.CountLines(); i++) {
    lines.emplace_back(layout.LineAt(i).start, layout.LineAt(i).end);
  }
  return lines;
}

using Ranges = std::vector<std::pair<std::size_t, std::size_t>>;

TEST(TextLayoutTest, LinesWrapAsInHaikusTextView) {
  // What is tested: "Hello world foo" (7 px per byte, ascent 9, descent
  // 3, leading 1) wrapped at a width of 50; "abcdefghij" at a width of 30;
  // "ab\n\ncd\n" without wrapping.
  // Success criteria: As Haiku's _FindLineBreak() with its width of 49:
  // "Hello " fits (the trailing space hangs over), "world " does not, so
  // the lines are "Hello ", "world ", "foo"; each line is
  // ceil(9 + 3 + 1) + 1 = 14 high, 42 in all; a line's width counts its
  // trailing space (Haiku's LineWidth()). A word wider than the line is
  // broken where the next grapheme reaches the width: 4 bytes (28 px) per
  // line. Line breaks end lines; a final one is followed by an empty line.
  // Why it matters: BTextView lays its text out like Haiku's, so text
  // wraps at the same places.
  //
  // Given
  const FixedTextSystem text;

  // When
  const TextLayout wrapped(text, "Hello world foo", FontRole::Plain,
                           {.width = 50});
  const TextLayout word(text, "abcdefghij", FontRole::Plain, {.width = 30});
  const TextLayout breaks(text, "ab\n\ncd\n", FontRole::Plain, {.wrap = false});

  // Then
  EXPECT_EQ(Lines(wrapped), (Ranges{{0, 6}, {6, 12}, {12, 15}}));
  EXPECT_EQ(wrapped.LineAt(1).top, 14);
  EXPECT_EQ(wrapped.LineAt(2).top, 28);
  EXPECT_EQ(wrapped.Height(), 42);
  EXPECT_EQ(wrapped.LineAt(0).width, 42);
  EXPECT_EQ(wrapped.LineAt(2).width, 21);
  EXPECT_EQ(wrapped.Baseline(1), 14 + 9 + 1);
  EXPECT_EQ(Lines(word), (Ranges{{0, 4}, {4, 8}, {8, 10}}));
  EXPECT_EQ(Lines(breaks), (Ranges{{0, 3}, {3, 4}, {4, 7}, {7, 7}}));
  EXPECT_EQ(breaks.LineAt(0).width, 14);
  EXPECT_EQ(breaks.Height(), 56);
}

TEST(TextLayoutTest, PointsAndOffsetsAsInHaikusTextView) {
  // What is tested: PointAt() and OffsetAt() of "Hello world foo" wrapped
  // at 50, and of "ab\n" (no wrapping).
  // Success criteria: The caret after "H" is at (7, 0) with the line's
  // height 14; the offset where a line wraps belongs to the next line,
  // (0, 14). A point hits the nearer side of a character; right of a
  // wrapped line it gives the offset before the hanging space, right of a
  // line with a line break the offset before it; above the text 0, below
  // it the end. The empty last line after "ab\n" has its caret at (0, 14),
  // as high as the font without leading (Haiku's _NullStyleHeight(),
  // ceil(9 + 3 + 1)).
  // Why it matters: Clicks place the caret and the caret is drawn where
  // Haiku's would be.
  //
  // Given
  const FixedTextSystem text;
  const TextLayout layout(text, "Hello world foo", FontRole::Plain,
                          {.width = 50});
  const TextLayout breaks(text, "ab\n", FontRole::Plain, {.wrap = false});
  float height = 0;
  float lastHeight = 0;

  // When
  const gfx::Point afterH = layout.PointAt(1, &height);
  const gfx::Point wrapped = layout.PointAt(6);
  const gfx::Point last = breaks.PointAt(3, &lastHeight);

  // Then
  EXPECT_EQ(afterH, (gfx::Point{7, 0}));
  EXPECT_EQ(height, 14);
  EXPECT_EQ(wrapped, (gfx::Point{0, 14}));
  EXPECT_EQ(layout.OffsetAt({10, 5}), 1u);
  EXPECT_EQ(layout.OffsetAt({12, 5}), 2u);
  EXPECT_EQ(layout.OffsetAt({200, 5}), 5u);
  EXPECT_EQ(layout.OffsetAt({200, 20}), 11u);
  EXPECT_EQ(layout.OffsetAt({200, 30}), 15u);
  EXPECT_EQ(layout.OffsetAt({5, -1}), 0u);
  EXPECT_EQ(layout.OffsetAt({5, 100}), 15u);
  EXPECT_EQ(breaks.OffsetAt({100, 5}), 2u);
  EXPECT_EQ(breaks.LineAtOffset(3), 1);
  EXPECT_EQ(last, (gfx::Point{0, 14}));
  EXPECT_EQ(lastHeight, 13);
}

TEST(TextLayoutTest, AlignmentTabsAndRoles) {
  // What is tested: "ab" centered and right aligned in a width of 100;
  // "a\tb" with tab stops every 28; "ab cd" with "cd" in a taller bold
  // font; a selection across two lines of "Hello world foo".
  // Success criteria: Centered, the line moves right by round((100 -
  // 14) / 2) = 43, right aligned by 86, and points and hits follow it. The
  // tab after "a" (7) reaches the stop at 28. The bold run raises the
  // line's ascent to 15, its height to ceil(15 + 4) + 1 = 20. The
  // selection from 3 to 9 is one rectangle per line: (21, 0, 42, 14) and
  // (0, 14, 21, 28).
  // Why it matters: Text views align their lines, expand tabs and mix
  // styles as in Haiku.
  //
  // Given
  const TallBold text;
  const std::array<TextStyleRun, 2> runs = {
      TextStyleRun{0, text.RoleFont(FontRole::Plain)},
      TextStyleRun{3, text.RoleFont(FontRole::Bold)}};

  // When
  const TextLayout centered(
      text, "ab", FontRole::Plain,
      {.width = 100, .alignment = BHorizontalAlignment::Center});
  const TextLayout right(
      text, "ab", FontRole::Plain,
      {.width = 100, .alignment = BHorizontalAlignment::Right});
  const TextLayout tabs(text, "a\tb", FontRole::Plain, {.wrap = false});
  const TextLayout styled(text, "ab cd", runs, {.wrap = false});
  const TextLayout wrapped(text, "Hello world foo", FontRole::Plain,
                           {.width = 50});

  // Then
  EXPECT_EQ(centered.PointAt(0).x, 43);
  EXPECT_EQ(centered.OffsetAt({50, 5}), 1u);
  EXPECT_EQ(right.PointAt(2).x, 100);
  EXPECT_EQ(tabs.PointAt(2).x, 28);
  EXPECT_EQ(tabs.PointAt(3).x, 35);
  EXPECT_EQ(styled.LineAt(0).ascent, 15);
  EXPECT_EQ(styled.LineHeight(0), 20);
  EXPECT_EQ(wrapped.SelectionRects(9, 3),
            (std::vector<gfx::Rect>{{21, 0, 42, 14}, {0, 14, 21, 28}}));
}

TEST(TextLayoutTest, TheCaretMovesByGraphemes) {
  // What is tested: The default boundaries of "a\xC3\xA9 b-c\n" ("aé b-c"
  // and a line break) and moving the caret over it.
  // Success criteria: Right of offset 1 the caret skips the two bytes of
  // "é" to 3, left of 3 back to 1; word boundaries lie around "a\xC3\xA9",
  // "b" and "c"; a line may begin after the space; the line break is
  // mandatory. The ends are boundaries of every kind but Line.
  // Why it matters: The caret never stands inside a character; double
  // clicks and Option+arrows find words.
  //
  // Given
  const FixedTextSystem text;
  const TextLayout layout(text, "a\xC3\xA9 b-c\n", FontRole::Plain,
                          {.wrap = false});

  // When / Then
  EXPECT_EQ(layout.CaretRight(1), 3u);
  EXPECT_EQ(layout.CaretLeft(3), 1u);
  EXPECT_EQ(layout.NextBoundary(0, TextBoundary::Word), 3u);
  EXPECT_EQ(layout.NextBoundary(3, TextBoundary::Word), 4u);
  EXPECT_EQ(layout.NextBoundary(4, TextBoundary::Word), 5u);
  EXPECT_EQ(layout.PreviousBoundary(7, TextBoundary::Word), 6u);
  EXPECT_TRUE(layout.IsBoundary(4, TextBoundary::Line));
  EXPECT_FALSE(layout.IsBoundary(3, TextBoundary::Line));
  EXPECT_TRUE(layout.IsBoundary(8, TextBoundary::MandatoryLine));
  EXPECT_TRUE(layout.IsBoundary(0, TextBoundary::Word));
  EXPECT_EQ(layout.CaretRight(8), 8u);
  EXPECT_EQ(layout.CaretLeft(0), 0u);
}

TEST(TextLayoutTest, HiddenTextIsBulletsAtTheTextsOffsets) {
  // What is tested: "a\xC3\xA9 b\nc" ("aé b", a line break, "c": 7
  // bytes, 6 characters) laid out hidden, without wrapping and wrapped at
  // 50 pixels, beside "\u2022" six times (FixedTextSystem: 7 pixels a
  // byte, so 21 a bullet).
  // Success criteria: Hidden, it is one line as wide as the six bullets;
  // the caret at each character's first byte stands where the bullet's
  // does (offset 3, after "é", at 42); the caret moves by characters
  // (right of 1 is 3); the only word is the whole text, and no line may
  // begin inside it; wrapped at 50 pixels, it breaks after two bullets
  // (where they no longer fit), not at the space or the line break.
  // Why it matters: A password field shows nothing of the password but
  // its length (Haiku's password mode); its offsets stay the text's, so
  // editing works as in any text view.
  //
  // Given
  const FixedTextSystem text;
  const std::string_view secret = "a\xC3\xA9 b\nc";
  std::string bullets;
  for (int i = 0; i < 6; i++) {
    bullets += "\u2022";
  }

  // When
  const TextLayout hidden(text, secret, FontRole::Plain,
                          {.wrap = false, .hideText = true});
  const TextLayout shown(text, bullets, FontRole::Plain, {.wrap = false});
  const TextLayout wrapped(text, secret, FontRole::Plain,
                           {.width = 50, .hideText = true});

  // Then
  EXPECT_EQ(hidden.CountLines(), 1);
  EXPECT_EQ(hidden.MaxWidth(), shown.MaxWidth());
  EXPECT_EQ(hidden.MaxWidth(), 126.0f);
  EXPECT_EQ(hidden.PointAt(1).x, 21.0f);
  EXPECT_EQ(hidden.PointAt(3).x, 42.0f);
  EXPECT_EQ(hidden.PointAt(7).x, 126.0f);
  EXPECT_EQ(hidden.OffsetAt({43, 5}), 3u);
  EXPECT_EQ(hidden.CaretRight(1), 3u);
  EXPECT_EQ(hidden.CaretLeft(3), 1u);
  EXPECT_EQ(hidden.NextBoundary(0, TextBoundary::Word), 7u);
  EXPECT_EQ(hidden.PreviousBoundary(7, TextBoundary::Word), 0u);
  EXPECT_FALSE(hidden.IsBoundary(4, TextBoundary::Line));
  EXPECT_FALSE(hidden.IsBoundary(6, TextBoundary::MandatoryLine));
  EXPECT_FALSE(hidden.HasRightToLeft());
  ASSERT_GE(wrapped.CountLines(), 2);
  EXPECT_EQ(wrapped.LineAt(0).end, 3u);
  EXPECT_EQ(wrapped.LineAt(0).width, 42.0f);
}

// FixedTextSystem that counts the bytes it shapes.
class CountingTextSystem : public FixedTextSystem {
 public:
  ShapedText Shape(std::string_view text, FontRole role) const override {
    shapedBytes += text.size();
    return FixedTextSystem::Shape(text, role);
  }

  mutable std::size_t shapedBytes = 0;
};

TEST(TextLayoutTest, AWordWiderThanManyLinesIsNotMeasuredWholeForEachLine) {
  // What is tested: 20000 bytes of "x" without a break opportunity,
  // wrapped at a width of 200 (7 px per byte), with a text system that
  // counts the bytes it shapes.
  // Success criteria: The word is broken between graphemes as before: 28
  // bytes (196 px) per line, 715 lines. All lines together shape fewer
  // than 20 times the text's bytes (measuring the rest of the word for
  // each line shaped about 360 times as many).
  // Why it matters: Finding 6 of the defect analysis of 2026-12-06: a
  // long base64 or hex blob stalled the window thread on every keystroke,
  // and the nightly fuzz run of styled text timed out.
  //
  // Given
  const CountingTextSystem text;
  const std::string word(20000, 'x');

  // When
  const TextLayout layout(text, word, FontRole::Plain, {.width = 200});

  // Then
  EXPECT_EQ(layout.CountLines(), 715);
  EXPECT_EQ(layout.LineAt(0).end, 28u);
  EXPECT_EQ(layout.LineAt(714).start, 714u * 28u);
  EXPECT_LT(text.shapedBytes, 20u * word.size());
}

// FixedTextSystem that counts the bytes of the paragraphs it orders.
class OrderCountingTextSystem : public FixedTextSystem {
 public:
  std::vector<DirectionRun> VisualRuns(std::string_view paragraph,
                                       std::size_t lineStart,
                                       std::size_t lineEnd) const override {
    orderedBytes += paragraph.size();
    return FixedTextSystem::VisualRuns(paragraph, lineStart, lineEnd);
  }

  mutable std::size_t orderedBytes = 0;
};

TEST(TextLayoutTest, ALongLeftToRightParagraphIsOrderedOnce) {
  // What is tested: One paragraph of 1000 times "word " (5000 bytes)
  // wrapped at a width of 200, with a text system whose VisualRuns()
  // counts the bytes of the paragraphs it is given and orders them left
  // to right, as the default does.
  // Success criteria: It has 200 lines of five words (the trailing space
  // hanging over); VisualRuns() is given fewer than twice the paragraph's
  // bytes in all (once for all of it instead of all of it for each line,
  // 200 times as many).
  // Why it matters: Finding 23 of the defect analysis of 2026-12-06: a
  // long paragraph (a log line, JSON) was ordered whole for each of its
  // lines, its cost growing with the square of its length on every
  // keystroke.
  //
  // Given
  const OrderCountingTextSystem text;
  std::string paragraph;
  for (int i = 0; i < 1000; i++) {
    paragraph += "word ";
  }

  // When
  const TextLayout layout(text, paragraph, FontRole::Plain, {.width = 200});

  // Then
  EXPECT_EQ(layout.CountLines(), 200);
  EXPECT_EQ(layout.LineAt(0).end, 25u);
  EXPECT_LT(text.orderedBytes, 2u * paragraph.size());
}

TEST(TextLayoutTest, TheDefaultTextSystemMeasuresLongTextInLinearTime) {
  // What is tested: CaretPositions() of the text system that is used
  // while no other is set (fixed advances, no glyphs), for 40000 "é" (two
  // bytes each).
  // Success criteria: The caret before the k-th "é" stands at k times the
  // advance of one, its second byte has the value of its first, and the
  // last caret is at the text's width; all of it in less than a second
  // (measuring each beginning anew took several seconds).
  // Why it matters: Finding 6 of the defect analysis of 2026-12-06: the
  // fuzz targets run without fonts, and their text views timed out.
  //
  // Given
  const TextSystem& text = TextSystem::Default();
  std::string accents;
  for (int i = 0; i < 40000; i++) {
    accents += "\xC3\xA9";
  }
  const float advance = text.StringWidth("\xC3\xA9", FontRole::Plain);

  // When
  const auto start = std::chrono::steady_clock::now();
  const std::vector<float> carets =
      text.CaretPositions(accents, FontRole::Plain);
  const auto elapsed = std::chrono::steady_clock::now() - start;

  // Then
  ASSERT_EQ(carets.size(), accents.size() + 1);
  EXPECT_FLOAT_EQ(carets[2], advance);
  EXPECT_FLOAT_EQ(carets[3], advance);
  EXPECT_FLOAT_EQ(carets[2000], 1000 * advance);
  EXPECT_FLOAT_EQ(carets.back(), text.StringWidth(accents, FontRole::Plain));
  EXPECT_LT(elapsed, std::chrono::seconds(1));
}

}  // namespace
