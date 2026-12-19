/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/rrect.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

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
  const std::string text = "a\"\n" + std::string(1, '\xff') + "ä";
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

TEST(DumpTest, TheDeepestListIsWrittenToItsInnermostLevel) {
  // What is tested: dump_text() and dump_json() of lists nested in each
  // other with the Canvas DisplayList::max_depth levels deep, the
  // innermost filling a rectangle.
  // Success criteria: The Canvas dropped nothing; every level is written:
  // the text has max_depth + 1 "DisplayList" lines, the JSON as many
  // "bounds", both have the rectangle of the innermost list once, and
  // neither has the marker of a list that is nested too deeply.
  // Why it matters: The writers recurse for each level. The Canvas nests
  // lists no deeper than max_depth, and whatever it records has to be
  // written completely without overflowing the stack.
  //
  // Given
  Canvas leaf({0, 0, 4, 4});
  leaf.fill_rect({0, 0, 4, 4}, Paint{.color = red_color});
  DisplayListRef list = leaf.finish();
  std::uint32_t dropped = 0;
  for (int level = 0; level < DisplayList::max_depth; level++) {
    Canvas canvas({0, 0, 4, 4});
    canvas.draw_list(list, {0, 0});
    dropped += canvas.discarded_operations();
    list = canvas.finish();
  }
  const auto levels = static_cast<std::size_t>(DisplayList::max_depth) + 1;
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
  EXPECT_EQ(dropped, 0U);
  EXPECT_EQ(count(text, "DisplayList bounds="), levels);
  EXPECT_EQ(count(text, "nested too deeply, not written"), 0U);
  EXPECT_EQ(count(text, "FillRect"), 1U);
  EXPECT_EQ(count(json, "\"bounds\""), levels);
  EXPECT_EQ(count(json, "\"list\":null"), 0U);
  EXPECT_EQ(count(json, "FillRect"), 1U);
}

// A list with every operation the Canvas records that make_sample() lacks:
// rounded clips, a gradient with three stops, round caps and bevel joins
// without antialiasing, closed and open polylines, an arc, an image, a
// glyph run with clusters, and paths of both fill rules.
DisplayListRef make_every_operation() {
  const std::array<GradientStop, 3> stops = {
      {{.offset = 0, .color = red_color},
       {.offset = 0.5F, .color = {0, 1, 0, 1}},
       {.offset = 1, .color = {0, 0, 1, 1}}}};
  const Paint gradient = {
      .gradient = *LinearGradient::create({0, 0}, {0, 10}, stops),
      .cap = Paint::Cap::round,
      .join = Paint::Join::bevel,
      .antialias = false};
  const Paint round_join = {
      .color = red_color, .stroke_width = 2, .join = Paint::Join::round};
  const std::array<Point, 3> triangle = {{{0, 0}, {10, 0}, {5, 8}}};
  const std::array<std::uint32_t, 2> glyphs = {36, 72};
  const std::array<Point, 2> positions = {{{0, 0}, {7, 0}}};
  const std::array<std::uint32_t, 2> clusters = {0, 1};
  Path curve;
  curve.move_to({0, 0});
  curve.line_to({10, 0});
  curve.cubic_to({10, 5}, {5, 10}, {0, 10});
  curve.close();
  Path odd = curve;
  odd.set_fill_rule(FillRule::even_odd);

  Canvas canvas({0, 0, 100, 50});
  canvas.save();
  canvas.clip_rrect({.rect = {0, 0, 80, 40}, .radii = Radii::uniform(4)});
  canvas.clip_rrect(
      {.rect = {2, 2, 60, 30}, .radii = {.tl = 1, .tr = 2, .br = 3, .bl = 4}});
  canvas.fill_rrect({.rect = {0, 0, 30, 20}, .radii = Radii::uniform(4)},
                    gradient);
  canvas.stroke_rrect({.rect = {0, 0, 30, 20}, .radii = Radii::uniform(2)},
                      round_join);
  canvas.fill_ring({.rect = {0, 0, 30, 20}, .radii = Radii::uniform(4)},
                   {.rect = {2, 2, 28, 18}, .radii = Radii::uniform(2)},
                   Paint{.color = red_color});
  canvas.stroke_rect({1, 1, 9, 9}, Paint{.color = red_color});
  canvas.fill_convex_polygon(triangle, Paint{.color = red_color});
  canvas.stroke_polyline(triangle, true, Paint{.color = red_color});
  canvas.stroke_polyline(triangle, false, Paint{.color = red_color});
  canvas.stroke_arc({0, 0, 10, 10}, 45, -90, Paint{.color = red_color});
  canvas.draw_image(3, {0, 0, 4, 4}, {10, 10, 18, 18}, 0.5F);
  canvas.set_record_glyph_text(true);
  canvas.draw_glyph_run({.font = 1,
                         .size_px = 12,
                         .glyphs = glyphs,
                         .positions = positions,
                         .text = "ab",
                         .clusters = clusters},
                        {1, 9}, Paint{.color = red_color});
  canvas.fill_path(curve, Paint{.color = red_color});
  canvas.fill_path(odd, Paint{.color = red_color});
  canvas.stroke_path(curve, Paint{.color = red_color});
  canvas.restore();
  canvas.clip_out_rect({10, 10, 20, 20});
  canvas.fill_rect({0, 0, 5, 5}, Paint{.color = red_color});
  return canvas.finish();
}

