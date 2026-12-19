/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/scoped_look.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/region.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/font_source.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_layout.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::text;
using namespace std::chrono_literals;

constexpr float tolerance = 1e-3F;

// Hebrew and Arabic come from the test fonts (tests/data/fonts/README.md).
class RightToLeftSource : public FontSource {
 public:
  [[nodiscard]] std::optional<FontLocation> fallback(
      char32_t code_point,
      const text::FontFamilyStyle& /*like*/) const override {
    const std::string directory(LIBNGUI_TEST_FONTS_DIR);
    if (code_point >= 0x0590 && code_point <= 0x05ff) {
      return FontLocation{.path = directory + "/NotoSansHebrew-Subset.ttf",
                          .face_index = 0};
    }
    if (code_point >= 0x0600 && code_point <= 0x06ff) {
      return FontLocation{.path = directory + "/NotoSansArabic-Subset.ttf",
                          .face_index = 0};
    }
    return std::nullopt;
  }
};

std::unique_ptr<FontTextSystem> with_right_to_left() {
  return std::move(
      *FontTextSystem::create(std::make_unique<RightToLeftSource>()));
}

// "שלום" (shalom): four Hebrew letters of two bytes each.
constexpr const char* shalom = "שלום";
// "مرحبا" (marhaban): five Arabic letters of two bytes each.
constexpr const char* marhaban = "مرحبا";

TEST(BidiTest, ParagraphsAndLinesFollowTheBidirectionalAlgorithm) {
  // What is tested: paragraph_direction() and visual_runs() of the text
  // subsystem for Latin and Hebrew in both orders, digits before Hebrew,
  // text without strong characters, and an empty line.
  // Success criteria: A paragraph takes the direction of its first strong
  // character ("123 שלום" right to left, "(!)" left to right). In the
  // left-to-right "abc שלום def" the runs are "abc " (L), the Hebrew (R)
  // and " def" (L), in that order; in the right-to-left "שלום abc" the
  // Latin run comes first from the left, then the space and the Hebrew,
  // as one right-to-left run. A line without right-to-left characters is
  // one left-to-right run; an empty line has that one empty run.
  // Why it matters: UAX #9 decides where each piece of mixed text stands;
  // its paragraph direction is automatic, as decided.
  //
  // Given
  const auto text = with_right_to_left();
  const std::string ltr = std::string("abc ") + shalom + " def";
  const std::string rtl = std::string(shalom) + " abc";

  // When / Then
  EXPECT_EQ(text->paragraph_direction(rtl), text::TextDirection::right_to_left);
  EXPECT_EQ(text->paragraph_direction(ltr), text::TextDirection::left_to_right);
  EXPECT_EQ(text->paragraph_direction(std::string("123 ") + shalom),
            text::TextDirection::right_to_left);
  EXPECT_EQ(text->paragraph_direction("(!)"),
            text::TextDirection::left_to_right);
  EXPECT_EQ(text->visual_runs(ltr, 0, ltr.size()),
            (std::vector<text::DirectionRun>{
                {0, 4, text::TextDirection::left_to_right},
                {4, 12, text::TextDirection::right_to_left},
                {12, 16, text::TextDirection::left_to_right}}));
  EXPECT_EQ(text->visual_runs(rtl, 0, rtl.size()),
            (std::vector<text::DirectionRun>{
                {9, 12, text::TextDirection::left_to_right},
                {0, 9, text::TextDirection::right_to_left}}));
  EXPECT_EQ(text->visual_runs("plain", 0, 5),
            (std::vector<text::DirectionRun>{
                {0, 5, text::TextDirection::left_to_right}}));
  EXPECT_EQ(text->visual_runs(rtl, 4, 4),
            (std::vector<text::DirectionRun>{
                {4, 4, text::TextDirection::left_to_right}}));
}

