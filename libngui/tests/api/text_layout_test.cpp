/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fixed_text_system.hpp"
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/text/text_layout.hpp>
#include <libngui/text/text_system.hpp>

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using ngui::test::FixedTextSystem;

// FixedTextSystem with a taller bold font: ascent 15.
class TallBold : public FixedTextSystem {
 public:
  [[nodiscard]] text::FontHeight height(text::FontRole role) const override {
    return role == text::FontRole::bold
               ? text::FontHeight{.ascent = 15, .descent = 3, .leading = 1}
               : text::FontHeight{.ascent = 9, .descent = 3, .leading = 1};
  }
};

// The [start, end) of each line.
std::vector<std::pair<std::size_t, std::size_t>> lines(
    const text::TextLayout& layout) {
  std::vector<std::pair<std::size_t, std::size_t>> lines;
  lines.reserve(static_cast<std::size_t>(layout.count_lines()));
  for (std::int32_t i = 0; i < layout.count_lines(); i++) {
    lines.emplace_back(layout.line_at(i).start, layout.line_at(i).end);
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
  // Why it matters: TextView lays its text out like Haiku's, so text
  // wraps at the same places.
  //
  // Given
  const FixedTextSystem text;

  // When
  const text::TextLayout wrapped(text, "Hello world foo", text::FontRole::plain,
                                 {.width = 50});
  const text::TextLayout word(text, "abcdefghij", text::FontRole::plain,
                              {.width = 30});
  const text::TextLayout breaks(text, "ab\n\ncd\n", text::FontRole::plain,
                                {.wrap = false});

  // Then
  EXPECT_EQ(lines(wrapped), (Ranges{{0, 6}, {6, 12}, {12, 15}}));
  EXPECT_EQ(wrapped.line_at(1).top, 14);
  EXPECT_EQ(wrapped.line_at(2).top, 28);
  EXPECT_EQ(wrapped.height(), 42);
  EXPECT_EQ(wrapped.line_at(0).width, 42);
  EXPECT_EQ(wrapped.line_at(2).width, 21);
  EXPECT_EQ(wrapped.baseline(1), 14 + 9 + 1);
  EXPECT_EQ(lines(word), (Ranges{{0, 4}, {4, 8}, {8, 10}}));
  EXPECT_EQ(lines(breaks), (Ranges{{0, 3}, {3, 4}, {4, 7}, {7, 7}}));
  EXPECT_EQ(breaks.line_at(0).width, 14);
  EXPECT_EQ(breaks.height(), 56);
}

TEST(TextLayoutTest, AGraphemeWiderThanTheLineKeepsItsFontsHeight) {
  // What is tested: "abc" (7 px per byte, ascent 9, descent 3, leading 1)
  // wrapped at a width of 5, which is narrower than one character; then
  // "ab" with a taller bold "b" at the same width.
  // Success criteria: Each character stands alone on its line, and each
  // line has the metrics of its font: ascent 9 and descent 4, 14 pixels to
  // the next line, 42 in all; the bold line has the ascent 15.
  // Why it matters: A view narrower than a glyph (a column dragged shut)
  // got lines without height: one pixel apart, their text drawn over each
  // other.
  //
  // Given
  const TallBold text;
  const std::vector<text::TextStyleRun> styles = {
      {.start = 0, .font = text.role_font(text::FontRole::plain)},
      {.start = 1, .font = text.role_font(text::FontRole::bold)}};

  // When
  const text::TextLayout narrow(text, "abc", text::FontRole::plain,
                                {.width = 5});
  const text::TextLayout styled(text, "ab", styles, {.width = 5});

  // Then
  EXPECT_EQ(lines(narrow), (Ranges{{0, 1}, {1, 2}, {2, 3}}));
  for (std::int32_t i = 0; i < narrow.count_lines(); i++) {
    EXPECT_EQ(narrow.line_at(i).ascent, 9) << "line " << i;
    EXPECT_EQ(narrow.line_at(i).descent, 4) << "line " << i;
    EXPECT_EQ(narrow.line_at(i).top, 14.0F * static_cast<float>(i))
        << "line " << i;
  }
  EXPECT_EQ(narrow.height(), 42);
  EXPECT_EQ(lines(styled), (Ranges{{0, 1}, {1, 2}}));
  EXPECT_EQ(styled.line_at(0).ascent, 9);
  EXPECT_EQ(styled.line_at(1).ascent, 15);
}

TEST(TextLayoutTest, PointsAndOffsetsAsInHaikusTextView) {
  // What is tested: point_at() and offset_at() of "Hello world foo" wrapped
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
  const text::TextLayout layout(text, "Hello world foo", text::FontRole::plain,
                                {.width = 50});
  const text::TextLayout breaks(text, "ab\n", text::FontRole::plain,
                                {.wrap = false});

  // When
  const gfx::Point after_h = layout.point_at(1);
  const float height = layout.caret_height(1);
  const gfx::Point wrapped = layout.point_at(6);
  const gfx::Point last = breaks.point_at(3);
  const float last_height = breaks.caret_height(3);

  // Then
  EXPECT_EQ(after_h, (gfx::Point{7, 0}));
  EXPECT_EQ(height, 14);
  EXPECT_EQ(wrapped, (gfx::Point{0, 14}));
  EXPECT_EQ(layout.offset_at({10, 5}), 1U);
  EXPECT_EQ(layout.offset_at({12, 5}), 2U);
  EXPECT_EQ(layout.offset_at({200, 5}), 5U);
  EXPECT_EQ(layout.offset_at({200, 20}), 11U);
  EXPECT_EQ(layout.offset_at({200, 30}), 15U);
  EXPECT_EQ(layout.offset_at({5, -1}), 0U);
  EXPECT_EQ(layout.offset_at({5, 100}), 15U);
  EXPECT_EQ(breaks.offset_at({100, 5}), 2U);
  EXPECT_EQ(breaks.line_at_offset(3), 1);
  EXPECT_EQ(last, (gfx::Point{0, 14}));
  EXPECT_EQ(last_height, 13);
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
  const std::array<text::TextStyleRun, 2> runs = {
      text::TextStyleRun{.start = 0,
                         .font = text.role_font(text::FontRole::plain)},
      text::TextStyleRun{.start = 3,
                         .font = text.role_font(text::FontRole::bold)}};

  // When
  const text::TextLayout centered(
      text, "ab", text::FontRole::plain,
      {.width = 100, .alignment = layout::HorizontalAlignment::center});
  const text::TextLayout right(
      text, "ab", text::FontRole::plain,
      {.width = 100, .alignment = layout::HorizontalAlignment::right});
  const text::TextLayout tabs(text, "a\tb", text::FontRole::plain,
                              {.wrap = false});
  const text::TextLayout styled(text, "ab cd", runs, {.wrap = false});
  const text::TextLayout wrapped(text, "Hello world foo", text::FontRole::plain,
                                 {.width = 50});

  // Then
  EXPECT_EQ(centered.point_at(0).x, 43);
  EXPECT_EQ(centered.offset_at({50, 5}), 1U);
  EXPECT_EQ(right.point_at(2).x, 100);
  EXPECT_EQ(tabs.point_at(2).x, 28);
  EXPECT_EQ(tabs.point_at(3).x, 35);
  EXPECT_EQ(styled.line_at(0).ascent, 15);
  EXPECT_EQ(styled.line_height(0), 20);
  EXPECT_EQ(wrapped.selection_rects(9, 3),
            (std::vector<gfx::Rect>{{21, 0, 42, 14}, {0, 14, 21, 28}}));
}

TEST(TextLayoutTest, UnwrappedLinesMoveToAnotherWidth) {
  // What is tested: set_width() of "ab\nabcd" (7 px per byte), right-aligned
  //   and laid out without wrapping in a width of 0, to its widest line, 28.
  // Success criteria: The lines and the widest one stay; the alignment moves
  //   the first line by 14 and the second by 0, as in a layout made with a
  //   width of 28.
  // Why it matters: TextView's text rectangle is as wide as its widest line,
  //   which it only knows after the layout. It laid the whole text out twice
  //   for each typed character.
  //
  // Given
  const FixedTextSystem text;
  const text::TextLayoutOptions options{
      .width = 0,
      .wrap = false,
      .alignment = layout::HorizontalAlignment::right};
  text::TextLayoutOptions wide = options;
  wide.width = 28;
  const text::TextLayout expected(text, "ab\nabcd", text::FontRole::plain,
                                  wide);
  text::TextLayout moved(text, "ab\nabcd", text::FontRole::plain, options);

  // When
  moved.set_width(moved.max_width());

  // Then
  EXPECT_EQ(moved.max_width(), 28);
  EXPECT_EQ(lines(moved), lines(expected));
  EXPECT_EQ(moved.alignment_offset(0), 14);
  EXPECT_EQ(moved.alignment_offset(1), 0);
  EXPECT_EQ(expected.alignment_offset(0), 14);
}

TEST(TextLayoutTest, TheCaretMovesByGraphemes) {
  // What is tested: The default boundaries of "a\xC3\xA9 b-c\n" ("aé b-c"
  // and a line break) and moving the caret over it.
  // Success criteria: Right of offset 1 the caret skips the two bytes of
  // "é" to 3, left of 3 back to 1; word boundaries lie around "a\xC3\xA9",
  // "b" and "c"; a line may begin after the space; the line break is
  // mandatory. The ends are boundaries of every kind but Line; the next
  // boundary after SIZE_MAX is the end, not the start (API consistency
  // analysis 2026-12-16T15-02-14, finding 66).
  // Why it matters: The caret never stands inside a character; double
  // clicks and Option+arrows find words.
  //
  // Given
  const FixedTextSystem text;
  const text::TextLayout layout(text, "a\xC3\xA9 b-c\n", text::FontRole::plain,
                                {.wrap = false});

  // When / Then
  EXPECT_EQ(layout.caret_right(1), 3U);
  EXPECT_EQ(layout.caret_left(3), 1U);
  EXPECT_EQ(layout.next_boundary(0, text::TextBoundary::word), 3U);
  EXPECT_EQ(layout.next_boundary(3, text::TextBoundary::word), 4U);
  EXPECT_EQ(layout.next_boundary(4, text::TextBoundary::word), 5U);
  EXPECT_EQ(layout.next_boundary(SIZE_MAX, text::TextBoundary::word), 8U);
  EXPECT_EQ(layout.previous_boundary(7, text::TextBoundary::word), 6U);
  EXPECT_TRUE(layout.is_boundary(4, text::TextBoundary::line));
  EXPECT_FALSE(layout.is_boundary(3, text::TextBoundary::line));
  EXPECT_TRUE(layout.is_boundary(8, text::TextBoundary::mandatory_line));
  EXPECT_TRUE(layout.is_boundary(0, text::TextBoundary::word));
  EXPECT_EQ(layout.caret_right(8), 8U);
  EXPECT_EQ(layout.caret_left(0), 0U);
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
  const text::TextLayout hidden(text, secret, text::FontRole::plain,
                                {.wrap = false, .hide_text = true});
  const text::TextLayout shown(text, bullets, text::FontRole::plain,
                               {.wrap = false});
  const text::TextLayout wrapped(text, secret, text::FontRole::plain,
                                 {.width = 50, .hide_text = true});

  // Then
  EXPECT_EQ(hidden.count_lines(), 1);
  EXPECT_EQ(hidden.max_width(), shown.max_width());
  EXPECT_EQ(hidden.max_width(), 126.0F);
  EXPECT_EQ(hidden.point_at(1).x, 21.0F);
  EXPECT_EQ(hidden.point_at(3).x, 42.0F);
  EXPECT_EQ(hidden.point_at(7).x, 126.0F);
  EXPECT_EQ(hidden.offset_at({43, 5}), 3U);
  EXPECT_EQ(hidden.caret_right(1), 3U);
  EXPECT_EQ(hidden.caret_left(3), 1U);
  EXPECT_EQ(hidden.next_boundary(0, text::TextBoundary::word), 7U);
  EXPECT_EQ(hidden.previous_boundary(7, text::TextBoundary::word), 0U);
  EXPECT_FALSE(hidden.is_boundary(4, text::TextBoundary::line));
  EXPECT_FALSE(hidden.is_boundary(6, text::TextBoundary::mandatory_line));
  EXPECT_FALSE(hidden.has_right_to_left());
  ASSERT_GE(wrapped.count_lines(), 2);
  EXPECT_EQ(wrapped.line_at(0).end, 3U);
  EXPECT_EQ(wrapped.line_at(0).width, 42.0F);
}

// FixedTextSystem that counts the bytes it shapes.
class CountingTextSystem : public FixedTextSystem {
 public:
  text::ShapedText shape(std::string_view text,
                         text::FontRole role) const override {
    shaped_bytes += text.size();
    return FixedTextSystem::shape(text, role);
  }

  mutable std::size_t shaped_bytes = 0;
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
  const text::TextLayout layout(text, word, text::FontRole::plain,
                                {.width = 200});

  // Then
  EXPECT_EQ(layout.count_lines(), 715);
  EXPECT_EQ(layout.line_at(0).end, 28U);
  EXPECT_EQ(layout.line_at(714).start, 714U * 28U);
  EXPECT_LT(text.shaped_bytes, 20U * word.size());
}

// FixedTextSystem that counts the bytes of the paragraphs it orders.
class OrderCountingTextSystem : public FixedTextSystem {
 public:
  std::unique_ptr<text::ParagraphOrder> order_paragraph(
      std::string_view paragraph) const override {
    ordered_bytes += paragraph.size();
    return FixedTextSystem::order_paragraph(paragraph);
  }

  mutable std::size_t ordered_bytes = 0;
};

TEST(TextLayoutTest, ALongLeftToRightParagraphIsOrderedOnce) {
  // What is tested: One paragraph of 1000 times "word " (5000 bytes)
  // wrapped at a width of 200, with a text system whose order_paragraph()
  // counts the bytes of the paragraphs it is given and orders them left
  // to right, as the default does.
  // Success criteria: It has 200 lines of five words (the trailing space
  // hanging over); order_paragraph() is given fewer than twice the paragraph's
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
  const text::TextLayout layout(text, paragraph, text::FontRole::plain,
                                {.width = 200});

  // Then
  EXPECT_EQ(layout.count_lines(), 200);
  EXPECT_EQ(layout.line_at(0).end, 25U);
  EXPECT_LT(text.ordered_bytes, 2U * paragraph.size());
}

// FixedTextSystem whose paragraphs are right to left, each line one run, and
// which counts how often it orders one.
class RightToLeftTextSystem : public FixedTextSystem {
 public:
  std::unique_ptr<text::ParagraphOrder> order_paragraph(
      std::string_view paragraph) const override {
    class Order : public text::ParagraphOrder {
     public:
      [[nodiscard]] std::vector<text::DirectionRun> line(
          std::size_t start, std::size_t end) const override {
        return {{.start = start,
                 .end = end,
                 .direction = text::TextDirection::right_to_left}};
      }
      [[nodiscard]] text::TextDirection direction() const override {
        return text::TextDirection::right_to_left;
      }
    };
    ordered.emplace_back(paragraph);
    return without_order ? nullptr : std::make_unique<Order>();
  }

  bool without_order = false;
  mutable std::vector<std::string> ordered;
};

TEST(TextLayoutTest, ALongRightToLeftParagraphIsOrderedOnce) {
  // What is tested: Two paragraphs, 1000 times "word " and "end", wrapped at
  // a width of 200, with a text system that orders every line right to left
  // and records the paragraphs it is asked to order; and the same with one
  // that has no order (nullptr).
  // Success criteria: 201 lines each time, and each paragraph is ordered once.
  // The lines are right to left, so the caret at the start of the first is
  // right of the one after its first word; without an order it is left of it.
  // Why it matters: The layout gave the whole paragraph to the text system
  // for each line, which compared it with the one it had analyzed: the cost
  // grew with the square of the paragraph's length (finding 15 of the defect
  // analysis of 2026-12-21, 19-00-10).
  //
  // Given
  RightToLeftTextSystem text;
  RightToLeftTextSystem none;
  none.without_order = true;
  std::string words;
  for (int i = 0; i < 1000; i++) {
    words += "word ";
  }
  const std::string both = words + "\nend";

  // When
  const text::TextLayout layout(text, both, text::FontRole::plain,
                                {.width = 200});
  const text::TextLayout plain(none, both, text::FontRole::plain,
                               {.width = 200});

  // Then
  EXPECT_EQ(layout.count_lines(), 201);
  EXPECT_EQ(plain.count_lines(), 201);
  ASSERT_EQ(text.ordered.size(), 2U);
  EXPECT_EQ(text.ordered[0], words);
  EXPECT_EQ(text.ordered[1], "end");
  EXPECT_EQ(none.ordered.size(), 2U);
  EXPECT_GT(layout.point_at(0).x, layout.point_at(4).x);
  EXPECT_LT(plain.point_at(0).x, plain.point_at(4).x);
}

TEST(TextLayoutTest, TheDefaultTextSystemMeasuresLongTextInLinearTime) {
  // What is tested: caret_positions() of the text system that is used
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
  const text::TextSystem& text = text::TextSystem::get_default();
  std::string accents;
  for (int i = 0; i < 40000; i++) {
    accents += "\xC3\xA9";
  }
  const float advance = text.string_width("\xC3\xA9", text::FontRole::plain);

  // When
  const auto start = std::chrono::steady_clock::now();
  const std::vector<float> carets =
      text.caret_positions(accents, text::FontRole::plain);
  const auto elapsed = std::chrono::steady_clock::now() - start;

  // Then
  ASSERT_EQ(carets.size(), accents.size() + 1);
  EXPECT_FLOAT_EQ(carets[2], advance);
  EXPECT_FLOAT_EQ(carets[3], advance);
  EXPECT_FLOAT_EQ(carets[2000], 1000 * advance);
  EXPECT_FLOAT_EQ(carets.back(),
                  text.string_width(accents, text::FontRole::plain));
  EXPECT_LT(elapsed, std::chrono::seconds(1));
}

// FixedTextSystem that answers with two boundaries for a text of any length.
class TwoBoundariesTextSystem : public FixedTextSystem {
 public:
  [[nodiscard]] std::vector<text::TextBoundaryFlags> boundaries(
      std::string_view /*text*/) const override {
    return std::vector<text::TextBoundaryFlags>(2,
                                                text::TextBoundary::grapheme);
  }
};

// FixedTextSystem whose only visual run is right to left and ends 100 bytes
// after the paragraph.
class RunsBeyondTheLineTextSystem : public FixedTextSystem {
 public:
  [[nodiscard]] std::unique_ptr<text::ParagraphOrder> order_paragraph(
      std::string_view paragraph) const override {
    class Order : public text::ParagraphOrder {
     public:
      explicit Order(std::size_t end) : end_(end) {}
      [[nodiscard]] std::vector<text::DirectionRun> line(
          std::size_t /*start*/, std::size_t /*end*/) const override {
        return {{.start = 0,
                 .end = end_,
                 .direction = text::TextDirection::right_to_left}};
      }
      [[nodiscard]] text::TextDirection direction() const override {
        return text::TextDirection::right_to_left;
      }

     private:
      std::size_t end_;
    };
    return std::make_unique<Order>(paragraph.size() + 100);
  }
};

TEST(TextLayoutTest, BoundariesOfAnotherLengthAreCutOrFilled) {
  // What is tested: A TextLayout of 26 letters, wrapped at a width of 50, with
  // a text system whose boundaries() answers with two sets of flags instead
  // of 27.
  // Success criteria: The layout reads no flag outside the answer: the
  // offsets it has no flags for are no boundary, the text's end is one. So
  // the first line is the first letter, the second the rest (a grapheme wider
  // than the line stands alone), and the boundary functions find 1 and 26.
  // Why it matters: An application may bring its own text system. The layout
  // indexes its boundaries by byte offset, and with a shorter answer it read
  // and wrote past the end of the answer.
  //
  // Given
  const TwoBoundariesTextSystem text;
  const std::string letters = "abcdefghijklmnopqrstuvwxyz";

  // When
  const text::TextLayout layout(text, letters, text::FontRole::plain,
                                {.width = 50});

  // Then
  ASSERT_EQ(layout.count_lines(), 2);
  EXPECT_EQ(layout.line_at(0).end, 1U);
  EXPECT_EQ(layout.line_at(1).end, 26U);
  EXPECT_EQ(layout.next_boundary(1, text::TextBoundary::grapheme), 26U);
  EXPECT_EQ(layout.previous_boundary(26, text::TextBoundary::grapheme), 1U);
  EXPECT_EQ(layout.previous_boundary(26, text::TextBoundary::word), 0U);
}

TEST(TextLayoutTest, VisualRunsOutsideTheLineAreNotUsed) {
  // What is tested: A TextLayout of 26 letters with a text system whose
  // order_paragraph() answers with one right-to-left run that ends 100 bytes
  // after the paragraph; the points of the offsets and the offset at a point.
  // Success criteria: The line is laid out as one left-to-right run, as
  // without an answer: offset 3 at x 21, the end at 182, x 22 is at
  // offset 3, and the layout has no right-to-left text.
  // Why it matters: The runs index the text. A run that reaches past the line
  // made the layout read the text's bytes past its end.
  //
  // Given
  const RunsBeyondTheLineTextSystem text;
  const std::string letters = "abcdefghijklmnopqrstuvwxyz";

  // When
  const text::TextLayout layout(text, letters, text::FontRole::plain, {});

  // Then
  ASSERT_EQ(layout.count_lines(), 1);
  EXPECT_EQ(layout.point_at(3).x, 21.0F);
  EXPECT_EQ(layout.point_at(26).x, 182.0F);
  EXPECT_EQ(layout.offset_at({22, 5}), 3U);
  EXPECT_FALSE(layout.has_right_to_left());
}

TEST(TextLayoutTest, RunsLateOrMissingBeginInThePlainFont) {
  // What is tested: "abcdef" laid out with no style runs, and with one
  //   bold run (ascent 15) from offset 3 only; text() and options();
  //   selection_rects() of an empty range; "a\tb" with tab stops every 7.4
  //   px and without tab stops (0); the base class's word boundaries of
  //   "a_Z9 x.".
  // Success criteria: Without runs the line has the plain ascent (9); with
  //   the late bold run the text before it is plain and the line takes the
  //   bold ascent (15). The layout keeps its text and options. An empty
  //   range has no rectangles. After "a" (7 px) the next stop is 0.4 px
  //   away, which rounds to nothing, so the tab goes to the stop after it:
  //   the line is 7 + 7.4 + 7 = 21.4 px wide. Without tab stops a tab has
  //   no width (14 px). Letters, "_" and digits make one word; the space,
  //   "x" and "." each begin one.
  // Why it matters: TextView hands its style runs as they are; a tab
  //   never has no width (Haiku's _ActualTabWidth()).
  //
  // Given
  const TallBold text;
  const text::FontSpec bold = text.role_font(text::FontRole::bold);
  const std::vector<text::TextStyleRun> late = {{.start = 3, .font = bold}};

  // When
  const text::TextLayout none(
      text, "abcdef", std::span<const text::TextStyleRun>(), {.width = 300});
  const text::TextLayout styled(text, "abcdef", late, {.width = 300});
  const text::TextLayout tabbed(text, "a\tb", text::FontRole::plain,
                                {.width = 300, .tab_width = 7.4F});
  const text::TextLayout no_tabs(text, "a\tb", text::FontRole::plain,
                                 {.width = 300, .tab_width = 0});
  const std::vector<text::TextBoundaryFlags> words = text.boundaries("a_Z9 x.");

  // Then
  EXPECT_EQ(none.line_at(0).ascent, 9);
  EXPECT_EQ(styled.line_at(0).ascent, 15);
  EXPECT_EQ(styled.text(), "abcdef");
  EXPECT_EQ(styled.options().width, 300);
  EXPECT_TRUE(styled.selection_rects(2, 2).empty());
  EXPECT_NEAR(tabbed.line_at(0).width, 21.4F, 1e-3F);
  EXPECT_EQ(no_tabs.line_at(0).width, 14);
  ASSERT_EQ(words.size(), 8U);
  for (const std::size_t inside : {1U, 2U, 3U}) {
    EXPECT_FALSE(words[inside].has(text::TextBoundary::word)) << inside;
  }
  for (const std::size_t edge : {4U, 5U, 6U, 7U}) {
    EXPECT_TRUE(words[edge].has(text::TextBoundary::word)) << edge;
  }
}

}  // namespace
