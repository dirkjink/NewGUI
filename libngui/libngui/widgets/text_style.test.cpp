/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fixed_text_system.hpp"
#include <libngui/clipboard.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/private/byte_view.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/private/text_style_buffer.hpp>
#include <libngui/widgets/text_view.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace {

using namespace ngui;

constexpr gfx::Color red = gfx::Color::from_rgba8(255, 0, 0);
constexpr gfx::Color blue = gfx::Color::from_rgba8(0, 0, 255);

// Family and style of \a font, as "family/style".
std::string name(const text::Font& font) {
  std::string family;
  std::string style;
  family = font.family();
  style = font.style();
  return family + "/" + style;
}

// The runs of \a view as "offset family/style size" plus "*" for a color
// other than the text color.
std::vector<std::string> runs_text(const widgets::TextView& view,
                                   std::int32_t start, std::int32_t end) {
  const gfx::Color text =
      look::Palette::light().get(look::ColorRole::document_text);
  std::vector<std::string> runs;
  for (const widgets::TextRun& run : view.run_array(start, end)) {
    runs.push_back(std::to_string(run.offset) + " " + name(run.font) + " " +
                   std::to_string(static_cast<int>(run.font.size())) +
                   (run.color == text ? "" : "*"));
  }
  return runs;
}

TEST(TextStyleBufferTest, RangesSplitAndMerge) {
  // What is tested: Haiku's style buffer over a text of 10 bytes in the
  // plain font: bold red set on 3 to 6, then on 6 to 8; the size 20 (size
  // only) on 3 to 8; the style common to all of it; 2 to 9 removed.
  // Success criteria: Setting a style splits the run it lies in (three
  // runs); the same style next to it merges with it; a mode without the
  // color keeps the colors. The common style keeps only what all runs
  // share (neither family and style nor face nor size here) and reports
  // different colors. Removing a range merges the runs that meet.
  // Why it matters: The runs stay minimal and the offsets right through
  // every change, as in Haiku.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  widgets::details::TextStyleBuffer buffer(text::Font::plain(), std::nullopt);
  buffer.set_style_range(0, 10, 10, text::font_all, nullptr, nullptr);
  const text::Font bold = text::Font::bold();
  const std::optional<gfx::Color> optional_red = red;
  text::Font big = text::Font::plain();
  big.set_size(20);

  // When
  buffer.set_style_range(3, 6, 10, text::font_all, &bold, &optional_red);
  const std::int32_t split = buffer.num_runs();
  buffer.set_style_range(6, 8, 10, text::font_all, &bold, &optional_red);
  const std::int32_t merged = buffer.num_runs();
  const std::int32_t bold_end = buffer.run_at(2).offset;
  buffer.set_style_range(3, 8, 10, text::FontMode::size, &big, nullptr);
  const widgets::details::TextStyle sized = buffer.get_style(5);
  text::Font common;
  text::FontModeFlags mode;
  std::optional<gfx::Color> color;
  bool same_color = true;
  buffer.continuous_get_style(&common, &mode, &color, &same_color, 0, 10);
  buffer.remove_style_range(2, 9);

  // Then
  EXPECT_EQ(split, 3);
  EXPECT_EQ(merged, 3);
  EXPECT_EQ(bold_end, 8);
  EXPECT_EQ(name(sized.font), "Default/Bold");
  EXPECT_EQ(sized.font.size(), 20);
  EXPECT_EQ(sized.color, optional_red);
  EXPECT_FALSE(mode.has(text::FontMode::family_and_style));
  EXPECT_FALSE(mode.has(text::FontMode::size));
  EXPECT_FALSE(mode.has(text::FontMode::face));
  EXPECT_FALSE(same_color);
  EXPECT_EQ(buffer.num_runs(), 1);
  EXPECT_EQ(buffer.run_at(0).style.font, text::Font::plain());
  text::TextSystem::set_default(nullptr);
}