TEST(BidiTest, ShapingOrdersMirrorsAndJoins) {
  // What is tested: shape() of "ab שלום", of "ש(א)" (a right-to-left
  // paragraph with brackets), of "مرحبا", and shape_run() of "ab" right to
  // left.
  // Success criteria: "ab שלום" has its glyphs in visual order: a, b, the
  // space, then the Hebrew letters last first (clusters 0 1 2 9 7 5 3),
  // the Hebrew in the fallback font with real glyphs. In "ש(א)" the
  // brackets are mirrored: the logical ")" is drawn as "(" at the left.
  // In "مرحبا" the first letter, drawn rightmost, joins: its glyph is not
  // the isolated م. shape_run() of "ab" right to left puts b before a, as
  // wide as left to right.
  // Why it matters: Right-to-left text must read right to left, with its
  // brackets turned and its letters joined.
  //
  // Given
  // the bundled Noto as the role fonts: a look that names none
  const test::ScopedLook noto("haiku");
  const auto text = with_right_to_left();

  // When
  const text::ShapedText mixed =
      text->shape(std::string("ab ") + shalom, text::FontRole::plain);
  const text::ShapedText brackets = text->shape("ש(א)", text::FontRole::plain);
  const text::ShapedText open = text->shape("(", text::FontRole::plain);
  const text::ShapedText close = text->shape(")", text::FontRole::plain);
  const text::ShapedText word = text->shape(marhaban, text::FontRole::plain);
  const text::ShapedText isolated = text->shape("م", text::FontRole::plain);
  const text::ShapedText reversed =
      text->shape_run("ab", text->role_font(text::FontRole::plain),
                      text::TextDirection::right_to_left);
  const text::ShapedText forward =
      text->shape_run("ab", text->role_font(text::FontRole::plain),
                      text::TextDirection::left_to_right);

  // Then
  EXPECT_EQ(mixed.clusters, (std::vector<std::uint32_t>{0, 1, 2, 9, 7, 5, 3}));
  ASSERT_EQ(mixed.font_runs.size(), 2U);
  EXPECT_EQ(mixed.font_runs[0].end, 3U);
  EXPECT_GE(mixed.font_runs[1].font, 4U);
  for (std::size_t g = 3; g < mixed.glyphs.size(); g++) {
    EXPECT_NE(mixed.glyphs[g], 0U);
  }
  EXPECT_EQ(brackets.clusters, (std::vector<std::uint32_t>{5, 3, 2, 0}));
  ASSERT_EQ(brackets.glyphs.size(), 4U);
  EXPECT_EQ(brackets.glyphs[0], open.glyphs[0]);
  EXPECT_EQ(brackets.glyphs[2], close.glyphs[0]);
  ASSERT_FALSE(word.glyphs.empty());
  EXPECT_EQ(word.clusters.back(), 0U);
  EXPECT_NE(word.glyphs.back(), isolated.glyphs[0]);
  EXPECT_EQ(reversed.clusters, (std::vector<std::uint32_t>{1, 0}));
  EXPECT_NEAR(reversed.advance, forward.advance, tolerance);
}

TEST(BidiTest, LayoutPutsCaretsWhereTheCharactersAre) {
  // What is tested: A TextLayout of "abc שלום" and of the right-to-left
  // "שלום", left aligned, and the carets around the right-to-left run.
  // Success criteria: In "abc שלום" the caret before ש, where the space
  // meets the Hebrew word, stands after the space, at the word's left
  // edge (the "strong" caret, on the side of the paragraph's direction);
  // the carets before ל, ו, ם step to the left from the word's right
  // edge, all right of it; the caret after the text stands at the line's
  // right end, where typing goes on. The right-to-left paragraph stays
  // left aligned (alignment is absolute, as in Haiku): the caret before
  // its first letter is at its right end, after its last at 0 (in whole
  // pixels, as point_at() gives them).
  // Why it matters: The caret follows the characters on the screen, not
  // their order in memory.
  //
  // Given
  const auto text = with_right_to_left();
  const std::string mixed_text = std::string("abc ") + shalom;
  const text::TextLayout mixed(*text, mixed_text, text::FontRole::plain,
                               {.width = 500});
  const text::TextLayout hebrew(*text, shalom, text::FontRole::plain,
                                {.width = 500});

  // When
  const float line_width = mixed.line_at(0).width;
  const float after_abc = mixed.point_at(3).x;
  const float before_shin = mixed.point_at(4).x;
  const float before_lamed = mixed.point_at(6).x;
  const float before_vav = mixed.point_at(8).x;
  const float before_mem = mixed.point_at(10).x;
  const float at_end = mixed.point_at(12).x;
  const float word = text->string_width(shalom, text::FontRole::plain);

  // Then
  EXPECT_GT(before_shin, after_abc);
  EXPECT_NEAR(before_shin, line_width - word, 0.5F);
  EXPECT_GT(before_lamed, before_vav);
  EXPECT_GT(before_vav, before_mem);
  EXPECT_GT(before_mem, before_shin);
  EXPECT_NEAR(at_end, line_width, 0.5F);
  EXPECT_NEAR(hebrew.line_at(0).width, word, tolerance);
  EXPECT_NEAR(hebrew.point_at(0).x, word, 0.5F);
  EXPECT_NEAR(hebrew.point_at(8).x, 0, 0.5F);
}

