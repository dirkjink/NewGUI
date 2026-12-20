/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rrect.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>
#include <vector>

namespace {

using namespace ngui::gfx;

constexpr Color red_color = {1, 0, 0, 1};
constexpr float nan = std::numeric_limits<float>::quiet_NaN();

std::vector<Op> operations(const DisplayList& list) {
  return {list.ops().begin(), list.ops().end()};
}

std::vector<IntRect> clip_of(const DisplayList& list, const Op& op) {
  const std::span<const IntRect> rects = list.clip(op.clip_index());
  return {rects.begin(), rects.end()};
}

TEST(CanvasTest, TranslationIsAppliedAndRestored) {
  // What is tested: translate() inside save()/restore() pairs, nested, and
  // a fill_rect after each step.
  // Success criteria: The recorded rectangles carry the accumulated
  // translation; after restore() the previous translation applies again.
  // Why it matters: The DisplayList holds only absolute coordinates, and
  // Save, Restore and Translate do not appear in it (specification 11.2).
  //
  // Given
  Canvas canvas({0, 0, 100, 100});

  // When
  canvas.save();
  canvas.translate(10, 20);
  canvas.fill_rect({0, 0, 5, 5}, Paint{});
  canvas.save();
  canvas.translate(1, 1);
  canvas.fill_rect({0, 0, 5, 5}, Paint{});
  canvas.restore();
  canvas.fill_rect({0, 0, 5, 5}, Paint{});
  canvas.restore();
  canvas.fill_rect({0, 0, 5, 5}, Paint{});
  const DisplayListRef list = canvas.finish();

  // Then
  const std::vector<Op> ops = operations(*list);
  ASSERT_EQ(ops.size(), 4U);
  EXPECT_EQ(ops[0].as<RectRecord>().rect, (Rect{10, 20, 15, 25}));
  EXPECT_EQ(ops[1].as<RectRecord>().rect, (Rect{11, 21, 16, 26}));
  EXPECT_EQ(ops[2].as<RectRecord>().rect, (Rect{10, 20, 15, 25}));
  EXPECT_EQ(ops[3].as<RectRecord>().rect, (Rect{0, 0, 5, 5}));
  EXPECT_EQ(list->bounds(), (Rect{0, 0, 100, 100}));
}

TEST(CanvasTest, ClipIsRoundedAfterTranslation) {
  // What is tested: clip_rect() with fractional edges under a fractional
  // translation, and clip_out_rect() inside it.
  // Success criteria: The edges are translated first and then rounded with
  // floor(v + 0.5): 0.3 + 0.2 = 0.5 becomes 1; clip_out_rect() cuts a hole.
  // Why it matters: This is the clip rule of specification 7; rounding
  // before the translation would shift clips by a pixel.
  //
  // Given
  Canvas canvas({0, 0, 100, 100});

  // When
  canvas.translate(0.2F, 0);
  canvas.clip_rect({0.3F, 0, 40.2F, 40});
  canvas.clip_out_rect({9.8F, 10, 19.8F, 20});
  canvas.fill_rect({0, 0, 100, 100}, Paint{});
  const DisplayListRef list = canvas.finish();

  // Then
  const std::vector<Op> ops = operations(*list);
  ASSERT_EQ(ops.size(), 1U);
  EXPECT_EQ(
      clip_of(*list, ops[0]),
      (std::vector<IntRect>{
          {1, 0, 40, 10}, {1, 10, 10, 20}, {20, 10, 40, 20}, {1, 20, 40, 40}}));
}

TEST(CanvasTest, ClipsAreSharedUntilTheyChange) {
  // What is tested: Several operations under the same clip, then under a
  // narrower clip, then after restore() under the first clip again.
  // Success criteria: Consecutive operations under one clip share a clip
  // entry; a change gives a new entry; restore() brings back the old area.
  // Why it matters: Specification 11.2 shares clip entries between
  // consecutive operations; Save and Restore must restore the clip.
  //
  // Given
  Canvas canvas({0, 0, 100, 100});

  // When
  canvas.fill_rect({0, 0, 10, 10}, Paint{});
  canvas.fill_rect({10, 10, 20, 20}, Paint{});
  canvas.save();
  canvas.clip_rect({0, 0, 50, 50});
  canvas.fill_rect({0, 0, 10, 10}, Paint{});
  canvas.restore();
  canvas.fill_rect({0, 0, 10, 10}, Paint{});
  const DisplayListRef list = canvas.finish();

  // Then
  const std::vector<Op> ops = operations(*list);
  ASSERT_EQ(ops.size(), 4U);
  EXPECT_EQ(ops[0].clip_index(), ops[1].clip_index());
  EXPECT_NE(ops[1].clip_index(), ops[2].clip_index());
  EXPECT_EQ(clip_of(*list, ops[2]), (std::vector<IntRect>{{0, 0, 50, 50}}));
  EXPECT_EQ(clip_of(*list, ops[3]), (std::vector<IntRect>{{0, 0, 100, 100}}));
}

TEST(CanvasTest, EmptyClipDropsDrawingUntilRestore) {
  // What is tested: Drawing after clip_rect() with a rectangle outside the
  // bounds, then after restore().
  // Success criteria: Nothing is recorded under the empty clip, and it does
  // not count as discarded; after restore() drawing is recorded again.
  // Why it matters: Specification 7: with an empty clip region the frontend
  // drops all drawing operations until the matching Restore.
  //
  // Given
  Canvas canvas({0, 0, 100, 100});

  // When
  canvas.save();
  canvas.clip_rect({200, 200, 300, 300});
  canvas.fill_rect({0, 0, 10, 10}, Paint{});
  canvas.draw_image(1, {0, 0, 1, 1}, {0, 0, 1, 1});
  canvas.restore();
  canvas.fill_rect({0, 0, 10, 10}, Paint{});
  const DisplayListRef list = canvas.finish();

  // Then
  EXPECT_EQ(list->op_count(), 1U);
  EXPECT_EQ(canvas.discarded_operations(), 0U);
}

TEST(CanvasTest, InvalidInputIsDropped) {
  // What is tested: Every drawing operation with an invalid argument: NaN
  // geometry, an invalid paint, a negative width, too few points, image
  // handle 0, alpha out of range, a glyph run without glyphs,
  // a missing child list, and a NaN translation.
  // Success criteria: Nothing is recorded, every case counts as discarded,
  // and the Canvas keeps working.
  // Why it matters: Specification 6.2 drops invalid operations
  // deterministically, independent of the backend; the list must stay what
  // DisplayList::deserialize() accepts.
  //
  // Given
  Canvas canvas({0, 0, 100, 100});
  const Paint bad = {.color = {2, 0, 0, 1}};
  const std::array<Point, 2> two = {{{0, 0}, {1, 1}}};
  const std::array<Point, 1> one = {{{0, 0}}};
  const std::array<std::uint32_t, 1> glyph = {1};

  // When
  canvas.fill_rect({0, 0, nan, 1}, Paint{});
  canvas.fill_rect({0, 0, 1, 1}, bad);
  canvas.fill_rrect(
      {.rect = {0, 0, 10, 10}, .radii = {.tl = nan, .tr = 0, .br = 0, .bl = 0}},
      Paint{});
  canvas.fill_ring({.rect = {0, 0, 10, 10}, .radii = {}},
                   {.rect = {1, 1, nan, 9}, .radii = {}}, Paint{});
  canvas.fill_ellipse({0, 0, 10, 10}, Paint{.stroke_width = -1});
  canvas.fill_convex_polygon(two, Paint{});
  canvas.stroke_rect({nan, 0, 1, 1}, Paint{});
  canvas.stroke_rrect({.rect = {0, 0, 10, 10}, .radii = {}}, bad);
  canvas.stroke_polyline(one, false, Paint{});
  canvas.stroke_arc({0, 0, 10, 10}, nan, 90, Paint{});
  canvas.draw_image(0, {0, 0, 1, 1}, {0, 0, 1, 1});
  canvas.draw_image(1, {0, 0, 1, 1}, {0, 0, 1, 1}, 1.5F);
  canvas.draw_glyph_run({.font = 1,
                         .size_px = 12,
                         .glyphs = {},
                         .positions = {},
                         .text = {},
                         .clusters = {}},
                        {0, 0}, Paint{});
  canvas.draw_glyph_run({.font = 1,
                         .size_px = 12,
                         .glyphs = glyph,
                         .positions = {},
                         .text = {},
                         .clusters = {}},
                        {0, 0}, Paint{});
  canvas.draw_list(nullptr, {0, 0});
  canvas.translate(nan, 0);
  canvas.fill_rect({0, 0, 1, 1}, Paint{});
  const DisplayListRef list = canvas.finish();

  // Then
  EXPECT_EQ(canvas.discarded_operations(), 16U);
  ASSERT_EQ(list->op_count(), 1U);
  EXPECT_EQ(operations(*list)[0].as<RectRecord>().rect, (Rect{0, 0, 1, 1}));
}

TEST(CanvasTest, EmptyRectanglesHaveNoEffect) {
  // What is tested: Fill and stroke operations on empty and inverted
  // rectangles with otherwise valid arguments; draw_lines() without lines.
  // Success criteria: Nothing is recorded, and nothing counts as discarded.
  // Why it matters: Specification 4.1: operations on an empty rectangle
  // have no effect. They are valid calls, not errors; no lines are empty
  // input as an empty Path is, not invalid input (API consistency analysis
  // 2026-12-16T15-02-14, finding 64).
  //
  // Given
  Canvas canvas({0, 0, 100, 100});

  // When
  canvas.fill_rect({5, 5, 5, 10}, Paint{});
  canvas.fill_rrect({.rect = {5, 5, 1, 1}, .radii = Radii::uniform(2)},
                    Paint{});
  canvas.fill_ellipse({0, 0, 0, 0}, Paint{});
  canvas.stroke_rect({3, 3, 3, 3}, Paint{});
  canvas.stroke_arc({0, 0, 10, 0}, 0, 90, Paint{});
  canvas.draw_image(1, {0, 0, 1, 1}, {4, 4, 4, 9});
  canvas.draw_lines({}, 1, Paint::Cap::butt);
  const DisplayListRef list = canvas.finish();

  // Then
  EXPECT_EQ(list->op_count(), 0U);
  EXPECT_EQ(canvas.discarded_operations(), 0U);
}

TEST(CanvasTest, GradientsAndRadiiAreRecordedReadyToDraw) {
  // What is tested: fill_rect() with a gradient under a translation, and
  // fill_rrect() with oversized radii.
  // Success criteria: The gradient points are translated like the
  // rectangle; the radii are recorded normalized.
  // Why it matters: Gradient points are given in Canvas coordinates before
  // translation (specification 8), the list holds absolute coordinates;
  // normalizing once means every backend draws the same radii.
  //
  // Given
  Canvas canvas({0, 0, 100, 100});
  const std::array<GradientStop, 2> stops = {
      {{.offset = 0, .color = red_color},
       {.offset = 1, .color = {0, 0, 1, 1}}}};
  const Paint gradient = {.gradient =
                              *LinearGradient::create({0, 0}, {0, 10}, stops)};

  // When
  canvas.translate(5, 7);
  canvas.fill_rect({0, 0, 10, 10}, gradient);
  canvas.fill_rrect({.rect = {0, 0, 40, 10}, .radii = Radii::uniform(20)},
                    Paint{});
  const DisplayListRef list = canvas.finish();

  // Then
  const std::vector<Op> ops = operations(*list);
  ASSERT_EQ(ops.size(), 2U);
  const Paint recorded = ops[0].as<RectRecord>().paint.to_paint();
  ASSERT_TRUE(recorded.gradient.has_value());
  // NOLINTBEGIN(bugprone-unchecked-optional-access): ASSERT_TRUE checked them
  // above
  EXPECT_EQ(recorded.gradient->p0, (Point{5, 7}));
  EXPECT_EQ(recorded.gradient->p1, (Point{5, 17}));
  // NOLINTEND(bugprone-unchecked-optional-access)
  EXPECT_EQ(ops[1].as<RRectRecord>().rrect.radii, Radii::uniform(5));
}

TEST(CanvasTest, GlyphRunsAreCopied) {
  // What is tested: draw_glyph_run() with text and clusters, a change of the
  // caller's arrays afterwards, and set_record_glyph_text(false).
  // Success criteria: The list keeps the glyphs as they were when drawn;
  // with text recording off, text and clusters are left out; the origin is
  // translated and the paint's color is used.
  // Why it matters: Specification 10 copies the spans, so the caller need
  // not keep them alive, and lets the Canvas drop the optional text.
  //
  // Given
  Canvas canvas({0, 0, 100, 100});
  std::array<std::uint32_t, 2> glyphs = {10, 20};
  const std::array<Point, 2> positions = {{{0, 0}, {6, 0}}};
  const std::array<std::uint32_t, 2> clusters = {0, 1};
  const GlyphRun run = {.font = 4,
                        .size_px = 11,
                        .glyphs = glyphs,
                        .positions = positions,
                        .text = "ab",
                        .clusters = clusters};

  // When
  canvas.translate(1, 2);
  canvas.draw_glyph_run(run, {10, 20}, Paint{.color = red_color});
  glyphs[0] = 99;
  canvas.set_record_glyph_text(false);
  canvas.draw_glyph_run(run, {10, 20}, Paint{.color = red_color});
  const DisplayListRef list = canvas.finish();

  // Then
  const std::vector<Op> ops = operations(*list);
  ASSERT_EQ(ops.size(), 2U);
  EXPECT_EQ(ops[0].glyphs()[0], 10U);
  EXPECT_EQ(ops[0].clusters().size(), 2U);
  EXPECT_EQ(ops[0].as<GlyphRunRecord>().origin, (Point{11, 22}));
  EXPECT_EQ(ops[0].as<GlyphRunRecord>().color, red_color);
  EXPECT_EQ(ops[1].glyphs()[0], 99U);
  EXPECT_TRUE(ops[1].text().empty());
  EXPECT_TRUE(ops[1].clusters().empty());
  EXPECT_EQ(list->fonts().size(), 1U);
}

TEST(CanvasTest, TextTurnsAroundItsPivot) {
  // What is tested: After translate(1, 2), a glyph run at (30, 20) drawn
  // with each quarter turn around (20, 20), a rectangle while turned; the
  // turn after save(), restore() and an invalid pivot.
  // Success criteria: The runs' origins turn around the translated pivot
  // (21, 22): upright (31, 22), clockwise (21, 32), half (11, 22),
  // counterclockwise (21, 12), each with its QuarterTurn in the flags.
  // The rectangle is not turned. restore() brings back the turn from
  // before save(); a pivot that is not finite is dropped and keeps the
  // turn; a run whose turned origin would be beyond float is dropped.
  // Why it matters: Haiku turned the labels of side tabs with
  // SetTransform(); NewGUI turns glyph runs alone (specification 16).
  //
  // Given
  Canvas canvas({0, 0, 100, 100});
  const std::array<std::uint32_t, 1> glyph = {7};
  const std::array<Point, 1> position = {Point{0, 0}};
  const GlyphRun run = {.font = 1,
                        .size_px = 12,
                        .glyphs = glyph,
                        .positions = position,
                        .text = {},
                        .clusters = {}};
  const auto draw = [&] {
    canvas.draw_glyph_run(run, {30, 20}, Paint{.color = red_color});
  };

  // When
  canvas.translate(1, 2);
  for (const QuarterTurn turn :
       {QuarterTurn::none, QuarterTurn::clockwise, QuarterTurn::half,
        QuarterTurn::counterclockwise}) {
    canvas.set_text_turn(turn, {20, 20});
    draw();
  }
  canvas.fill_rect({0, 0, 5, 5}, Paint{.color = red_color});
  canvas.save();
  canvas.set_text_turn(QuarterTurn::none, {0, 0});
  canvas.restore();
  draw();
  canvas.set_text_turn(QuarterTurn::half,
                       {std::numeric_limits<float>::infinity(), 0});
  draw();
  canvas.set_text_turn(QuarterTurn::clockwise, {-3e38F, 0});
  canvas.draw_glyph_run(run, {3e38F, 0}, Paint{.color = red_color});
  const DisplayListRef list = canvas.finish();

  // Then
  const std::vector<Op> ops = operations(*list);
  ASSERT_EQ(ops.size(), 7U);
  const std::array<Point, 4> origins = {Point{31, 22}, Point{21, 32},
                                        Point{11, 22}, Point{21, 12}};
  for (std::size_t i = 0; i < 4; i++) {
    EXPECT_EQ(ops[i].as<GlyphRunRecord>().origin, origins.at(i)) << i;
    EXPECT_EQ(ops[i].turn(), static_cast<QuarterTurn>(i)) << i;
    EXPECT_EQ(ops[i].flags(), i);
  }
  EXPECT_EQ(ops[4].as<RectRecord>().rect, (Rect{1, 2, 6, 7}));
  EXPECT_EQ(ops[4].flags(), 0U);
  EXPECT_EQ(ops[5].turn(), QuarterTurn::counterclockwise);
  EXPECT_EQ(ops[5].as<GlyphRunRecord>().origin, (Point{21, 12}));
  EXPECT_EQ(ops[6].turn(), QuarterTurn::counterclockwise);
}

TEST(CanvasTest, NestedListsAndFinish) {
  // What is tested: draw_list() of a finished child list under a
  // translation, finish() with an open save(), and the Canvas after
  // finish().
  // Success criteria: The child is referenced with the translated offset;
  // finish() succeeds despite the open save(); afterwards nothing is
  // recorded and a second finish() returns nullptr.
  // Why it matters: Windows compose the lists of their views with draw_list
  // (specification 11.4); finish() closes open Saves implicitly (6.1).
  //
  // Given
  Canvas child_canvas({0, 0, 10, 10});
  child_canvas.fill_rect({0, 0, 10, 10}, Paint{});
  const DisplayListRef child = child_canvas.finish();
  Canvas canvas({0, 0, 100, 100});

  // When
  canvas.save();
  canvas.translate(30, 40);
  canvas.draw_list(child, {5, 5});
  const DisplayListRef list = canvas.finish();
  canvas.fill_rect({0, 0, 1, 1}, Paint{});

  // Then
  ASSERT_NE(list, nullptr);
  ASSERT_EQ(list->children().size(), 1U);
  EXPECT_EQ(list->children()[0], child);
  EXPECT_EQ(operations(*list)[0].as<ListRecord>().offset, (Point{35, 45}));
  EXPECT_EQ(canvas.finish(), nullptr);
  EXPECT_EQ(list->op_count(), 1U);
}

TEST(CanvasTest, ListsNestNoDeeperThanTheLimit) {
  // What is tested: Lists nested in each other with draw_list()
  // DisplayList::max_depth levels deep, the innermost filling a rectangle;
  // the deepest list serialized and read back; and a Canvas asked to nest
  // it one level deeper.
  // Success criteria: No draw_list() up to the limit is dropped, and the
  // deepest list is read back to the same bytes. The draw_list() beyond
  // the limit is dropped and counted as one discarded operation; its
  // Canvas records nothing for it.
  // Why it matters: Whatever walks a list recurses per level (backends,
  // dumps, exports, deserialize()). The limit is one number for all of
  // them, and the Canvas is the one place that refuses what would exceed
  // it: everything it records can be drawn, written and read back, and
  // what it cannot record shows in discarded_operations() instead of
  // disappearing in a backend.
  //
  // Given
  Canvas leaf({0, 0, 4, 4});
  leaf.fill_rect({0, 0, 4, 4}, Paint{.color = red_color});
  DisplayListRef deepest = leaf.finish();
  std::uint32_t dropped = 0;
  for (int level = 0; level < DisplayList::max_depth; level++) {
    Canvas canvas({0, 0, 4, 4});
    canvas.draw_list(deepest, {0, 0});
    dropped += canvas.discarded_operations();
    deepest = canvas.finish();
  }

  // When
  const std::vector<std::byte> bytes = deepest->serialize();
  const auto restored = DisplayList::deserialize(bytes);
  Canvas beyond({0, 0, 4, 4});
  beyond.draw_list(deepest, {0, 0});
  const std::uint32_t dropped_beyond = beyond.discarded_operations();
  const DisplayListRef too_deep = beyond.finish();

  // Then
  EXPECT_EQ(dropped, 0U);
  EXPECT_EQ(deepest->op_count(), 1U);
  ASSERT_TRUE(restored.has_value()) << restored.error().message;
  EXPECT_EQ((*restored)->serialize(), bytes);
  EXPECT_EQ(dropped_beyond, 1U);
  ASSERT_NE(too_deep, nullptr);
  EXPECT_EQ(too_deep->op_count(), 0U);
  EXPECT_TRUE(too_deep->children().empty());
}

TEST(CanvasTest, RecordedListsDeserialize) {
  // What is tested: A list recorded with one operation of every kind,
  // serialized and deserialized.
  // Success criteria: deserialize() accepts it and gives the same bytes
  // back.
  // Why it matters: The Canvas and DisplayList::deserialize() must agree on
  // what is valid; the fuzz target Canvas checks the same for arbitrary
  // calls.
  //
  // Given
  Canvas canvas({0, 0, 100, 100});
  const std::array<Point, 3> triangle = {{{0, 0}, {10, 0}, {5, 8}}};
  const std::array<Line, 1> lines = {
      {{.p0 = {0, 0}, .p1 = {10, 0}, .color = red_color}}};
  const std::array<std::uint32_t, 1> glyph = {1};
  const std::array<Point, 1> position = {{{0, 0}}};
  Canvas child_canvas({0, 0, 5, 5});
  const DisplayListRef child = child_canvas.finish();

  // When
  canvas.fill_rect({0, 0, 10, 10}, Paint{});
  canvas.fill_rrect({.rect = {0, 0, 10, 10}, .radii = Radii::uniform(3)},
                    Paint{});
  canvas.fill_ring({.rect = {0, 0, 10, 10}, .radii = {}},
                   {.rect = {1, 1, 9, 9}, .radii = {}}, Paint{});
  canvas.fill_ellipse({0, 0, 10, 10}, Paint{});
  canvas.fill_convex_polygon(triangle, Paint{});
  canvas.stroke_rect({0, 0, 10, 10}, Paint{});
  canvas.stroke_rrect({.rect = {0, 0, 10, 10}, .radii = Radii::uniform(3)},
                      Paint{});
  canvas.stroke_polyline(triangle, false, Paint{});
  canvas.stroke_arc({0, 0, 10, 10}, 0, 180, Paint{});
  canvas.draw_lines(lines, 1, Paint::Cap::butt);
  canvas.draw_image(3, {0, 0, 4, 4}, {0, 0, 8, 8}, 0.25F);
  canvas.draw_glyph_run({.font = 1,
                         .size_px = 12,
                         .glyphs = glyph,
                         .positions = position,
                         .text = {},
                         .clusters = {}},
                        {0, 0}, Paint{});
  canvas.draw_list(child, {0, 0});
  const std::vector<std::byte> bytes = canvas.finish()->serialize();

  // Then
  const auto restored = DisplayList::deserialize(bytes);
  ASSERT_TRUE(restored.has_value()) << restored.error().message;
  EXPECT_EQ((*restored)->op_count(), 13U);
  EXPECT_EQ((*restored)->serialize(), bytes);
}

TEST(CanvasTest, RestoreWithoutSaveIsAProgrammingError) {
  // What is tested: restore() without a matching save().
  // Success criteria: Debug builds stop with an assertion; release builds
  // ignore the call and keep recording.
  // Why it matters: Specification 6.1 treats it as a programming error;
  // release builds must still not corrupt the state stack.
  //
  // Given
  Canvas canvas({0, 0, 10, 10});

  // When / Then
  EXPECT_DEBUG_DEATH(canvas.restore(), "without a matching save");
  canvas.fill_rect({0, 0, 1, 1}, Paint{});
  EXPECT_EQ(canvas.finish()->op_count(), 1U);
}

TEST(CanvasTest, EveryArgumentIsChecked) {
  // What is tested: Each drawing operation once for each of its arguments
  // made invalid on its own: every edge and radius of the rounded
  // rectangles, each rectangle, angle, point, line end, color, width,
  // image rectangle, glyph position, size, false bold width and cluster
  // list, the turned origin of a glyph run and the offset of a child.
  // Success criteria: Each call is dropped and counted as discarded; a
  // valid call of each kind after them is recorded.
  // Why it matters: Specification 6.2 drops any operation with one invalid
  // argument; checking only some of them would let a list through that
  // DisplayList::deserialize() rejects.
  //
  // Given
  Canvas canvas({0, 0, 100, 100});
  const Paint bad = {.color = {0, 0, 0, -1}};
  const RRect good_rrect = {.rect = {0, 0, 10, 10}, .radii = Radii::uniform(2)};
  const std::array<std::uint32_t, 2> glyphs = {1, 2};
  const std::array<Point, 2> positions = {{{0, 0}, {5, 0}}};
  const std::array<Point, 2> nan_position = {{{0, 0}, {nan, 0}}};
  const std::array<std::uint32_t, 2> ascending = {0, 1};
  const std::array<std::uint32_t, 2> descending = {1, 0};
  const std::array<std::uint32_t, 3> unordered = {0, 2, 1};
  const std::array<std::uint32_t, 2> past_the_text = {0, 5};
  const std::array<std::uint32_t, 1> one_cluster = {0};
  const auto run = [&](float size, std::span<const Point> where,
                       std::span<const std::uint32_t> clusters,
                       std::string_view text, float bold) {
    return GlyphRun{.font = 1,
                    .size_px = size,
                    .glyphs = std::span(glyphs).first(where.size()),
                    .positions = where,
                    .text = text,
                    .clusters = clusters,
                    .false_bold_width = bold};
  };
  const std::array<Point, 3> three_glyph_positions = {{{0, 0}, {5, 0}, {9, 0}}};
  const std::array<std::uint32_t, 3> three_glyphs = {1, 2, 3};
  Path nan_path;
  nan_path.move_to({0, 0});
  nan_path.line_to({nan, 5});
  Path path;
  path.move_to({0, 0});
  path.line_to({10, 0});
  path.line_to({5, 5});
  const std::array<Point, 3> nan_triangle = {{{0, 0}, {10, nan}, {5, 8}}};
  const std::array<Point, 3> triangle = {{{0, 0}, {10, 0}, {5, 8}}};
  const auto line = [](Point p0, Point p1, Color color) {
    return std::array<Line, 1>{{{.p0 = p0, .p1 = p1, .color = color}}};
  };
  const auto lines = line({0, 0}, {1, 1}, red_color);
  const auto nan_start = line({nan, 0}, {1, 1}, red_color);
  const auto nan_end = line({0, 0}, {1, nan}, red_color);
  const auto bad_color = line({0, 0}, {1, 1}, {0, 0, 3, 1});
  Canvas child_canvas({0, 0, 1, 1});
  const DisplayListRef child = child_canvas.finish();

  // When
  std::uint32_t dropped = 0;
  const auto expect_dropped = [&canvas, &dropped](const char* what) {
    dropped++;
    EXPECT_EQ(canvas.discarded_operations(), dropped) << what;
    dropped = canvas.discarded_operations();
  };
  for (int field = 0; field < 8; field++) {
    RRect shape = good_rrect;
    std::array<float*, 8> fields = {
        &shape.rect.x0,  &shape.rect.y0,  &shape.rect.x1,  &shape.rect.y1,
        &shape.radii.tl, &shape.radii.tr, &shape.radii.br, &shape.radii.bl};
    *fields.at(static_cast<std::size_t>(field)) = nan;
    canvas.fill_rrect(shape, Paint{});
    expect_dropped("FillRRect");
  }
  canvas.fill_rrect(good_rrect, bad);
  expect_dropped("FillRRect paint");
  canvas.stroke_rrect({.rect = {0, nan, 10, 10}, .radii = {}}, Paint{});
  expect_dropped("StrokeRRect");
  canvas.fill_ring({.rect = {nan, 0, 10, 10}, .radii = {}}, good_rrect,
                   Paint{});
  expect_dropped("FillRing outer");
  canvas.fill_ring(good_rrect, good_rrect, bad);
  expect_dropped("FillRing paint");
  canvas.fill_ellipse({0, nan, 10, 10}, Paint{});
  expect_dropped("FillEllipse");
  canvas.stroke_rect({0, 0, 1, 1}, bad);
  expect_dropped("StrokeRect paint");
  canvas.fill_convex_polygon(nan_triangle, Paint{});
  expect_dropped("FillConvexPolygon point");
  canvas.fill_convex_polygon(triangle, bad);
  expect_dropped("FillConvexPolygon paint");
  canvas.stroke_polyline(nan_triangle, true, Paint{});
  expect_dropped("StrokePolyline point");
  canvas.stroke_polyline(triangle, true, bad);
  expect_dropped("StrokePolyline paint");
  canvas.fill_path(nan_path, Paint{});
  expect_dropped("FillPath point");
  canvas.fill_path(path, bad);
  expect_dropped("FillPath paint");
  canvas.stroke_path(nan_path, Paint{});
  expect_dropped("StrokePath point");
  canvas.stroke_path(path, bad);
  expect_dropped("StrokePath paint");
  canvas.stroke_arc({0, 0, nan, 10}, 0, 90, Paint{});
  expect_dropped("StrokeArc oval");
  canvas.stroke_arc({0, 0, 10, 10}, 0, nan, Paint{});
  expect_dropped("StrokeArc sweep");
  canvas.stroke_arc({0, 0, 10, 10}, 0, 90, bad);
  expect_dropped("StrokeArc paint");
  canvas.draw_lines(lines, nan, Paint::Cap::butt);
  expect_dropped("DrawLines width");
  canvas.draw_lines(lines, -1, Paint::Cap::butt);
  expect_dropped("DrawLines negative width");
  canvas.draw_lines(nan_start, 1, Paint::Cap::butt);
  expect_dropped("DrawLines start");
  canvas.draw_lines(nan_end, 1, Paint::Cap::butt);
  expect_dropped("DrawLines end");
  canvas.draw_lines(bad_color, 1, Paint::Cap::butt);
  expect_dropped("DrawLines color");
  canvas.draw_image(1, {nan, 0, 1, 1}, {0, 0, 1, 1});
  expect_dropped("DrawImage source");
  canvas.draw_image(1, {0, 0, 1, 1}, {0, 0, nan, 1});
  expect_dropped("DrawImage destination");
  canvas.draw_image(1, {0, 0, 1, 1}, {0, 0, 1, 1}, -0.5F);
  expect_dropped("DrawImage alpha");
  canvas.draw_glyph_run(run(12, positions, {}, {}, 0), {nan, 0}, Paint{});
  expect_dropped("DrawGlyphRun origin");
  canvas.draw_glyph_run(run(12, positions, {}, {}, 0), {0, 0}, bad);
  expect_dropped("DrawGlyphRun color");
  canvas.draw_glyph_run(run(nan, positions, {}, {}, 0), {0, 0}, Paint{});
  expect_dropped("DrawGlyphRun size");
  canvas.draw_glyph_run(run(0, positions, {}, {}, 0), {0, 0}, Paint{});
  expect_dropped("DrawGlyphRun zero size");
  canvas.draw_glyph_run(run(12, nan_position, {}, {}, 0), {0, 0}, Paint{});
  expect_dropped("DrawGlyphRun position");
  canvas.draw_glyph_run(run(12, positions, {}, {}, nan), {0, 0}, Paint{});
  expect_dropped("DrawGlyphRun bold");
  canvas.draw_glyph_run(run(12, positions, {}, {}, -1), {0, 0}, Paint{});
  expect_dropped("DrawGlyphRun negative bold");
  canvas.draw_glyph_run(run(12, positions, one_cluster, "ab", 0), {0, 0},
                        Paint{});
  expect_dropped("DrawGlyphRun cluster count");
  canvas.draw_glyph_run(run(12, positions, ascending, {}, 0), {0, 0}, Paint{});
  expect_dropped("DrawGlyphRun clusters without text");
  canvas.draw_glyph_run({.font = 1,
                         .size_px = 12,
                         .glyphs = three_glyphs,
                         .positions = three_glyph_positions,
                         .text = "abc",
                         .clusters = unordered},
                        {0, 0}, Paint{});
  expect_dropped("DrawGlyphRun unordered clusters");
  canvas.draw_glyph_run(run(12, positions, past_the_text, "ab", 0), {0, 0},
                        Paint{});
  expect_dropped("DrawGlyphRun cluster past the text");
  canvas.draw_list(child, {0, nan});
  expect_dropped("DrawList offset");

  canvas.fill_rrect(good_rrect, Paint{});
  canvas.fill_ring(good_rrect, {.rect = {2, 2, 8, 8}, .radii = {}}, Paint{});
  canvas.fill_path(path, Paint{});
  canvas.stroke_path(path, Paint{});
  canvas.draw_glyph_run(run(12, positions, ascending, "ab", 0), {0, 0},
                        Paint{});
  canvas.draw_glyph_run(run(12, positions, descending, "ab", 0), {0, 0},
                        Paint{});
  const DisplayListRef list = canvas.finish();

  // Then
  ASSERT_NE(list, nullptr);
  EXPECT_EQ(list->op_count(), 6U);
}

TEST(CanvasTest, ClipsAndStateAreCheckedToo) {
  // What is tested: clip_rect(), clip_rrect() and clip_out_rect() with a
  // NaN edge or radius, clip_rrect() of an empty rectangle, a path without
  // segments, a non-convex polygon, a Canvas made with bounds that are not
  // finite, and every state and drawing call after finish().
  // Success criteria: The invalid clips are dropped and counted, the clip
  // stays as it was; the empty rounded clip empties the clip without
  // adding a shape, so nothing is drawn under it; the empty path records
  // nothing; the non-convex polygon is recorded (convexity is the
  // caller's promise, checked only by a warning in debug builds); the
  // Canvas with bad bounds records a list of bounds [0 0 0 0]; after
  // finish() nothing is recorded or counted.
  // Why it matters: A clip that is not finite would make every following
  // operation unusable, and calls after finish() must be harmless
  // (specification 6.1 and 6.2).
  //
  // Given
  Canvas canvas({0, 0, 100, 100});
  const std::array<Point, 4> dart = {{{0, 0}, {10, 0}, {2, 2}, {0, 10}}};
  const Path empty_path;
  Canvas unbounded({0, 0, nan, 10});

  // When
  canvas.clip_rect({0, nan, 50, 50});
  canvas.clip_rrect({.rect = {0, 0, 50, 50},
                     .radii = {.tl = 0, .tr = nan, .br = 0, .bl = 0}});
  canvas.clip_out_rect({nan, 0, 50, 50});
  const std::uint32_t dropped_clips = canvas.discarded_operations();
  canvas.fill_path(empty_path, Paint{});
  canvas.fill_convex_polygon(dart, Paint{});
  canvas.save();
  canvas.clip_rrect({.rect = {5, 5, 5, 5}, .radii = Radii::uniform(1)});
  canvas.fill_rect({0, 0, 10, 10}, Paint{});
  canvas.restore();
  const DisplayListRef list = canvas.finish();
  const std::uint32_t dropped = canvas.discarded_operations();
  canvas.save();
  canvas.set_text_turn(QuarterTurn::half, {0, 0});
  canvas.clip_rect({0, 0, 1, 1});
  canvas.clip_rrect({.rect = {0, 0, 1, 1}, .radii = {}});
  canvas.clip_out_rect({0, 0, 1, 1});
  canvas.fill_convex_polygon(dart, Paint{});
  canvas.fill_path(empty_path, Paint{});
  canvas.stroke_path(empty_path, Paint{});
  canvas.stroke_polyline(dart, false, Paint{});
  canvas.draw_lines({}, 1, Paint::Cap::butt);
  canvas.translate(nan, 0);
  const DisplayListRef unbounded_list = unbounded.finish();

  // Then
  EXPECT_EQ(dropped_clips, 3U);
  ASSERT_NE(list, nullptr);
  const std::vector<Op> ops = operations(*list);
  ASSERT_EQ(ops.size(), 1U);
  EXPECT_EQ(ops[0].code(), OpCode::fill_convex_polygon);
  EXPECT_EQ(clip_of(*list, ops[0]),
            (std::vector<IntRect>{{.x0 = 0, .y0 = 0, .x1 = 100, .y1 = 100}}));
  EXPECT_TRUE(list->clip_shapes(ops[0].clip_index()).empty());
  EXPECT_EQ(canvas.discarded_operations(), dropped);
  EXPECT_EQ(dropped, 3U);
  EXPECT_EQ(canvas.finish(), nullptr);
  ASSERT_NE(unbounded_list, nullptr);
  EXPECT_EQ(unbounded_list->bounds(), (Rect{0, 0, 0, 0}));
}

}  // namespace
