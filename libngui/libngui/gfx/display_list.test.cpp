/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/display_list.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/private/display_list_builder.hpp>
#include <libngui/gfx/region.hpp>
#include <libngui/gfx/rrect.hpp>

namespace {

using namespace ngui::gfx;

constexpr Color red = {1, 0, 0, 1};
constexpr Color blue = {0, 0, 1, 1};

Region full_clip() {
  return Region(IntRect{.x0 = 0, .y0 = 0, .x1 = 100, .y1 = 100});
}

std::vector<OpCode> codes_of(const DisplayList& list) {
  std::vector<OpCode> codes;
  for (const Op& op : list.ops()) {
    codes.push_back(op.code());
  }
  return codes;
}

// A list with one operation of every kind, a gradient, two clips and a
// nested list, for the round-trip and rejection tests.
DisplayListRef every_operation() {
  details::DisplayListBuilder child_builder({0, 0, 10, 10});
  const std::uint32_t child_clip = child_builder.add_clip(
      Region(IntRect{.x0 = 0, .y0 = 0, .x1 = 10, .y1 = 10}));
  child_builder.fill_rect(child_clip, {1, 1, 9, 9}, Paint{.color = blue});
  const DisplayListRef child = child_builder.finish();

  const std::array<GradientStop, 2> stops = {
      {{.offset = 0, .color = red}, {.offset = 1, .color = blue}}};
  const Paint gradient = {.gradient =
                              *LinearGradient::create({0, 0}, {0, 10}, stops)};
  const std::array<Point, 3> triangle = {{{0, 0}, {10, 0}, {5, 8}}};
  const std::array<Line, 2> lines = {
      {{.p0 = {0, 0}, .p1 = {10, 0}, .color = red},
       {.p0 = {0, 5}, .p1 = {10, 5}, .color = blue}}};
  const std::array<std::uint32_t, 2> glyphs = {36, 72};
  const std::array<Point, 2> positions = {{{0, 0}, {7, 0}}};
  const std::array<std::uint32_t, 2> clusters = {0, 1};

  details::DisplayListBuilder builder({0, 0, 100, 100});
  const std::uint32_t full = builder.add_clip(full_clip());
  Region holed = full_clip();
  holed.exclude(IntRect{.x0 = 40, .y0 = 40, .x1 = 60, .y1 = 60});
  const std::uint32_t hole = builder.add_clip(holed);

  builder.fill_rect(full, {0, 0, 50, 50}, gradient);
  builder.fill_rrect(full, {.rect = {0, 0, 30, 20}, .radii = Radii::uniform(4)},
                     Paint{.color = red});
  builder.fill_ring(full, {.rect = {0, 0, 30, 20}, .radii = Radii::uniform(4)},
                    {.rect = {1, 1, 29, 19}, .radii = Radii::uniform(3)},
                    Paint{});
  builder.fill_ellipse(hole, {10, 10, 90, 90}, Paint{.antialias = false});
  builder.fill_convex_polygon(hole, triangle, Paint{});
  builder.stroke_rect(hole, {5, 5, 95, 95}, Paint{.stroke_width = 2});
  builder.stroke_rrect(
      full, {.rect = {0, 0, 30, 20}, .radii = Radii::uniform(4)}, Paint{});
  builder.stroke_polyline(
      full, triangle, true,
      Paint{.cap = Paint::Cap::round, .join = Paint::Join::bevel});
  builder.stroke_arc(full, {0, 0, 20, 20}, 0, 270, Paint{});
  builder.draw_lines(full, lines, 1, Paint::Cap::square);
  builder.draw_image(full, 7, {0, 0, 16, 16}, {20, 20, 36, 36}, 0.5F);
  builder.draw_glyph_run(full,
                         {.font = 3,
                          .size_px = 12,
                          .glyphs = glyphs,
                          .positions = positions,
                          .text = u8"Hi",
                          .clusters = clusters},
                         {10, 50}, red);
  builder.draw_list(hole, child, {50, 50});
  return builder.finish();
}

std::vector<std::byte> every_operation_bytes() {
  return every_operation()->serialize();
}

TEST(DisplayListTest, RecordsOperationsInOrder) {
  // What is tested: Recording one operation of every kind and reading them
  // back with the iterator and the typed accessors.
  // Success criteria: The opcodes come in recording order; records, points,
  // lines and glyph data are exactly what was recorded, including the
  // gradient of the paint.
  // Why it matters: Backends render by iterating the list (specification
  // 11.2); every operation must arrive with its exact arguments.
  //
  // When
  const DisplayListRef list = every_operation();

  // Then
  EXPECT_EQ(list->op_count(), 13U);
  EXPECT_EQ(list->bounds(), (Rect{0, 0, 100, 100}));
  EXPECT_EQ(
      codes_of(*list),
      (std::vector<OpCode>{
          OpCode::fill_rect, OpCode::fill_rrect, OpCode::fill_ring,
          OpCode::fill_ellipse, OpCode::fill_convex_polygon,
          OpCode::stroke_rect, OpCode::stroke_rrect, OpCode::stroke_polyline,
          OpCode::stroke_arc, OpCode::draw_lines, OpCode::draw_image,
          OpCode::draw_glyph_run, OpCode::draw_list}));

  for (const Op& op : list->ops()) {
    switch (op.code()) {
      case OpCode::fill_rect: {
        const Paint paint = op.as<RectRecord>().paint.to_paint();
        ASSERT_TRUE(paint.gradient.has_value());
        // NOLINTNEXTLINE(bugprone-unchecked-optional-access): asserted above
        EXPECT_EQ(paint.gradient->used_stops()[1].color, blue);
        EXPECT_EQ(op.as<RectRecord>().rect, (Rect{0, 0, 50, 50}));
        break;
      }
      case OpCode::fill_convex_polygon:
        EXPECT_EQ(op.points().size(), 3U);
        EXPECT_EQ(op.points()[2], (Point{5, 8}));
        EXPECT_EQ(op.clip_index(), 1U);
        break;
      case OpCode::stroke_polyline:
        EXPECT_EQ(op.as<PointsRecord>().closed, 1U);
        EXPECT_EQ(op.as<PointsRecord>().paint.to_paint().join,
                  Paint::Join::bevel);
        break;
      case OpCode::draw_lines:
        ASSERT_EQ(op.lines().size(), 2U);
        EXPECT_EQ(op.lines()[1].color, blue);
        EXPECT_EQ(op.as<LinesRecord>().cap, std::uint8_t(Paint::Cap::square));
        break;
      case OpCode::draw_glyph_run:
        EXPECT_EQ(op.glyphs()[1], 72U);
        EXPECT_EQ(op.positions()[1], (Point{7, 0}));
        EXPECT_EQ(op.clusters()[1], 1U);
        // Compared as bool: vcpkg builds GoogleTest in an older
        // language mode, without a printer for char8_t strings.
        EXPECT_TRUE(op.text() == u8"Hi");
        EXPECT_EQ(op.as<GlyphRunRecord>().origin, (Point{10, 50}));
        break;
      case OpCode::draw_list:
        EXPECT_EQ(op.as<ListRecord>().child, 0U);
        EXPECT_EQ(op.as<ListRecord>().offset, (Point{50, 50}));
        break;
      default:
        EXPECT_EQ(op.flags(), 0U);
        break;
    }
  }
}

TEST(DisplayListTest, SharesClipsAndResources) {
  // What is tested: add_clip() with the same region twice in a row and with
  // a different one, and the resource lists for repeated images, fonts and
  // child lists.
  // Success criteria: Consecutive equal clips share one entry; images,
  // fonts and children are listed once each, in order of first use.
  // Why it matters: Specification 11.2 requires the shared clip entries;
  // the resource lists drive the reference counting of images and lists.
  //
  // Given
  details::DisplayListBuilder child_builder({0, 0, 1, 1});
  const DisplayListRef child = child_builder.finish();
  const std::array<std::uint32_t, 1> glyph = {1};
  const std::array<Point, 1> position = {{{0, 0}}};
  details::DisplayListBuilder builder({0, 0, 100, 100});

  // When
  const std::uint32_t a = builder.add_clip(full_clip());
  const std::uint32_t b = builder.add_clip(full_clip());
  const std::uint32_t c =
      builder.add_clip(Region(IntRect{.x0 = 0, .y0 = 0, .x1 = 50, .y1 = 50}));
  builder.draw_image(a, 9, {0, 0, 1, 1}, {0, 0, 1, 1}, 1);
  builder.draw_image(a, 4, {0, 0, 1, 1}, {0, 0, 1, 1}, 1);
  builder.draw_image(a, 9, {0, 0, 1, 1}, {0, 0, 1, 1}, 1);
  builder.draw_glyph_run(a,
                         {.font = 5,
                          .size_px = 10,
                          .glyphs = glyph,
                          .positions = position,
                          .text = {},
                          .clusters = {}},
                         {0, 0}, red);
  builder.draw_glyph_run(a,
                         {.font = 5,
                          .size_px = 10,
                          .glyphs = glyph,
                          .positions = position,
                          .text = {},
                          .clusters = {}},
                         {0, 0}, red);
  builder.draw_list(a, child, {0, 0});
  builder.draw_list(c, child, {1, 1});
  const DisplayListRef list = builder.finish();

  // Then
  EXPECT_EQ(a, b);
  EXPECT_NE(a, c);
  EXPECT_EQ(list->clip_count(), 2U);
  EXPECT_EQ(list->clip(c).size(), 1U);
  EXPECT_TRUE(list->clip(99).empty());
  EXPECT_EQ(
      std::vector<ImageHandle>(list->images().begin(), list->images().end()),
      (std::vector<ImageHandle>{9, 4}));
  EXPECT_EQ(list->fonts().size(), 1U);
  EXPECT_EQ(list->children().size(), 1U);
}

TEST(DisplayListTest, SerializationRoundTrips) {
  // What is tested: serialize() and deserialize() of a list with every
  // operation, two clips and a nested list.
  // Success criteria: Deserializing succeeds, serializing the result gives
  // the same bytes, and the operations and the child list are intact.
  // Why it matters: The binary form is used for remote rendering and test
  // snapshots (specification 11.3); it must be lossless and canonical.
  //
  // Given
  const std::vector<std::byte> bytes = every_operation_bytes();

  // When
  const auto restored = DisplayList::deserialize(bytes);

  // Then
  ASSERT_TRUE(restored.has_value()) << restored.error().message;
  EXPECT_EQ((*restored)->serialize(), bytes);
  EXPECT_EQ(codes_of(**restored), codes_of(*every_operation()));
  ASSERT_EQ((*restored)->children().size(), 1U);
  EXPECT_EQ((*restored)->children()[0]->op_count(), 1U);
  EXPECT_EQ((*restored)->clip(1).size(), 4U);
}

TEST(DisplayListTest, DeserializeRejectsDamagedInput) {
  // What is tested: deserialize() with every truncation of a valid list, a
  // trailing byte, and with single fields made invalid: magic, version, a
  // NaN coordinate, a clip index, an image list.
  // Success criteria: Every case fails with ErrorCode::bad_data.
  // Why it matters: A serialized list may come from outside (remote
  // rendering); damaged input must be rejected before a backend sees it.
  //
  // Given
  const std::vector<std::byte> bytes = every_operation_bytes();
  const auto rejected = [](std::vector<std::byte> data) {
    const auto result = DisplayList::deserialize(data);
    return !result.has_value() &&
           result.error().code == ngui::ErrorCode::bad_data;
  };
  const auto patched = [&bytes](std::size_t offset, auto value) {
    std::vector<std::byte> copy = bytes;
    std::memcpy(copy.data() + offset, &value, sizeof(value));
    return copy;
  };
  // The first operation starts behind the header (48 bytes) and the two
  // clips (4 + 16 and 4 + 4 * 16 bytes of rectangles, each with 4 bytes of
  // rounded rectangles, none); its record behind its header.
  const std::size_t first_op = 48 + 24 + 72;
  const std::size_t first_rect = first_op + op_header_size;

  // When / Then
  for (std::size_t length = 0; length < bytes.size(); length++) {
    EXPECT_TRUE(
        rejected({bytes.begin(), bytes.begin() + std::ptrdiff_t(length)}))
        << "length " << length;
  }
  std::vector<std::byte> longer = bytes;
  longer.push_back(std::byte{0});
  EXPECT_TRUE(rejected(longer));
  EXPECT_TRUE(rejected(patched(0, std::uint32_t{0x12345678})));
  EXPECT_TRUE(rejected(patched(4, std::uint16_t{1})));
  EXPECT_TRUE(rejected(patched(4, std::uint16_t{3})));
  EXPECT_TRUE(
      rejected(patched(first_rect, std::numeric_limits<float>::quiet_NaN())));
  EXPECT_TRUE(rejected(patched(first_op + 8, std::uint32_t{2})));
  EXPECT_TRUE(rejected(patched(36, std::uint32_t{0})));
  EXPECT_EQ(patched(first_op, std::uint16_t{1}), bytes);
}

TEST(DisplayListTest, UnknownOpcodesAreKept) {
  // What is tested: A serialized list with an operation whose opcode this
  // version does not know.
  // Success criteria: deserialize() accepts it, the iterator yields it with
  // its payload, and serialize() writes it back unchanged.
  // Why it matters: Specification 11.2 requires skipping unknown opcodes
  // (for instance from the extended profile) by their size, not rejecting
  // the list.
  //
  // Given
  details::DisplayListBuilder builder({0, 0, 10, 10});
  const std::uint32_t clip =
      builder.add_clip(Region(IntRect{.x0 = 0, .y0 = 0, .x1 = 10, .y1 = 10}));
  builder.stroke_arc(clip, {0, 0, 10, 10}, 0, 90, Paint{});
  std::vector<std::byte> bytes = builder.finish()->serialize();
  // The stroke_arc operation starts behind the header and the clip (its
  // rectangle and no rounded rectangles).
  const std::uint16_t unknown = 999;
  std::memcpy(bytes.data() + 48 + 24, &unknown, sizeof(unknown));

  // When
  const auto list = DisplayList::deserialize(bytes);

  // Then
  ASSERT_TRUE(list.has_value()) << list.error().message;
  const Op op = *(*list)->ops().begin();
  EXPECT_EQ(static_cast<std::uint16_t>(op.code()), 999U);
  EXPECT_EQ(op.payload().size(), sizeof(ArcRecord));
  EXPECT_EQ((*list)->serialize(), bytes);
}

TEST(DisplayListTest, GlyphRunsKeepTheirTurnAndBold) {
  // What is tested: Glyph runs recorded turned by half a turn with a false
  // bold width of 1.53 pixels, of 2000 pixels and of none; serialized and
  // read back.
  // Success criteria: The turn survives in the flags' two low bits and
  // the width in the others in 1/16 pixels: 1.5 (1.53 rounded), the
  // largest 1023.9375 for 2000, 0 for none; the bytes are written back
  // unchanged.
  // Why it matters: The turn and the false bold width of a glyph run
  // (specification 16) live in the flags of its operation; they must
  // survive the binary form (remote rendering, files).
  //
  // Given
  details::DisplayListBuilder builder({0, 0, 10, 10});
  const std::uint32_t clip =
      builder.add_clip(Region(IntRect{.x0 = 0, .y0 = 0, .x1 = 10, .y1 = 10}));
  const std::array<std::uint32_t, 1> glyph = {3};
  const std::array<Point, 1> position = {Point{0, 0}};
  for (const float bold : {1.53F, 2000.0F, 0.0F}) {
    builder.draw_glyph_run(clip,
                           {.font = 1,
                            .size_px = 10,
                            .glyphs = glyph,
                            .positions = position,
                            .text = {},
                            .clusters = {},
                            .false_bold_width = bold},
                           {5, 5}, red, QuarterTurn::half);
  }
  const std::vector<std::byte> bytes = builder.finish()->serialize();

  // When
  const auto list = DisplayList::deserialize(bytes);

  // Then
  ASSERT_TRUE(list.has_value()) << list.error().message;
  std::vector<Op> ops;
  for (const Op op : (*list)->ops()) {
    ops.push_back(op);
  }
  ASSERT_EQ(ops.size(), 3U);
  for (const Op& op : ops) {
    EXPECT_EQ(op.turn(), QuarterTurn::half);
  }
  EXPECT_EQ(ops[0].false_bold_width(), 1.5F);
  EXPECT_EQ(ops[1].false_bold_width(), 1023.9375F);
  EXPECT_EQ(ops[2].false_bold_width(), 0.0F);
  EXPECT_EQ((*list)->serialize(), bytes);
}

TEST(DisplayListTest, NestingDepthIsLimited) {
  // What is tested: deserialize() of lists nested max_depth and
  // max_depth + 1 levels deep.
  // Success criteria: The first is accepted, the second rejected.
  // Why it matters: Deserialization recurses into child lists; without a
  // limit a crafted input could exhaust the stack.
  //
  // Given
  const auto nested = [](int levels) {
    details::DisplayListBuilder leaf({0, 0, 1, 1});
    DisplayListRef list = leaf.finish();
    for (int i = 0; i < levels; i++) {
      details::DisplayListBuilder builder({0, 0, 1, 1});
      const std::uint32_t clip =
          builder.add_clip(Region(IntRect{.x0 = 0, .y0 = 0, .x1 = 1, .y1 = 1}));
      builder.draw_list(clip, list, {0, 0});
      list = builder.finish();
    }
    return list->serialize();
  };

  // When / Then
  EXPECT_TRUE(
      DisplayList::deserialize(nested(DisplayList::max_depth)).has_value());
  EXPECT_FALSE(
      DisplayList::deserialize(nested(DisplayList::max_depth + 1)).has_value());
}

TEST(DisplayListTest, ChildListsCountAsOftenAsTheyAreDrawn) {
  // What is tested: deserialize() of a list drawing a child of 1023
  // operations 1024 and 1025 times, and of lists nested max_depth levels
  // deep that each draw their child twice.
  // Success criteria: 1024 draws of the child are 1024 + 1024 · 1023 =
  // 2^20 = max_drawn_op_count operations and accepted; 1025 draws are
  // rejected. The nested lists, a few kilobytes that would draw 2^65
  // operations, are rejected.
  // Why it matters: A child list may be drawn more than once, and the
  // backends, the SVG export and the dumps visit it each time; without a
  // limit on the operations drawn, a small crafted input from outside
  // would keep them busy for ever.
  //
  // Given
  const auto clip = [](details::DisplayListBuilder& builder) {
    return builder.add_clip(
        Region(IntRect{.x0 = 0, .y0 = 0, .x1 = 1, .y1 = 1}));
  };
  details::DisplayListBuilder leaf_builder({0, 0, 1, 1});
  const std::uint32_t leaf_clip = clip(leaf_builder);
  for (int i = 0; i < 1023; i++) {
    leaf_builder.fill_rect(leaf_clip, {0, 0, 1, 1}, Paint{.color = red});
  }
  const DisplayListRef leaf = leaf_builder.finish();
  const auto drawing = [&](int times) {
    details::DisplayListBuilder builder({0, 0, 1, 1});
    const std::uint32_t parent_clip = clip(builder);
    for (int i = 0; i < times; i++) {
      builder.draw_list(parent_clip, leaf, {0, 0});
    }
    return builder.finish()->serialize();
  };
  details::DisplayListBuilder dot_builder({0, 0, 1, 1});
  dot_builder.fill_rect(clip(dot_builder), {0, 0, 1, 1}, Paint{.color = red});
  DisplayListRef doubling = dot_builder.finish();
  for (int level = 0; level < DisplayList::max_depth; level++) {
    details::DisplayListBuilder builder({0, 0, 1, 1});
    const std::uint32_t level_clip = clip(builder);
    builder.draw_list(level_clip, doubling, {0, 0});
    builder.draw_list(level_clip, doubling, {0, 0});
    doubling = builder.finish();
  }
  const std::vector<std::byte> doubling_bytes = doubling->serialize();

  // When
  const auto limit = DisplayList::deserialize(drawing(1024));
  const auto beyond = DisplayList::deserialize(drawing(1025));
  const auto doubled = DisplayList::deserialize(doubling_bytes);

  // Then
  EXPECT_EQ(DisplayList::max_drawn_op_count, 1024U + (1024U * 1023U));
  ASSERT_TRUE(limit.has_value()) << limit.error().message;
  EXPECT_EQ((*limit)->op_count(), 1024U);
  ASSERT_FALSE(beyond.has_value());
  EXPECT_EQ(beyond.error().code, ngui::ErrorCode::bad_data);
  EXPECT_LT(doubling_bytes.size(), 10000U);
  ASSERT_FALSE(doubled.has_value());
  EXPECT_EQ(doubled.error().code, ngui::ErrorCode::bad_data);
}

TEST(DisplayListTest, ItemsAndClipPartsCountAsOperations) {
  // What is tested: deserialize() of a list drawing 1023 and 1024 times a
  // child that draws 1024 lines in one operation, the same with a child
  // that fills one rectangle in a clip of 1024 rectangles, and of 18
  // lists nested in each other that each draw their child twice, around a
  // child of 80 lines.
  // Success criteria: A child of 1024 lines or of 1024 clip rectangles
  // counts 1024 operations: 1023 draws are 1023 + 1023 · 1024 = 2^20 − 1
  // and accepted, 1024 draws are rejected with bad_data. The 18 nested
  // lists, which visit 2^18 · 80 lines, are rejected.
  // Why it matters: The backends, the SVG export and the dumps walk
  // through every line, point, glyph and clip rectangle of an operation
  // each time they draw it; counting operations alone let a few kilobytes
  // from outside make them draw 21 million lines.
  //
  // Given
  std::vector<Line> many_lines;
  for (int i = 0; i < 1024; i++) {
    const auto y = static_cast<float>(i);
    many_lines.push_back({{0, y}, {1, y}, red});
  }
  details::DisplayListBuilder lines_builder({0, 0, 1, 1});
  lines_builder.draw_lines(lines_builder.add_clip(Region(
                               IntRect{.x0 = 0, .y0 = 0, .x1 = 1, .y1 = 1})),
                           many_lines, 1, Paint::Cap::butt);
  const DisplayListRef lines = lines_builder.finish();

  Region bands;
  for (int i = 0; i < 1024; i++) {
    bands.include(IntRect{.x0 = 0, .y0 = 2 * i, .x1 = 1, .y1 = (2 * i) + 1});
  }
  details::DisplayListBuilder clipped_builder({0, 0, 1, 2048});
  clipped_builder.fill_rect(clipped_builder.add_clip(bands), {0, 0, 1, 2048},
                            Paint{.color = red});
  const DisplayListRef clipped = clipped_builder.finish();

  const auto drawing = [](const DisplayListRef& child, int times) {
    details::DisplayListBuilder builder({0, 0, 1, 1});
    const std::uint32_t clip =
        builder.add_clip(Region(IntRect{.x0 = 0, .y0 = 0, .x1 = 1, .y1 = 1}));
    for (int i = 0; i < times; i++) {
      builder.draw_list(clip, child, {0, 0});
    }
    return builder.finish()->serialize();
  };

  details::DisplayListBuilder leaf_builder({0, 0, 1, 1});
  leaf_builder.draw_lines(leaf_builder.add_clip(Region(
                              IntRect{.x0 = 0, .y0 = 0, .x1 = 1, .y1 = 1})),
                          std::span(many_lines).first(80), 1, Paint::Cap::butt);
  DisplayListRef doubling = leaf_builder.finish();
  for (int level = 0; level < 18; level++) {
    details::DisplayListBuilder builder({0, 0, 1, 1});
    const std::uint32_t clip =
        builder.add_clip(Region(IntRect{.x0 = 0, .y0 = 0, .x1 = 1, .y1 = 1}));
    builder.draw_list(clip, doubling, {0, 0});
    builder.draw_list(clip, doubling, {0, 0});
    doubling = builder.finish();
  }
  const std::vector<std::byte> doubling_bytes = doubling->serialize();

  // When
  const auto lines_limit = DisplayList::deserialize(drawing(lines, 1023));
  const auto lines_beyond = DisplayList::deserialize(drawing(lines, 1024));
  const auto clipped_limit = DisplayList::deserialize(drawing(clipped, 1023));
  const auto clipped_beyond = DisplayList::deserialize(drawing(clipped, 1024));
  const auto doubled = DisplayList::deserialize(doubling_bytes);

  // Then
  EXPECT_EQ(bands.count_rects(), 1024);
  EXPECT_TRUE(lines_limit.has_value()) << lines_limit.error().message;
  ASSERT_FALSE(lines_beyond.has_value());
  EXPECT_EQ(lines_beyond.error().code, ngui::ErrorCode::bad_data);
  EXPECT_TRUE(clipped_limit.has_value()) << clipped_limit.error().message;
  ASSERT_FALSE(clipped_beyond.has_value());
  EXPECT_EQ(clipped_beyond.error().code, ngui::ErrorCode::bad_data);
  EXPECT_LT(doubling_bytes.size(), 10000U);
  ASSERT_FALSE(doubled.has_value());
  EXPECT_EQ(doubled.error().code, ngui::ErrorCode::bad_data);
}

TEST(DisplayListTest, ManyImagesDeserializeInLinearTime) {
  // What is tested: deserialize() of a list of 200 000 draw_image
  // operations, each of its own image (11 MB), written by hand in the
  // binary form of specification 11.3.
  // Success criteria: It is accepted within 5 seconds (a fraction of a
  // second when the images seen are kept in a set; half a minute when
  // each operation searched the images seen before it).
  // Why it matters: Lists from outside may be large; validating them must
  // not take time quadratic in their size.
  //
  // Given
  constexpr std::uint32_t count = 200000;
  std::vector<std::byte> bytes;
  const auto put = [&bytes](const auto& value) {
    const std::span<const std::byte> data = std::as_bytes(std::span(&value, 1));
    bytes.insert(bytes.end(), data.begin(), data.end());
  };
  // header: magic "NGDL", version, reserved, bounds, operations, their
  // bytes, clips, images, fonts, children
  put(std::uint32_t{0x4c44474e});
  put(DisplayList::version);
  put(std::uint16_t{0});
  put(Rect{0, 0, 1, 1});
  put(count);
  put(static_cast<std::uint32_t>(count *
                                 (op_header_size + sizeof(ImageRecord))));
  put(std::uint32_t{1});
  put(count);
  put(std::uint32_t{0});
  put(std::uint32_t{0});
  // one clip of one rectangle and no rounded ones
  put(std::uint32_t{1});
  put(IntRect{.x0 = 0, .y0 = 0, .x1 = 1, .y1 = 1});
  put(std::uint32_t{0});
  for (ImageHandle image = 1; image <= count; image++) {
    put(OpCode::draw_image);
    put(std::uint16_t{0});
    put(static_cast<std::uint32_t>(sizeof(ImageRecord)));
    put(std::uint32_t{0});
    put(ImageRecord{.image = image,
                    .alpha = 1.0F,
                    .src = {0, 0, 1, 1},
                    .dst = {0, 0, 1, 1}});
  }
  for (ImageHandle image = 1; image <= count; image++) {
    put(image);
  }

  // When
  const auto start = std::chrono::steady_clock::now();
  const auto list = DisplayList::deserialize(bytes);
  const auto elapsed = std::chrono::steady_clock::now() - start;

  // Then
  ASSERT_TRUE(list.has_value()) << list.error().message;
  EXPECT_EQ((*list)->images().size(), count);
  EXPECT_LT(elapsed, std::chrono::seconds(5));
}

}  // namespace