// The offsets the caret goes through from \a from, moving with \a move
// until it stays.
template <typename Move>
std::vector<std::size_t> walk(std::size_t from, Move move) {
  std::vector<std::size_t> offsets;
  for (std::size_t offset = from, steps = 0; steps < 64; steps++) {
    const std::size_t next = move(offset);
    if (next == offset) {
      break;
    }
    offsets.push_back(next);
    offset = next;
  }
  return offsets;
}

TEST(BidiTest, CaretsMoveHitAndSelectVisually) {
  // What is tested: In the TextLayout of "abc שלום def" (left to right):
  // caret_right() from 0 and caret_left() from the end until they stay;
  // offset_at() in the left half of ש and just left of the word's right
  // edge; selection_rects() of "c ש" (offsets 2 to 6).
  // Success criteria: The caret moves over one grapheme on the screen at
  // a time: right through "abc ", then into the Hebrew word at its left
  // edge (offset 4) and over ם, ו, ל (10, 8, 6), out at its right edge
  // as offset 12, then through " def"; left the same way back. A click in
  // ש's left half hits offset 6, one at the word's right edge offset 12.
  // The selection of "c ש" is two rectangles: "c " on the left and ש at
  // the right end of the word.
  // Why it matters: Arrow keys, clicks and selections in mixed text must
  // follow what the user sees.
  //
  // Given
  const auto text = with_right_to_left();
  const std::string content = std::string("abc ") + shalom + " def";
  const text::TextLayout layout(*text, content, text::FontRole::plain,
                                {.width = 500});

  // When
  const std::vector<std::size_t> right =
      walk(0, [&](std::size_t offset) { return layout.caret_right(offset); });
  const std::vector<std::size_t> left =
      walk(content.size(),
           [&](std::size_t offset) { return layout.caret_left(offset); });
  const float y = layout.point_at(0).y + 1;
  const std::size_t in_shin = layout.offset_at({layout.point_at(6).x + 1, y});
  const std::size_t at_word_end =
      layout.offset_at({layout.point_at(12).x - 1, y});
  const std::vector<gfx::Rect> rects = layout.selection_rects(2, 6);

  // Then
  EXPECT_TRUE(layout.has_right_to_left());
  EXPECT_EQ(right, (std::vector<std::size_t>{1, 2, 3, 4, 10, 8, 6, 12, 13, 14,
                                             15, 16}));
  EXPECT_EQ(left, (std::vector<std::size_t>{15, 14, 13, 12, 6, 8, 10, 4, 3, 2,
                                            1, 0}));
  EXPECT_EQ(in_shin, 6U);
  EXPECT_EQ(at_word_end, 12U);
  ASSERT_EQ(rects.size(), 2U);
  EXPECT_NEAR(rects[0].x0, layout.point_at(2).x, 0.5F);
  EXPECT_NEAR(rects[0].x1, layout.point_at(4).x, 0.5F);
  EXPECT_NEAR(rects[1].x1, layout.point_at(12).x, 0.5F);
  EXPECT_GT(rects[1].x0, rects[0].x1);
}

TEST(BidiTest, ASelectionOfOnlyALineBreakIsACaretWideMark) {
  // What is tested: selection_rects() of the TextLayout of "שלום\nx" from
  //   the end of the Hebrew word (8) to 9, which holds only the line
  //   break.
  // Success criteria: The first line gets a rectangle of no width at the
  //   caret's place after the word (its left edge, in right-to-left text),
  //   as high as the line.
  // Why it matters: A selection that only crosses a line break still
  //   shows where it is, also in lines laid out by grapheme.
  //
  // Given
  const auto text = with_right_to_left();
  const std::string content = std::string(shalom) + "\nx";
  const text::TextLayout layout(*text, content, text::FontRole::plain,
                                {.width = 500});

  // When
  const std::vector<gfx::Rect> rects = layout.selection_rects(8, 9);

  // Then
  ASSERT_GE(rects.size(), 1U);
  EXPECT_EQ(rects[0].x0, rects[0].x1);
  EXPECT_NEAR(rects[0].x0, layout.point_at(8).x, tolerance);
  EXPECT_EQ(rects[0].y0, layout.point_at(0).y);
  EXPECT_GT(rects[0].y1, rects[0].y0);
}