TEST(DumpTest, EveryOperationIsWrittenInFull) {
  // What is tested: dump_text() and dump_json() of a list with every kind
  // of operation the Canvas records, rounded clips, a gradient, every cap
  // and join, both fill rules, both kinds of polyline.
  // Success criteria: Both forms equal the expected text, which names each
  // operation with all its fields.
  // Why it matters: Snapshot tests compare these dumps (specification 15);
  // an operation or option the writer drops would let a drawing change
  // without the snapshot noticing.
  //
  // When
  const DisplayListRef list = make_every_operation();
  const std::string text = dump_text(*list);
  const std::string json = dump_json(*list);

  // Then
  const std::string paint = "color=(1 0 0 1) width=1 cap=Butt join=Miter aa=1";
  const std::string curve = "path=M(0 0)L(10 0)C(10 5)(5 10)(0 10)Z";
  EXPECT_EQ(
      text,
      "DisplayList bounds=[0 0 100 50] ops=14\n"
      "clip [2 2 60 30] rrect=[0 0 80 40] radii=(4 4 4 4)"
      " rrect=[2 2 60 30] radii=(1 2 3 4)\n"
      "FillRRect rrect=[0 0 30 20] radii=(4 4 4 4) color=(0 0 0 1) width=1"
      " cap=Round join=Bevel aa=0 gradient=(0 0)->(0 10) stop=0:(1 0 0 1)"
      " stop=0.5:(0 1 0 1) stop=1:(0 0 1 1)\n"
      "StrokeRRect rrect=[0 0 30 20] radii=(2 2 2 2) color=(1 0 0 1)"
      " width=2 cap=Butt join=Round aa=1\n"
      "FillRing outer=[0 0 30 20] radii=(4 4 4 4) inner=[2 2 28 18]"
      " radii=(2 2 2 2) " +
          paint +
          "\n"
          "StrokeRect rect=[1 1 9 9] " +
          paint +
          "\n"
          "FillConvexPolygon points=(0 0)(10 0)(5 8) " +
          paint +
          "\n"
          "StrokePolyline points=(0 0)(10 0)(5 8) closed=1 " +
          paint +
          "\n"
          "StrokePolyline points=(0 0)(10 0)(5 8) closed=0 " +
          paint +
          "\n"
          "StrokeArc oval=[0 0 10 10] start=45 sweep=-90 " +
          paint +
          "\n"
          "DrawImage image=3 src=[0 0 4 4] dst=[10 10 18 18] alpha=0.5\n"
          "DrawGlyphRun font=1 size=12 origin=(1 9) color=(1 0 0 1)"
          " glyphs=36@(0 0),72@(7 0) text=\"ab\" clusters=0,1\n"
          "FillPath " +
          curve + " rule=nonzero " + paint + "\nFillPath " + curve +
          " rule=evenodd " + paint + "\nStrokePath " + curve + " " + paint +
          "\n"
          "clip [0 0 100 10] [0 10 10 20] [20 10 100 20] [0 20 100 50]\n"
          "FillRect rect=[0 0 5 5] " +
          paint + "\n");
  const auto has = [&json](const std::string& part) {
    return json.find(part) != std::string::npos;
  };
  EXPECT_TRUE(has(R"({"op":"FillRRect","clip":[[2,2,60,30]],"clipShapes":)"
                  R"([{"rect":[0,0,80,40],"radii":[4,4,4,4]},)"
                  R"({"rect":[2,2,60,30],"radii":[1,2,3,4]}],)"
                  R"("rrect":{"rect":[0,0,30,20],"radii":[4,4,4,4]},)"
                  R"("paint":{"color":[0,0,0,1],"width":1,"cap":"Round",)"
                  R"("join":"Bevel","antialias":false,"gradient":{"p0":[0,0],)"
                  R"("p1":[0,10],"stops":[{"offset":0,"color":[1,0,0,1]},)"
                  R"({"offset":0.5,"color":[0,1,0,1]},)"
                  R"({"offset":1,"color":[0,0,1,1]}]}}})"))
      << json;
  EXPECT_TRUE(has(R"("width":2,"cap":"Butt","join":"Round")")) << json;
  EXPECT_TRUE(has(R"("outer":{"rect":[0,0,30,20],"radii":[4,4,4,4]},)"
                  R"("inner":{"rect":[2,2,28,18],"radii":[2,2,2,2]})"))
      << json;
  EXPECT_TRUE(has(R"("op":"StrokeRect")")) << json;
  EXPECT_TRUE(has(R"("op":"FillConvexPolygon")"
                  R"(,"clip":[[2,2,60,30]],"clipShapes":)"))
      << json;
  EXPECT_TRUE(has(R"("points":[[0,0],[10,0],[5,8]],"paint")")) << json;
  EXPECT_TRUE(has(R"("points":[[0,0],[10,0],[5,8]],"closed":true)")) << json;
  EXPECT_TRUE(has(R"("points":[[0,0],[10,0],[5,8]],"closed":false)")) << json;
  EXPECT_TRUE(has(R"("oval":[0,0,10,10],"start":45,"sweep":-90)")) << json;
  EXPECT_TRUE(has(R"("image":3,"src":[0,0,4,4],"dst":[10,10,18,18],)"
                  R"("alpha":0.5})"))
      << json;
  EXPECT_TRUE(has(R"("glyphs":[{"glyph":36,"at":[0,0]},)"
                  R"({"glyph":72,"at":[7,0]}],"text":"ab","clusters":[0,1]})"))
      << json;
  EXPECT_TRUE(has(R"("path":[["M",[0,0]],["L",[10,0]],)"
                  R"(["C",[10,5],[5,10],[0,10]],["Z"]],"rule":"nonzero")"))
      << json;
  EXPECT_TRUE(has(R"(["Z"]],"rule":"evenodd")")) << json;
  EXPECT_TRUE(has(R"({"op":"StrokePath","clip":[[2,2,60,30]])")) << json;
  EXPECT_TRUE(has(R"(["Z"]],"paint":)")) << json;
  EXPECT_TRUE(has(R"({"op":"FillRect","clip":[[0,0,100,10],[0,10,10,20],)"
                  R"([20,10,100,20],[0,20,100,50]],"rect":[0,0,5,5])"))
      << json;
}