TEST(TextStyleBufferTest, WhatTheFirstRunsDoNotShareStaysCleared) {
  // What is tested: The style common to a text of 9 bytes styled bold at
  //   size 20 (0 to 3), then plain (3 to 6), then plain again in another
  //   color (6 to 9): the first run differs from the last in family, style,
  //   face and size; the runs after it are compared with those cleared
  //   already. Then the style common to the two plain runs (3 to 9) alone.
  // Success criteria: Neither family and style nor face nor size are
  //   common to all three, and the colors differ; the two plain runs share
  //   all three and differ in color only.
  // Why it matters: The font panel of an editor shows only what the whole
  //   selection shares (Haiku's _BStyleBuffer_::ContinuousGetStyle()).
  //   Finding 16 of the defect analysis 2026-12-19T12-40-14: the face stayed in
  //   the mode whatever the faces (as in Haiku), so a selection of bold and
  //   regular text counted as one face.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  widgets::details::TextStyleBuffer buffer(text::Font::plain(), std::nullopt);
  text::Font big_bold = text::Font::bold();
  big_bold.set_size(20);
  const text::Font plain = text::Font::plain();
  const std::optional<gfx::Color> optional_red = red;
  const std::optional<gfx::Color> optional_blue = blue;
  buffer.set_style_range(0, 3, 9, text::font_all, &big_bold, &optional_red);
  buffer.set_style_range(3, 6, 9, text::font_all, &plain, &optional_red);
  buffer.set_style_range(6, 9, 9, text::font_all, &plain, &optional_blue);

  // When
  text::Font common;
  text::FontModeFlags mode;
  std::optional<gfx::Color> color;
  bool same_color = true;
  buffer.continuous_get_style(&common, &mode, &color, &same_color, 0, 9);
  text::FontModeFlags plain_mode;
  bool plain_same_color = true;
  buffer.continuous_get_style(&common, &plain_mode, &color, &plain_same_color,
                              3, 9);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(buffer.num_runs(), 3);
  EXPECT_FALSE(mode.has(text::FontMode::family_and_style));
  EXPECT_FALSE(mode.has(text::FontMode::size));
  EXPECT_FALSE(mode.has(text::FontMode::face));
  EXPECT_FALSE(same_color);
  EXPECT_TRUE(plain_mode.has(text::FontMode::family_and_style));
  EXPECT_TRUE(plain_mode.has(text::FontMode::size));
  EXPECT_TRUE(plain_mode.has(text::FontMode::face));
  EXPECT_FALSE(plain_same_color);
}