TEST(BidiTest, TextViewsMoveAndHighlightVisually) {
  // What is tested: A TextView with "abc שלום" and the bundled fonts with
  // the Hebrew test font: the right arrow pressed three times from offset
  // 3, the left arrow then twice; the text region of offsets 2 to 6.
  // Success criteria: The caret goes 4 (into the word at its left edge),
  // 10, 8, then back 10, 4; the region of "c ש" has two rectangles. A text
  // without right-to-left characters keeps Haiku's moves (tested
  // elsewhere).
  // Why it matters: Text views are where users edit mixed text.
  //
  // Given
  const auto text = with_right_to_left();
  text::TextSystem::set_default(text.get());
  widgets::TextView view({0, 0, 300, 50}, "view", {0, 0, 300, 50});
  view.set_text(std::string("abc ") + shalom);
  view.select(3, 3);

  // When
  std::vector<std::int32_t> carets;
  const auto press = [&](char key) {
    view.key_down(std::string(1, key));
    std::int32_t start = 0;
    std::int32_t end = 0;
    view.get_selection(&start, &end);
    carets.push_back(start == end ? start : -1);
  };
  for (int i = 0; i < 3; i++) {
    press(keys::right_arrow);
  }
  for (int i = 0; i < 2; i++) {
    press(keys::left_arrow);
  }
  gfx::Region region;
  view.get_text_region(2, 6, &region);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(carets, (std::vector<std::int32_t>{4, 10, 8, 10, 4}));
  EXPECT_EQ(region.count_rects(), 2);
}

TEST(BidiTest, ParagraphsEndAtEverySeparator) {
  // What is tested: TextLayouts of "abc" and "שלום" separated by a
  // carriage return alone, by NEL (U+0085) and by U+2029, left aligned.
  // Success criteria: Each text has two lines, the second beginning after
  // the separator; it is a right-to-left paragraph of its own: the caret
  // before its first letter stands at the word's right end, the one
  // after its last at the line's start.
  // Why it matters: UAX #9 ends a paragraph at each of these separators,
  // not only at a line feed; the Hebrew after them was laid out left to
  // right, its letters reversed.
  //
  // Given
  const auto text = with_right_to_left();
  const float word = text->string_width(shalom, text::FontRole::plain);

  for (const std::string_view separator : {"\r", "\xc2\x85", "\xe2\x80\xa9"}) {
    // When
    const std::string content = "abc" + std::string(separator) + shalom;
    const text::TextLayout layout(*text, content, text::FontRole::plain,
                                  {.width = 500});
    const std::size_t start = 3 + separator.size();

    // Then
    ASSERT_EQ(layout.count_lines(), 2)
        << "separator of " << separator.size() << " bytes";
    EXPECT_EQ(layout.line_at(1).start, start);
    EXPECT_TRUE(layout.has_right_to_left());
    EXPECT_NEAR(layout.point_at(start).x, word, 0.5F);
    EXPECT_NEAR(layout.point_at(content.size()).x, 0, 0.5F);
  }
}

TEST(BidiTest, TheCaretBeforeALineEndingStaysAfterTheText) {
  // What is tested: TextLayouts of "abc def" followed by CR LF, a
  // carriage return alone, NEL and U+2029, then "xyz", left aligned; the
  // caret at each byte of the line ending, the selection from 4 to its
  // start, and the offset a point right of the first line hits.
  // Success criteria: The first line ends after the line ending. Before
  // it and at each of its bytes the caret stands where "abc def" ends;
  // the selection of "def" is one rectangle as wide as "def"; right of
  // the line the point hits the offset before the line ending (7), not
  // between CR and LF nor the next line's start.
  // Why it matters: Findings 7 and 24 of the defect analysis of
  // 2026-12-06: at a CR LF line end (Windows files, pasted text) the
  // caret was drawn at the line's left edge, a selection ending there was
  // invisible, and a click right of the line put the caret between CR
  // and LF, so that typing split the line ending.
  //
  // Given
  const auto text = with_right_to_left();
  const float abc_def = text->string_width("abc def", text::FontRole::plain);
  const float def = text->string_width("def", text::FontRole::plain);

  for (const std::string_view ending :
       {"\r\n", "\r", "\xc2\x85", "\xe2\x80\xa9"}) {
    // When
    const std::string content = "abc def" + std::string(ending) + "xyz";
    const text::TextLayout layout(*text, content, text::FontRole::plain,
                                  {.width = 500});
    const std::vector<gfx::Rect> selection = layout.selection_rects(4, 7);

    // Then
    SCOPED_TRACE(testing::Message()
                 << "line ending of " << ending.size() << " bytes");
    ASSERT_EQ(layout.count_lines(), 2);
    EXPECT_EQ(layout.line_at(1).start, 7 + ending.size());
    for (std::size_t offset = 7; offset < 7 + ending.size(); offset++) {
      EXPECT_NEAR(layout.point_at(offset).x, abc_def, 0.5F)
          << "offset " << offset;
    }
    ASSERT_EQ(selection.size(), 1U);
    EXPECT_NEAR(selection[0].x1 - selection[0].x0, def, 0.5F);
    EXPECT_EQ(layout.offset_at({400, 5}), 7U);
  }
}

