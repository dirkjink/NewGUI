/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/paint.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include <gtest/gtest.h>

#include <libngui/gfx/canvas.hpp>

namespace {

using namespace ngui::gfx;

constexpr Color red_color = {1, 0, 0, 1};

DisplayListRef make_sample() {
  Canvas child({0, 0, 4, 4});
  child.fill_ellipse({0, 0, 4, 4}, Paint{.color = {0, 0, 1, 0.5F}});
  const DisplayListRef child_list = child.finish();

  const std::array<Line, 2> lines = {
      {{.p0 = {0, 0.5F}, .p1 = {10, 0.5F}, .color = red_color},
       {.p0 = {0, 1.5F}, .p1 = {10, 1.5F}, .color = {0, 1, 0, 1}}}};
  Canvas canvas({0, 0, 100, 50});
  canvas.fill_rect({0.12345F, -0.0001F, 10, 10}, Paint{.color = red_color});
  canvas.clip_rect({0, 0, 50, 50});
  canvas.draw_lines(lines, 1, Paint::Cap::square);
  canvas.draw_list(child_list, {20, 20});
  return canvas.finish();
}

TEST(DumpTest, TextIsReadableAndDeterministic) {
  // What is tested: dump_text() of a list with a fill, lines under a new
  // clip and a nested list.
  // Success criteria: Exactly the expected text: names instead of opcodes,
  // a clip line when the clip changes, numbers rounded to three decimals
  // without trailing zeros (-0.0001 becomes 0), the child indented.
  // Why it matters: Snapshot tests compare this text against checked-in
  // references (specification 15 and 20.5); it must not depend on the
  // platform or the locale.
  //
  // When
  const std::string text = dump_text(*make_sample());

  // Then
  EXPECT_EQ(text,
            "DisplayList bounds=[0 0 100 50] ops=3\n"
            "clip [0 0 100 50]\n"
            "FillRect rect=[0.123 0 10 10] color=(1 0 0 1) width=1 cap=Butt "
            "join=Miter aa=1\n"
            "clip [0 0 50 50]\n"
            "DrawLines width=1 cap=Square line=(0 0.5)->(10 0.5):(1 0 0 1)"
            " line=(0 1.5)->(10 1.5):(0 1 0 1)\n"
            "DrawList offset=(20 20)\n"
            "  DisplayList bounds=[0 0 4 4] ops=1\n"
            "  clip [0 0 4 4]\n"
            "  FillEllipse rect=[0 0 4 4] color=(0 0 1 0.5) width=1 cap=Butt "
            "join=Miter aa=1\n");
}

TEST(DumpTest, JsonResolvesClipsAndNests) {
  // What is tested: dump_json() of the same list.
  // Success criteria: Exactly the expected JSON: every operation carries
  // its clip rectangles, the nested list appears inline under "list".
  // Why it matters: Tools and the test kit read the JSON form
  // (specification 15); resolved clips make each operation self-contained.
  //
  // When
  const std::string json = dump_json(*make_sample());

  // Then
  EXPECT_EQ(
      json,
      "{\"bounds\":[0,0,100,50],\"ops\":["
      "{\"op\":\"FillRect\",\"clip\":[[0,0,100,50]],\"rect\":[0.123,0,10,10],"
      "\"paint\":{\"color\":[1,0,0,1],\"width\":1,\"cap\":\"Butt\",\"join\":"
      "\"Miter\","
      "\"antialias\":true}},"
      "{\"op\":\"DrawLines\",\"clip\":[[0,0,50,50]],\"width\":1,\"cap\":"
      "\"Square\","
      "\"lines\":[{\"p0\":[0,0.5],\"p1\":[10,0.5],\"color\":[1,0,0,1]},"
      "{\"p0\":[0,1.5],\"p1\":[10,1.5],\"color\":[0,1,0,1]}]},"
      "{\"op\":\"DrawList\",\"clip\":[[0,0,50,50]],\"offset\":[20,20],\"list\":"
      "{\"bounds\":[0,0,4,4],\"ops\":[{\"op\":\"FillEllipse\",\"clip\":[[0,0,4,"
      "4]],"
      "\"rect\":[0,0,4,4],\"paint\":{\"color\":[0,0,1,0.5],\"width\":1,\"cap\":"
      "\"Butt\","
      "\"join\":\"Miter\",\"antialias\":true}}]}}]}");
}

TEST(DumpTest, TurnedTextShowsItsTurn) {
  // What is tested: dump_text() and dump_json() of a glyph run turned
  // clockwise and one upright.
  // Success criteria: The turned run has "turn=90" (JSON "turn":90)
  // before its glyphs; the upright one has no turn at all, so dumps of
  // lists without turns stay as they were.
  // Why it matters: Snapshot tests of side tabs compare dumps; the turn
  // must show (specification 15).
  //
  // Given
  Canvas canvas({0, 0, 40, 40});
  const std::array<std::uint32_t, 1> glyph = {7};
  const std::array<Point, 1> position = {Point{0, 0}};
  canvas.set_text_turn(QuarterTurn::clockwise, {10, 10});
  canvas.draw_glyph_run({.font = 1,
                         .size_px = 12,
                         .glyphs = glyph,
                         .positions = position,
                         .text = {},
                         .clusters = {}},
                        {10, 10}, Paint{.color = red_color});
  canvas.set_text_turn(QuarterTurn::none, {0, 0});
  canvas.draw_glyph_run({.font = 1,
                         .size_px = 12,
                         .glyphs = glyph,
                         .positions = position,
                         .text = {},
                         .clusters = {}},
                        {10, 10}, Paint{.color = red_color});
  const DisplayListRef list = canvas.finish();

  // When
  const std::string text = dump_text(*list);
  const std::string json = dump_json(*list);

  // Then
  EXPECT_NE(text.find("color=(1 0 0 1) turn=90 glyphs=7@(0 0)\n"),
            std::string::npos)
      << text;
  EXPECT_NE(text.find("color=(1 0 0 1) glyphs=7@(0 0)\n"), std::string::npos)
      << text;
  EXPECT_EQ(text.find("turn=0"), std::string::npos);
  EXPECT_NE(json.find(",\"turn\":90,\"glyphs\":["), std::string::npos) << json;
  EXPECT_EQ(json.find("\"turn\":0"), std::string::npos);
}

TEST(DumpTest, GlyphTextIsEscaped) {
  // What is tested: The text of a glyph run with a quote, a newline and an
  // invalid UTF-8 byte, in both forms.
  // Success criteria: Quote and newline are escaped, the invalid byte
  // becomes U+FFFD, the rest is kept.
  // Why it matters: The text of a run is not checked for valid UTF-8 when
  // recorded; the JSON form must stay valid JSON regardless.
  //
  // Given
  const std::array<std::uint32_t, 1> glyph = {5};
  const std::array<Point, 1> position = {{{0, 0}}};
  const std::u8string text =
      u8"a\"\n" + std::u8string(1, char8_t(0xff)) + u8"ä";
  Canvas canvas({0, 0, 10, 10});
  canvas.draw_glyph_run({.font = 2,
                         .size_px = 12,
                         .glyphs = glyph,
                         .positions = position,
                         .text = text,
                         .clusters = {}},
                        {1, 9}, Paint{.color = red_color});
  const DisplayListRef list = canvas.finish();

  // When
  const std::string dumped = dump_text(*list);
  const std::string json = dump_json(*list);

  // Then
  EXPECT_NE(dumped.find("text=\"a\\\"\\u000a\xef\xbf\xbd\xc3\xa4\""),
            std::string::npos)
      << dumped;
  EXPECT_NE(json.find("\"text\":\"a\\\"\\u000a\xef\xbf\xbd\xc3\xa4\""),
            std::string::npos)
      << json;
  EXPECT_NE(dumped.find("glyphs=5@(0 0)"), std::string::npos) << dumped;
}

TEST(DumpTest, FalseBoldShowsItsWidth) {
  // What is tested: dump_text() and dump_json() of a glyph run with a false
  // bold width of 1.25 pixels.
  // Success criteria: "bold=1.25" (JSON "bold":1.25) before its glyphs.
  // Why it matters: Snapshot tests compare dumps; false bold (Haiku's
  // SetFalseBoldWidth(), specification 16) must show.
  //
  // Given
  Canvas canvas({0, 0, 40, 40});
  const std::array<std::uint32_t, 1> glyph = {7};
  const std::array<Point, 1> position = {Point{0, 0}};
  canvas.draw_glyph_run({.font = 1,
                         .size_px = 12,
                         .glyphs = glyph,
                         .positions = position,
                         .text = {},
                         .clusters = {},
                         .false_bold_width = 1.25F},
                        {10, 10}, Paint{.color = red_color});
  const DisplayListRef list = canvas.finish();

  // When
  const std::string text = dump_text(*list);
  const std::string json = dump_json(*list);

  // Then
  EXPECT_NE(text.find("color=(1 0 0 1) bold=1.25 glyphs=7@(0 0)\n"),
            std::string::npos)
      << text;
  EXPECT_NE(json.find(",\"bold\":1.25,\"glyphs\":["), std::string::npos)
      << json;
}

TEST(DumpTest, DeepNestingEndsInAMarker) {
  // What is tested: dump_text() and dump_json() of 300 lists nested in each
  // other with the Canvas, the innermost filling a rectangle.
  // Success criteria: As in the backends, 256 levels below the outer list
  // are written: the text has 257 "DisplayList" lines and once the line
  // "nested too deeply, not written", indented 257 levels; the JSON has
  // 257 "bounds" and once "list":null. The rectangle of the innermost list
  // is in neither.
  // Why it matters: The writers recurse for each level; lists from the
  // Canvas may nest without a limit, and a deep one overflowed the stack.
  //
  // Given
  Canvas leaf({0, 0, 4, 4});
  leaf.fill_rect({0, 0, 4, 4}, Paint{.color = red_color});
  DisplayListRef list = leaf.finish();
  for (int level = 1; level < 300; level++) {
    Canvas canvas({0, 0, 4, 4});
    canvas.draw_list(list, {0, 0});
    list = canvas.finish();
  }
  const auto count = [](const std::string& text, const std::string& part) {
    std::size_t found = 0;
    for (std::size_t at = text.find(part); at != std::string::npos;
         at = text.find(part, at + part.size())) {
      found++;
    }
    return found;
  };

  // When
  const std::string text = dump_text(*list);
  const std::string json = dump_json(*list);

  // Then
  EXPECT_EQ(count(text, "DisplayList bounds="), 257U);
  EXPECT_EQ(
      count(text, "\n" + std::string(static_cast<std::size_t>(2 * 257), ' ') +
                      "nested too deeply, not written\n"),
      1U);
  EXPECT_EQ(count(text, "FillRect"), 0U);
  EXPECT_EQ(count(json, "\"bounds\""), 257U);
  EXPECT_EQ(count(json, "\"list\":null"), 1U);
  EXPECT_EQ(count(json, "FillRect"), 0U);
}

}  // namespace