TEST(TextStyleBufferTest, AnEmptyBufferAnswersWithItsNullStyle) {
  // What is tested: A style buffer without runs (plain, no color): its
  //   style at 0, its style range, its common style (into every out
  //   parameter, then into none), a removed range; the null style made
  //   invalid, then set at offset 2 of a text with a bold run from 0 to 4;
  //   a reversed range; a range styled like the run after it; only a color
  //   given with all modes, and a color with the face mode only; a bold
  //   run between plain ones made plain again.
  // Success criteria: Without runs, everything answers with the null style
  //   (plain, one color, all modes) and nothing is removed. The invalid
  //   null style is taken from the run before the offset (bold) and is
  //   valid again. A reversed range styles nothing. Bold set on a plain
  //   run before a bold one merges them into one run. A color alone with
  //   all modes colors the run and keeps its font; with the face mode only
  //   it is not applied. Plain set on a bold run between plain ones
  //   joins the three runs into one.
  // Why it matters: TextView asks its style buffer before any text has a
  //   style, and its typing style follows the caret (Haiku's
  //   _BStyleBuffer_).
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  widgets::details::TextStyleBuffer buffer(text::Font::plain(), std::nullopt);
  const text::Font bold = text::Font::bold();
  const text::Font plain = text::Font::plain();
  const std::optional<gfx::Color> optional_red = red;
  const std::optional<gfx::Color> optional_blue = blue;

  // When
  const widgets::details::TextStyle empty_style = buffer.get_style(0);
  const auto empty_range = buffer.get_style_range(0, 5);
  text::Font common;
  text::FontModeFlags mode;
  std::optional<gfx::Color> color = red;
  bool same_color = false;
  buffer.continuous_get_style(&common, &mode, &color, &same_color, 0, 0);
  buffer.continuous_get_style(nullptr, nullptr, nullptr, nullptr, 0, 0);
  buffer.remove_style_range(0, 2);
  const std::int32_t empty_runs = buffer.num_runs();
  const bool valid_at_first = buffer.is_valid_null_style();
  buffer.set_style_range(0, 4, 8, text::font_all, &bold, &optional_red);
  buffer.set_style_range(4, 8, 8, text::font_all, &plain, &optional_red);
  buffer.invalidate_null_style();
  const bool invalid = !buffer.is_valid_null_style();
  buffer.set_null_style(text::FontMode::size, &plain, nullptr, 2);
  const widgets::details::TextStyle null_style = buffer.null_style();
  const bool valid_again = buffer.is_valid_null_style();
  buffer.set_style_range(3, 2, 8, text::font_all, &plain, &optional_red);
  const std::int32_t reversed_runs = buffer.num_runs();
  buffer.set_style_range(4, 8, 8, text::font_all, &bold, &optional_red);
  const std::int32_t merged_runs = buffer.num_runs();
  buffer.set_style_range(0, 8, 8, text::font_all, nullptr, &optional_blue);
  const widgets::details::TextStyle recolored = buffer.get_style(1);
  buffer.set_style_range(0, 8, 8, text::FontMode::face, &plain, &optional_red);
  const widgets::details::TextStyle face_only = buffer.get_style(1);
  widgets::details::TextStyleBuffer between(text::Font::plain(), std::nullopt);
  const std::optional<gfx::Color> no_color;
  between.set_style_range(0, 6, 6, text::font_all, &plain, &no_color);
  between.set_style_range(2, 4, 6, text::font_all, &bold, &no_color);
  const std::int32_t split_runs = between.num_runs();
  between.set_style_range(2, 4, 6, text::font_all, &plain, &no_color);
  const std::int32_t joined_runs = between.num_runs();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(empty_style.font, text::Font::plain());
  ASSERT_EQ(empty_range.size(), 1U);
  EXPECT_EQ(empty_range[0].offset, 0);
  EXPECT_EQ(common, text::Font::plain());
  EXPECT_EQ(mode, text::font_all);
  EXPECT_EQ(color, std::nullopt);
  EXPECT_TRUE(same_color);
  EXPECT_EQ(empty_runs, 0);
  EXPECT_TRUE(valid_at_first);
  EXPECT_TRUE(invalid);
  EXPECT_EQ(name(null_style.font), "Default/Bold");
  EXPECT_TRUE(valid_again);
  EXPECT_EQ(reversed_runs, 2);
  EXPECT_EQ(merged_runs, 1);
  EXPECT_EQ(name(recolored.font), "Default/Bold");
  EXPECT_EQ(recolored.color, optional_blue);
  EXPECT_EQ(name(face_only.font), "Default/Regular");
  EXPECT_EQ(face_only.color, optional_blue);
  EXPECT_EQ(split_runs, 3);
  EXPECT_EQ(joined_runs, 1);
}

TEST(TextStyleTest, RunsHaveTheirFontsAndColors) {
  // What is tested: With the fixed text system (ascent 9, descent 3,
  // leading 1 at 12), a stylable text view with "Hello World": bold red
  // on "World", then the size 24 (size only) on "Hello"; the run arrays
  // of all and of 3 to 8; the style at 7 and of the selection. A text
  // view that is not stylable, "abc", with bold red on "b".
  // Success criteria: The runs are the plain font in the text color and
  // "World" in bold red; a run array is relative to its start. The
  // selection's style keeps the size of its last run but not family and
  // style, and reports two colors. The size changes only the size, and
  // the first line is as high as the bigger font: 18 + 6 + 2 rounded up
  // plus 1. Not stylable, the whole text takes the style.
  // Why it matters: Styled text (Haiku's text_run_array) is what editors
  // like StyledEdit build on.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  widgets::TextView view({0, 0, 300, 100}, "view", {0, 0, 300, 100});
  view.set_stylable(true);
  view.set_text("Hello World");
  widgets::TextView plain({0, 0, 300, 100}, "plain", {0, 0, 300, 100});
  plain.set_text("abc");
  const text::Font bold = text::Font::bold();
  text::Font big = text::Font::plain();
  big.set_size(24);

  // When
  view.set_font_and_color(6, 11, &bold, text::font_all, &red);
  const std::vector<std::string> styled = runs_text(view, 0, 11);
  const std::vector<std::string> part = runs_text(view, 3, 8);
  text::Font at7;
  gfx::Color color7{};
  view.get_font_and_color(7, &at7, &color7);
  view.select(0, 11);
  text::Font common;
  text::FontModeFlags mode;
  bool same_color = true;
  view.get_font_and_color(&common, &mode, nullptr, &same_color);
  view.set_font_and_color(0, 5, &big, text::FontMode::size);
  const std::vector<std::string> sized = runs_text(view, 0, 11);
  plain.set_font_and_color(1, 2, &bold, text::font_all, &red);

  // Then
  EXPECT_EQ(styled, (std::vector<std::string>{"0 Default/Regular 12",
                                              "6 Default/Bold 12*"}));
  EXPECT_EQ(part, (std::vector<std::string>{"0 Default/Regular 12",
                                            "3 Default/Bold 12*"}));
  EXPECT_EQ(name(at7), "Default/Bold");
  EXPECT_EQ(color7, red);
  EXPECT_FALSE(mode.has(text::FontMode::family_and_style));
  EXPECT_TRUE(mode.has(text::FontMode::size));
  EXPECT_FALSE(same_color);
  EXPECT_EQ(sized, (std::vector<std::string>{"0 Default/Regular 24",
                                             "5 Default/Regular 12",
                                             "6 Default/Bold 12*"}));
  EXPECT_EQ(view.line_height(0), 27);
  EXPECT_EQ(runs_text(plain, 0, 3),
            (std::vector<std::string>{"0 Default/Bold 12*"}));
  text::TextSystem::set_default(nullptr);
}