TEST(BidiTest, ControlsOfClassBInsideALineDoNotEndIt) {
  // What is tested: A TextLayout of "ab", U+001D (group separator) and
  // "cd", whose line goes on after the control (UAX #14 breaks no line
  // there), left aligned.
  // Success criteria: It is one line; the caret after "cd" stands right
  // of where "abcd" would end, and the line is at least as wide as
  // "abcd": the text after the control is laid out and drawn.
  // Why it matters: Finding 7 of the defect analysis of 2026-12-06: UAX
  // #9 counts U+001C to U+001E as paragraph separators; ending the
  // paragraph there in the middle of a line left the rest of the line
  // out (GS1 barcode data, for example).
  //
  // Given
  const auto text = with_right_to_left();
  const float abcd = text->string_width("abcd", text::FontRole::plain);

  // When
  const text::TextLayout layout(*text,
                                "ab\x1d"
                                "cd",
                                text::FontRole::plain, {.width = 500});

  // Then
  ASSERT_EQ(layout.count_lines(), 1);
  EXPECT_GE(layout.point_at(5).x, abcd - 0.5F);
  EXPECT_GT(layout.point_at(5).x, layout.point_at(3).x);
  EXPECT_GE(layout.line_at(0).width, abcd - tolerance);
}

TEST(BidiTest, InformationSeparatorsKeepARightToLeftParagraphInOrder) {
  // What is tested: "שלום", U+001D (group separator) and "שלום" as one
  // paragraph: visual_runs() of all of it, paragraph_direction() of it
  // and of a paragraph that begins with U+001C, and a TextLayout of it,
  // left aligned.
  // Success criteria: The line is one right-to-left run; both paragraphs
  // are right to left; in the layout the caret before the first letter
  // stands right of the caret after the last.
  // Why it matters: UAX #9 ends a paragraph at U+001C to U+001E, the
  // layout only where a line must end. The analysis covered the text up to
  // the control, the line reached past it, and the whole line was laid out
  // left to right (GS1 barcode data in Hebrew or Arabic, for example).
  //
  // Given
  const auto text = with_right_to_left();
  const std::string separated = std::string(shalom) + "\x1d" + shalom;
  const std::string led = std::string("\x1c") + shalom;

  // When
  const std::vector<text::DirectionRun> runs =
      text->visual_runs(separated, 0, separated.size());
  const text::TextLayout layout(*text, separated, text::FontRole::plain,
                                {.width = 500});

  // Then
  EXPECT_EQ(runs, (std::vector<text::DirectionRun>{
                      {0, 17, text::TextDirection::right_to_left}}));
  EXPECT_EQ(text->paragraph_direction(separated),
            text::TextDirection::right_to_left);
  EXPECT_EQ(text->paragraph_direction(led), text::TextDirection::right_to_left);
  ASSERT_EQ(layout.count_lines(), 1);
  EXPECT_GT(layout.point_at(0).x, layout.point_at(17).x + 1);
}

TEST(BidiTest, ParagraphsAskedAboutInTurnsKeepTheirOwnOrder) {
  // What is tested: visual_runs() and paragraph_direction() for the lines
  // of two paragraphs of the same length, "שלום abc" and "abc שלום" (12
  // bytes each, lines of 6), asked in turns from one thread; and the same
  // questions from a thread that asks them for the first time.
  // Success criteria: Every answer is that of the paragraph asked about:
  // the first is right to left with "abc" leftmost on its second line,
  // the second left to right with the Hebrew last; the other thread gets
  // the same answers.
  // Why it matters: The text subsystem keeps the analysis of the paragraph
  // it was asked about last, because a layout asks for each line of a
  // paragraph in turn; the answer must still follow the text, not the
  // question before.
  //
  // Given
  const auto text = with_right_to_left();
  const std::string rtl = std::string(shalom) + " abc";
  const std::string ltr = std::string("abc ") + shalom;
  using Runs = std::vector<text::DirectionRun>;
  const auto ask = [&] {
    std::vector<Runs> answers;
    for (int turn = 0; turn < 2; turn++) {
      answers.push_back(text->visual_runs(rtl, 0, 6));
      answers.push_back(text->visual_runs(ltr, 0, 6));
      answers.push_back(text->visual_runs(rtl, 6, 12));
      answers.push_back(text->visual_runs(ltr, 6, 12));
    }
    return answers;
  };

  // When
  const std::vector<Runs> here = ask();
  const text::TextDirection first = text->paragraph_direction(rtl);
  const text::TextDirection second = text->paragraph_direction(ltr);
  const std::vector<Runs> there = std::async(std::launch::async, ask).get();

  // Then
  const std::vector<Runs> expected = {
      {{.start = 0, .end = 6, .direction = text::TextDirection::right_to_left}},
      {{.start = 0, .end = 4, .direction = text::TextDirection::left_to_right},
       {.start = 4, .end = 6, .direction = text::TextDirection::right_to_left}},
      {{.start = 9, .end = 12, .direction = text::TextDirection::left_to_right},
       {.start = 6, .end = 9, .direction = text::TextDirection::right_to_left}},
      {{.start = 6,
        .end = 12,
        .direction = text::TextDirection::right_to_left}}};
  ASSERT_EQ(here.size(), 8U);
  for (std::size_t i = 0; i < here.size(); i++) {
    EXPECT_EQ(here[i], expected[i % 4]) << "answer " << i;
  }
  EXPECT_EQ(there, here);
  EXPECT_EQ(first, text::TextDirection::right_to_left);
  EXPECT_EQ(second, text::TextDirection::left_to_right);
}