TEST(DumpTest, TextOfEveryLengthIsValidUtf8) {
  // What is tested: The text of glyph runs with code points of two, three
  // and four bytes, a backslash, and broken sequences: a lone continuation
  // byte, a sequence cut short at the end, a lead byte followed by a
  // non-continuation byte, an overlong form, a surrogate and a value above
  // U+10FFFF; in dump_text() and dump_json().
  // Success criteria: Valid code points are kept byte for byte, the
  // backslash is escaped, each broken byte becomes U+FFFD and the bytes
  // after it are read again.
  // Why it matters: The dumps must stay valid UTF-8 and JSON whatever bytes
  // a caller recorded as text (specification 15).
  //
  // Given
  const auto text_of = [](std::string_view bytes) {
    const std::array<std::uint32_t, 1> glyph = {5};
    const std::array<Point, 1> position = {Point{0, 0}};
    Canvas canvas({0, 0, 10, 10});
    canvas.draw_glyph_run({.font = 2,
                           .size_px = 12,
                           .glyphs = glyph,
                           .positions = position,
                           .text = bytes,
                           .clusters = {}},
                          {1, 9}, Paint{.color = red_color});
    const DisplayListRef list = canvas.finish();
    const std::string dumped = dump_text(*list);
    const std::string json = dump_json(*list);
    const std::size_t start = dumped.find(R"(text=")") + 6;
    const std::string from_text =
        dumped.substr(start, dumped.rfind('"') - start);
    const std::size_t json_start = json.find(R"("text":")") + 8;
    const std::string from_json =
        json.substr(json_start, json.find(R"(","clusters")") - json_start);
    EXPECT_EQ(from_text, from_json);
    return from_text;
  };
  const std::string replacement = "\xef\xbf\xbd";
  const auto bytes = [](std::initializer_list<unsigned char> values) {
    std::string text;
    for (const unsigned char value : values) {
      text += static_cast<char>(value);
    }
    return text;
  };

  // When / Then
  EXPECT_EQ(text_of("\u00e4\u20ac\U0001F600\\"),
            "\xc3\xa4\xe2\x82\xac\xf0\x9f\x98\x80\\\\");
  EXPECT_EQ(text_of(bytes({0x80, 'a'})), replacement + "a");
  EXPECT_EQ(text_of(bytes({'a', 0xe2, 0x82})), "a" + replacement + replacement);
  EXPECT_EQ(text_of(bytes({0xc3, 'a'})), replacement + "a");
  EXPECT_EQ(text_of(bytes({0xc0, 0x80})), replacement + replacement);
  EXPECT_EQ(text_of(bytes({0xed, 0xa0, 0x80})),
            replacement + replacement + replacement);
  EXPECT_EQ(text_of(bytes({0xf4, 0x90, 0x80, 0x80})),
            replacement + replacement + replacement + replacement);
  EXPECT_EQ(text_of(bytes({0xf8, 'b'})), replacement + "b");
}

TEST(DumpTest, UnknownOperationsShowTheirCodeAndSize) {
  // What is tested: dump_text() and dump_json() of a deserialized list
  // whose only operation has an opcode this version does not know.
  // Success criteria: The text writes "Unknown code=999 flags=0 bytes=N"
  // and the JSON {"op":"Unknown",...,"code":999,"flags":0,"bytes":N}
  // with N the size of the payload.
  // Why it matters: deserialize() keeps operations of newer versions
  // (specification 11.2); a dump of such a list must still be complete and
  // show what it could not name.
  //
  // Given
  Canvas canvas({0, 0, 10, 10});
  canvas.stroke_arc({0, 0, 10, 10}, 0, 90, Paint{.color = red_color});
  std::vector<std::byte> bytes = canvas.finish()->serialize();
  // The operation starts behind the header (48 bytes) and the clip (its
  // rectangle and no rounded rectangles, 24 bytes).
  const std::uint16_t unknown = 999;
  std::memcpy(&bytes.at(48 + 24), &unknown, sizeof(unknown));
  const auto list = DisplayList::deserialize(bytes);
  ASSERT_TRUE(list.has_value()) << list.error().message;
  const std::size_t size = (*(*list)->ops().begin()).payload().size();

  // When
  const std::string text = dump_text(**list);
  const std::string json = dump_json(**list);

  // Then
  EXPECT_EQ(text, std::format("DisplayList bounds=[0 0 10 10] ops=1\n"
                              "clip [0 0 10 10]\n"
                              "Unknown code=999 flags=0 bytes={}\n",
                              size));
  EXPECT_EQ(json,
            std::format(R"({{"bounds":[0,0,10,10],"ops":[{{"op":"Unknown",)"
                        R"("clip":[[0,0,10,10]],"code":999,"flags":0,)"
                        R"("bytes":{}}}]}})",
                        size));
}

}  // namespace