TEST(TextStyleTest, TypedTextTakesTheNullStyle) {
  // What is tested: A stylable text view with "ab", the caret at the end
  // given bold blue by set_font_and_color(); "c" and "d" inserted; the caret
  // put after "a" and "x" inserted; then 2 to 4 deleted.
  // Success criteria: Styling the caret changes no text, but what is
  // inserted there next is bold blue, and so is what follows it. After
  // the caret moved, inserted text takes the style before it (plain).
  // Deleting keeps the runs of what is left.
  // Why it matters: Choosing a style and typing is how styled text is
  // written (Haiku's null style).
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  widgets::TextView view({0, 0, 300, 100}, "view", {0, 0, 300, 100});
  view.set_stylable(true);
  view.set_text("ab");
  const text::Font bold = text::Font::bold();

  // When
  view.select(2, 2);
  view.set_font_and_color(&bold, text::font_all, &blue);
  const std::vector<std::string> before = runs_text(view, 0, 2);
  view.insert("c");
  view.insert("d");
  const std::vector<std::string> typed = runs_text(view, 0, 4);
  view.select(1, 1);
  view.insert("x");
  const std::string text(view.text());
  const std::vector<std::string> inserted = runs_text(view, 0, 5);
  view.erase(2, 4);

  // Then
  EXPECT_EQ(before, (std::vector<std::string>{"0 Default/Regular 12"}));
  EXPECT_EQ(typed, (std::vector<std::string>{"0 Default/Regular 12",
                                             "2 Default/Bold 12*"}));
  EXPECT_EQ(text, "axbcd");
  EXPECT_EQ(inserted, (std::vector<std::string>{"0 Default/Regular 12",
                                                "3 Default/Bold 12*"}));
  EXPECT_EQ(view.text(), "axd");
  EXPECT_EQ(
      runs_text(view, 0, 3),
      (std::vector<std::string>{"0 Default/Regular 12", "2 Default/Bold 12*"}));
  text::TextSystem::set_default(nullptr);
}

TEST(TextStyleTest, TheCaretsStyleOutlivesMakingTheViewEditable) {
  // What is tested: A stylable text view with "ab" that cannot be edited,
  // the caret at its end given bold blue by set_font_and_color(); then made
  // editable and "c" typed.
  // Success criteria: "c" is bold blue: the runs are plain from 0 and bold
  // from 2.
  // Why it matters: set_font_and_color() without a selection styles what is
  // typed next. make_editable(true) dropped that style (Haiku invalidates
  // its null style there for its text controls, which recolor the text
  // through the styles; NewGUI's set the text color), so the typed text
  // was plain.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  widgets::TextView view({0, 0, 300, 100}, "view", {0, 0, 300, 100});
  view.set_stylable(true);
  view.set_text("ab");
  view.make_editable(false);
  const text::Font bold = text::Font::bold();

  // When
  view.select(2, 2);
  view.set_font_and_color(&bold, text::font_all, &blue);
  view.make_editable(true);
  view.key_down("c");

  // Then
  EXPECT_EQ(view.text(), "abc");
  EXPECT_EQ(
      runs_text(view, 0, 3),
      (std::vector<std::string>{"0 Default/Regular 12", "2 Default/Bold 12*"}));
  text::TextSystem::set_default(nullptr);
}