TEST(BidiTest, ASelectionRedrawsOnlyTheLinesUnderIt) {
  // What is tested: A TextView of 60 lines "abc שלום" with 0 to 9 "x"
  // after it, focused in an active window, recorded once with the caret
  // and once with all of its text selected (with right-to-left runs, its
  // region has a rectangle per line, the lines being of other widths).
  // Success criteria: Selected, it draws fewer than five times the glyph
  // runs it draws with the caret: the text, then over each rectangle of
  // the selection the lines around it (all lines over each rectangle drew
  // about 60 times as many).
  // Why it matters: Finding 25 of the defect analysis of 2026-12-06: a
  // selection over a long text with one right-to-left word cost the
  // selected lines times all lines on every frame.
  //
  // Given
  const auto text = with_right_to_left();
  text::TextSystem::set_default(text.get());
  std::string content;
  for (int i = 0; i < 60; i++) {
    content += std::string("abc ") + shalom +
               std::string(static_cast<std::size_t>(i % 10), 'x') + "\n";
  }
  Window window({0, 0, 400, 1500}, "text");
  auto* view = dynamic_cast<widgets::TextView*>(
      window.add_child(std::make_unique<widgets::TextView>(
          gfx::Rect{0, 0, 300, 1400}, "text", gfx::Rect{0, 0, 300, 1400})));
  view->set_text(content);
  view->make_focus(true);
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  window.dispatch_message(&activated, &window);
  const gfx::extension::Caps caps;
  const auto glyph_runs = [&] {
    const std::string dump =
        gfx::dump_text(*view->record_tree({.caps = caps,
                                           .palette = look::Palette::light(),
                                           .text = *text,
                                           .scale = 1}));
    std::size_t count = 0;
    for (std::size_t at = dump.find("DrawGlyphRun"); at != std::string::npos;
         at = dump.find("DrawGlyphRun", at + 1)) {
      count++;
    }
    return count;
  };

  // When
  view->select(0, 0);
  const std::size_t with_caret = glyph_runs();
  view->select_all();
  const std::size_t selected = glyph_runs();
  gfx::Region region;
  view->get_text_region(0, view->text_length(), &region);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_GE(region.count_rects(), 30);
  EXPECT_GT(with_caret, 0U);
  EXPECT_LT(selected, 5 * with_caret);
}

TEST(BidiTest, BackspaceAndDeleteRemoveTheGraphemeInTheTextsOrder) {
  // What is tested: A TextView with "abc שלום def" (the Hebrew from 4 to
  // 12): Backspace with the caret at 12, 10 and 8, Delete at 4, each in
  // that text; then Backspace at 12 undone.
  // Success criteria: Each key removes one Hebrew letter, two bytes: the
  // one before the caret in the text (10 to 12, 8 to 10, 6 to 8) or the
  // one after it (4 to 6), and the caret stays where the letter was; the
  // undo brings the text back with the caret at 12.
  // Why it matters: Backspace and Delete edit the text, not the screen:
  // stepping as the caret moves on the screen removed several letters,
  // or none and moved the caret, and undo went wrong with them.
  //
  // Given
  const auto text = with_right_to_left();
  text::TextSystem::set_default(text.get());
  const std::string content = std::string("abc ") + shalom + " def";
  const auto press = [&](std::int32_t caret, char key, bool undo = false) {
    widgets::TextView view({0, 0, 300, 50}, "view", {0, 0, 300, 50});
    view.set_text(content);
    view.select(caret, caret);
    view.key_down(std::string(1, key));
    if (undo) {
      view.undo(nullptr);
    }
    std::int32_t start = 0;
    std::int32_t end = 0;
    view.get_selection(&start, &end);
    return std::tuple{std::string(view.text()), start, end};
  };
  const auto without = [&](std::size_t from) {
    std::string rest = content;
    rest.erase(from, 2);
    return rest;
  };

  // When
  const auto at12 = press(12, keys::backspace);
  const auto at10 = press(10, keys::backspace);
  const auto at8 = press(8, keys::backspace);
  const auto deleted = press(4, keys::del);
  const auto undone = press(12, keys::backspace, true);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(at12, (std::tuple{without(10), 10, 10}));
  EXPECT_EQ(at10, (std::tuple{without(8), 8, 8}));
  EXPECT_EQ(at8, (std::tuple{without(6), 6, 6}));
  EXPECT_EQ(deleted, (std::tuple{without(4), 4, 4}));
  EXPECT_EQ(undone, (std::tuple{content, 12, 12}));
}