TEST(TextStyleTest, RunsBeyondTheInsertedTextStyleNothingElse) {
  // What is tested: "XY" inserted behind "Hello" in a stylable text view
  // with runs whose offsets lie outside it, as a drop from another
  // program may bring them: bold red from -5, the size 24 in blue from 1,
  // bold red again from the largest int32.
  // Success criteria: "Hello" keeps its plain font; the run before the
  // inserted text styles it from its start ("X" bold red), the next "Y";
  // the last one styles nothing.
  // Why it matters: The runs of a drop were not pinned to the inserted
  // text as those of a paste are: the first restyled the text before it,
  // and adding the largest offset overflowed (undefined behavior).
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  widgets::TextView view({0, 0, 300, 100}, "view", {0, 0, 300, 100});
  view.set_stylable(true);
  view.set_text("Hello");
  text::Font big = text::Font::plain();
  big.set_size(24);
  const widgets::TextRunArray runs = {
      {.offset = -5, .font = text::Font::bold(), .color = red},
      {.offset = 1, .font = big, .color = blue},
      {.offset = std::numeric_limits<std::int32_t>::max(),
       .font = text::Font::bold(),
       .color = red}};

  // When
  view.insert(5, "XY", &runs);
  const std::vector<std::string> styled = runs_text(view, 0, 7);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(view.text(), "HelloXY");
  EXPECT_EQ(styled, (std::vector<std::string>{"0 Default/Regular 12",
                                              "5 Default/Bold 12*",
                                              "6 Default/Regular 24*"}));
}

TEST(TextStyleTest, TheClipboardAndUndoKeepTheRuns) {
  // What is tested: A stylable text view with "Hello World", "World" bold
  // red: "o Wo" (4 to 8) copied to a clipboard; pasted into a stylable
  // view with "[]" between the brackets, into one that is not stylable,
  // and into a stylable one where 'o' is disallowed; then all of the
  // first view cut and the cut undone.
  // Success criteria: The clipboard has the text and the runs, flattened
  // ("application/x-vnd.Be-text_run_array"): plain from 0, bold red
  // from 2. Pasted into a stylable view, the text keeps its runs; into
  // one that is not, only the text arrives in its style. Without the
  // 'o's the runs move with the text left (" W": bold from 1). Undoing
  // the cut brings the text back with its runs.
  // Why it matters: Styled text survives copy, paste and undo, as in
  // Haiku.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  Clipboard clipboard("styles");
  const text::Font bold = text::Font::bold();
  widgets::TextView source({0, 0, 300, 100}, "source", {0, 0, 300, 100});
  source.set_stylable(true);
  source.set_text("Hello World");
  source.set_font_and_color(6, 11, &bold, text::font_all, &red);
  const std::vector<std::string> original = runs_text(source, 0, 11);
  widgets::TextView styled({0, 0, 300, 100}, "styled", {0, 0, 300, 100});
  styled.set_stylable(true);
  styled.set_text("[]");
  widgets::TextView plain({0, 0, 300, 100}, "plain", {0, 0, 300, 100});
  plain.set_text("[]");
  widgets::TextView filtered({0, 0, 300, 100}, "filtered", {0, 0, 300, 100});
  filtered.set_stylable(true);
  filtered.disallow_char('o');

  // When
  source.select(4, 8);
  source.copy(&clipboard);
  widgets::TextRunArray on_clipboard;
  if (clipboard.lock()) {
    if (auto data = clipboard.data()->find_data(
            "application/x-vnd.Be-text_run_array", TypeCode::mime)) {
      if (auto runs = widgets::TextView::unflatten_run_array(*data)) {
        on_clipboard = *runs;
      }
    }
    clipboard.unlock();
  }
  styled.select(1, 1);
  styled.paste(&clipboard);
  plain.select(1, 1);
  plain.paste(&clipboard);
  filtered.paste(&clipboard);
  source.select_all();
  source.cut(&clipboard);
  const std::string cut(source.text());
  source.undo(&clipboard);

  // Then
  ASSERT_EQ(on_clipboard.size(), 2U);
  EXPECT_EQ(on_clipboard[1].offset, 2);
  EXPECT_EQ(name(on_clipboard[1].font), "Default/Bold");
  EXPECT_EQ(on_clipboard[1].color, red);
  EXPECT_EQ(styled.text(), "[o Wo]");
  EXPECT_EQ(
      runs_text(styled, 0, 6),
      (std::vector<std::string>{"0 Default/Regular 12", "3 Default/Bold 12*",
                                "5 Default/Regular 12"}));
  EXPECT_EQ(plain.text(), "[o Wo]");
  EXPECT_EQ(runs_text(plain, 0, 6),
            (std::vector<std::string>{"0 Default/Regular 12"}));
  EXPECT_EQ(filtered.text(), " W");
  EXPECT_EQ(
      runs_text(filtered, 0, 2),
      (std::vector<std::string>{"0 Default/Regular 12", "1 Default/Bold 12*"}));
  EXPECT_EQ(cut, "");
  EXPECT_EQ(source.text(), "Hello World");
  EXPECT_EQ(runs_text(source, 0, 11), original);
  text::TextSystem::set_default(nullptr);
}

TEST(TextStyleTest, RunArraysFlattenAsInHaiku) {
  // What is tested: A run array of the plain font in red from 0 and the
  // bold font at 18 in (10, 20, 30) from 5, flattened and unflattened;
  // data with another magic number, and data cut short.
  // Success criteria: The flattened data is Haiku's: 'Ali!', version 0
  // and the count, big endian, then 148 bytes per run (the offset, family
  // and style in 64 bytes each, size, shear 90, face, RGBA, reserved);
  // unflattened, the runs are as before. Other data is bad_data.
  // Why it matters: Styled text on the clipboard has Haiku's format, so
  // that it can be exchanged with what reads that format.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  text::Font bold = text::Font::bold();
  bold.set_size(18);
  const widgets::TextRunArray runs = {
      {.offset = 0, .font = text::Font::plain(), .color = red},
      {.offset = 5, .font = bold, .color = gfx::Color::from_rgba8(10, 20, 30)}};

  // When
  const std::vector<std::byte> flattened =
      widgets::TextView::flatten_run_array(runs);
  const auto unflattened = widgets::TextView::unflatten_run_array(flattened);
  std::vector<std::byte> other_magic = flattened;
  other_magic[0] = std::byte{'X'};
  const std::vector<std::byte> cut_short(flattened.begin(),
                                         flattened.end() - 1);

  // Then
  ASSERT_EQ(flattened.size(), 12U + (2 * 148));
  const auto byte = [&](std::size_t at) {
    return static_cast<int>(flattened[at]);
  };
  EXPECT_EQ(std::string(ngui::details::byte_pointer<char>(flattened.data()), 4),
            "Ali!");
  EXPECT_EQ(byte(11), 2);
  EXPECT_EQ(byte(12 + 148 + 3), 5);
  // The family name, ended by a zero byte, at \a at.
  const auto name_at = [&](std::size_t at) {
    return std::string(ngui::details::byte_pointer<char>(&flattened.at(at)));
  };
  EXPECT_EQ(name_at(16), "Default");
  EXPECT_EQ(name_at(12 + 148 + 68), "Bold");
  // face (B_BOLD_FACE) and color of the second run
  EXPECT_EQ(byte(12 + 148 + 141), 0x20);
  EXPECT_EQ(byte(12 + 148 + 142), 10);
  EXPECT_EQ(byte(12 + 148 + 145), 255);
  ASSERT_TRUE(unflattened.has_value());
  ASSERT_EQ(unflattened->size(), 2U);
  EXPECT_EQ((*unflattened)[1].offset, 5);
  EXPECT_EQ((*unflattened)[1].font, bold);
  EXPECT_EQ((*unflattened)[1].color, runs[1].color);
  EXPECT_EQ((*unflattened)[0].color, red);
  EXPECT_EQ(widgets::TextView::unflatten_run_array(other_magic).error().code,
            ErrorCode::bad_data);
  EXPECT_EQ(widgets::TextView::unflatten_run_array(cut_short).error().code,
            ErrorCode::bad_data);
  text::TextSystem::set_default(nullptr);
}

}  // namespace