// Runs \a call on a thread of its own; whether it returned within five
// seconds. A call that loops for ever cannot be stopped: its thread is
// left running, and what it uses must stay alive.
template <typename Call>
bool returns_in_time(Call call) {
  auto returned = std::make_shared<std::promise<void>>();
  const std::future<void> done = returned->get_future();
  std::thread([returned, call = std::move(call)]() mutable {
    call();
    returned->set_value();
  }).detach();
  return done.wait_for(5s) == std::future_status::ready;
}

TEST(BidiTest, WordsAreFoundInRightToLeftText) {
  // What is tested: find_word() of a TextView with "שלום abc", a text that
  // begins with a right-to-left paragraph, at 0, inside the Hebrew word
  // (4) and in "abc" (10), on a thread of its own.
  // Success criteria: The calls return within five seconds; the words are
  // the Hebrew one (0 to 8) and "abc" (9 to 12), by their order in the
  // text.
  // Why it matters: Words are found by stepping over the graphemes in the
  // text's order; stepping as the caret moves on the screen stood still at
  // the start of a right-to-left line, and the window hung (double click,
  // word moves).
  //
  // Given
  auto text = with_right_to_left();
  text::TextSystem::set_default(text.get());
  auto view = std::make_unique<widgets::TextView>(
      gfx::Rect{0, 0, 300, 50}, "view", gfx::Rect{0, 0, 300, 50});
  view->set_text(std::string(shalom) + " abc");
  auto words =
      std::make_shared<std::vector<std::pair<std::int32_t, std::int32_t>>>();

  // When
  const bool returned = returns_in_time([words, raw = view.get()] {
    for (const std::int32_t offset : {0, 4, 10}) {
      std::int32_t from = -1;
      std::int32_t to = -1;
      raw->find_word(offset, &from, &to);
      words->emplace_back(from, to);
    }
  });
  if (!returned) {
    // the thread still uses them
    (void)view.release();
    (void)text.release();
  }
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_TRUE(returned) << "FindWord() loops for ever";
  EXPECT_EQ(*words, (std::vector<std::pair<std::int32_t, std::int32_t>>{
                        {0, 8}, {0, 8}, {9, 12}}));
}

constexpr std::uint32_t msg_ask_text = four_char_code("ASKT");

// A window with a focused text view of 300 × 50 holding \a content; it
// answers msg_ask_text with the text and the selection.
class TextWindow : public Window {
 public:
  explicit TextWindow(std::string_view content)
      : Window({0, 0, 320, 70}, "bidi") {
    auto view = std::make_unique<widgets::TextView>(
        gfx::Rect{0, 0, 300, 50}, "text", gfx::Rect{0, 0, 300, 50});
    view->set_text(content);
    view_ = dynamic_cast<widgets::TextView*>(add_child(std::move(view)));
    view_->make_focus(true);
  }

  void message_received(Message* message) override {
    if (message->what != msg_ask_text) {
      Window::message_received(message);
      return;
    }
    std::int32_t start = 0;
    std::int32_t end = 0;
    view_->get_selection(&start, &end);
    Message reply(msg_ask_text);
    (void)reply.add_string("text", view_->text());
    (void)reply.add_int32("start", start);
    (void)reply.add_int32("end", end);
    (void)message->send_reply(reply);
  }

 private:
  widgets::TextView* view_ = nullptr;
};

TEST(BidiTest, KeysGoByWordsAndLinesInRightToLeftText) {
  // What is tested: A running window with a text view holding "שלום abc"
  // (right to left), the caret at 0: Option+Right, Option+Left,
  // Option+Down, Option+Up, then Option+Delete; after each key the window
  // is asked for the text and the selection, waiting five seconds at
  // most.
  // Success criteria: The window answers each time. The caret goes to the
  // end of the Hebrew word (8), back to its start (0), to the line's end
  // (12) and to its start (0); Option+Delete removes the word with the
  // space after it, "abc" is left.
  // Why it matters: Word and line moves step over the text in its order;
  // at the start of a right-to-left line the step as on the screen stood
  // still, and the window thread looped for ever.
  //
  // Given
  auto text = with_right_to_left();
  text::TextSystem::set_default(text.get());
  const std::string content = std::string(shalom) + " abc";
  const Messenger window = *Looper::run(std::make_unique<TextWindow>(content));
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  EXPECT_TRUE(window.send_message(activated).has_value());
  using State = std::tuple<std::string, std::int32_t, std::int32_t>;
  const auto press = [&window](char key) -> std::optional<State> {
    Message message(msg_key_down);
    (void)message.add_string("bytes", std::string(1, key));
    (void)message.add_int32(
        "modifiers",
        static_cast<std::int32_t>(ModifierFlags(Modifier::option).raw()));
    Message reply;
    if (!window.send_message(message).has_value() ||
        !window.send_message(Message(msg_ask_text), &reply, 5s).has_value()) {
      return std::nullopt;
    }
    return State{std::string(reply.get_string("text", "?")),
                 reply.get_int32("start", -1), reply.get_int32("end", -1)};
  };

  // When
  std::vector<State> states;
  bool answered = true;
  for (const char key : {keys::right_arrow, keys::left_arrow, keys::down_arrow,
                         keys::up_arrow, keys::del}) {
    const std::optional<State> state = press(key);
    if (!state.has_value()) {
      answered = false;
      break;
    }
    states.push_back(*state);
  }
  if (answered) {
    (void)window.send_message(msg_quit_requested);
    (void)window.wait_for_looper_quit(5s);
  } else {
    // the window's thread still uses it
    (void)text.release();
  }
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_TRUE(answered) << "the window does not answer after key "
                        << states.size() + 1;
  EXPECT_EQ(states, (std::vector<State>{{content, 8, 8},
                                        {content, 0, 0},
                                        {content, 12, 12},
                                        {content, 0, 0},
                                        {"abc", 0, 0}}));
}

TEST(BidiTest, ShiftArrowsSelectVisuallyInRightToLeftText) {
  // What is tested: A running window with a text view holding "שלום abc"
  //   (right to left), the caret at 0: Shift+Left twice, then Shift+Right;
  //   after each key the window is asked for the text and the selection,
  //   waiting five seconds at most.
  // Success criteria: The window answers each time. Left on the screen is
  //   forward in the Hebrew word: the selection grows from 0 over one
  //   letter (2 bytes), then two (0 to 4); Shift+Right shrinks it back to
  //   the first letter (0 to 2). The anchor stays at 0.
  // Why it matters: Shift with the arrows selects over what is left and
  //   right on the screen, from the selection's anchor, in right-to-left
  //   text too.
  //
  // Given
  auto text = with_right_to_left();
  text::TextSystem::set_default(text.get());
  const std::string content = std::string(shalom) + " abc";
  const Messenger window = *Looper::run(std::make_unique<TextWindow>(content));
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  EXPECT_TRUE(window.send_message(activated).has_value());
  using State = std::tuple<std::string, std::int32_t, std::int32_t>;
  const auto press = [&window](char key) -> std::optional<State> {
    Message message(msg_key_down);
    (void)message.add_string("bytes", std::string(1, key));
    (void)message.add_int32(
        "modifiers",
        static_cast<std::int32_t>(ModifierFlags(Modifier::shift).raw()));
    Message reply;
    if (!window.send_message(message).has_value() ||
        !window.send_message(Message(msg_ask_text), &reply, 5s).has_value()) {
      return std::nullopt;
    }
    return State{std::string(reply.get_string("text", "?")),
                 reply.get_int32("start", -1), reply.get_int32("end", -1)};
  };

  // When
  std::vector<State> states;
  bool answered = true;
  for (const char key :
       {keys::left_arrow, keys::left_arrow, keys::right_arrow}) {
    const std::optional<State> state = press(key);
    if (!state.has_value()) {
      answered = false;
      break;
    }
    states.push_back(*state);
  }
  if (answered) {
    (void)window.send_message(msg_quit_requested);
    (void)window.wait_for_looper_quit(5s);
  } else {
    // the window's thread still uses it
    (void)text.release();
  }
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_TRUE(answered) << "the window does not answer after key "
                        << states.size() + 1;
  EXPECT_EQ(states, (std::vector<State>{
                        {content, 0, 2}, {content, 0, 4}, {content, 0, 2}}));
}

}  // namespace
