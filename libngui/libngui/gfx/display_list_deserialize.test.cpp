/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Unit tests of DisplayList::deserialize(): damaged input, unknown
// opcodes, flags on operations that have none, and the checks of every
// field of a paint, the shapes of every operation, points, paths and
// lines, glyph runs, the structure of the list, and what does not add
// up.

#include "support/display_list_records.hpp"
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/private/display_list_builder.hpp>
#include <libngui/gfx/region.hpp>
#include <libngui/gfx/rrect.hpp>

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui::gfx;
using namespace ngui::test::display_list;

// Where the first operation and its payload start in the serialized form
// of a list with one clip of one rectangle and no rounded rectangles: behind
// the header (48 bytes) and the clip (4 + 16 + 4 bytes).
constexpr std::size_t first_op_at = 48 + 24;
constexpr std::size_t first_payload_at = first_op_at + op_header_size;

// The serialized form of a list of 100 × 100 with the clip full_clip() and
// what \a build records with it.
template <typename Build>
std::vector<std::byte> one_clip_list(Build build) {
  details::DisplayListBuilder builder({0, 0, 100, 100});
  const std::uint32_t clip = builder.add_clip(full_clip());
  build(builder, clip);
  return builder.finish()->serialize();
}

// \a bytes with \a value written at \a offset.
template <typename T>
std::vector<std::byte> patched_at(std::vector<std::byte> bytes,
                                  std::size_t offset, const T& value) {
  std::memcpy(&bytes.at(offset), &value, sizeof(value));
  return bytes;
}

// \a bytes with the record of the first operation changed by \a change.
template <typename Record, typename Change>
std::vector<std::byte> patched_record(std::vector<std::byte> bytes,
                                      Change change) {
  Record record{};
  std::memcpy(&record, &bytes.at(first_payload_at), sizeof(record));
  change(record);
  std::memcpy(&bytes.at(first_payload_at), &record, sizeof(record));
  return bytes;
}

// Why deserialize() rejects \a bytes; empty if it accepts them.
std::string rejection(const std::vector<std::byte>& bytes) {
  const auto result = DisplayList::deserialize(bytes);
  return result.has_value() ? std::string() : result.error().message;
}

constexpr float not_a_number = std::numeric_limits<float>::quiet_NaN();
const std::string bad_payload = "operation payload invalid";

// Values without an enumerator, as a list read from bytes may hold them.
// NOLINTBEGIN(clang-analyzer-optin.core.EnumCastOutOfRange): on purpose
constexpr auto no_cap = static_cast<Paint::Cap>(3);
constexpr auto no_join = static_cast<Paint::Join>(3);
constexpr auto no_fill_rule = static_cast<FillRule>(2);

// NOLINTEND(clang-analyzer-optin.core.EnumCastOutOfRange)

TEST(DisplayListDeserializeTest, DeserializeRejectsDamagedInput) {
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
    std::memcpy(&copy.at(offset), &value, sizeof(value));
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

TEST(DisplayListDeserializeTest, UnknownOpcodesAreKept) {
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
  std::memcpy(&bytes.at(48 + 24), &unknown, sizeof(unknown));

  // When
  const auto list = DisplayList::deserialize(bytes);

  // Then
  ASSERT_TRUE(list.has_value()) << list.error().message;
  const Op op = *(*list)->ops().begin();
  EXPECT_EQ(static_cast<std::uint16_t>(op.code()), 999U);
  EXPECT_EQ(op.payload().size(), sizeof(ArcRecord));
  EXPECT_EQ((*list)->serialize(), bytes);
}

TEST(DisplayListDeserializeTest,
     DeserializeRejectsFlagsOnOperationsThatHaveNone) {
  // What is tested: deserialize() of a list with one operation of every
  // kind of the core profile and of lists with a filled and a stroked
  // path, with the flags of one operation at a time set to 1; and of the
  // first list with the flags set on an operation whose opcode was made
  // unknown.
  // Success criteria: The flags are rejected on every operation but the
  // glyph run, whose flags are its turn; the unknown operation is kept
  // with its flags and written back unchanged.
  // Why it matters: The flags are reserved for the extended profile and 0
  // for every opcode but draw_glyph_run (specification 11.2, ADR-027). The
  // binary form is canonical; flags that are read back and ignored would
  // be a second form of the same list, and a later use of the bits would
  // meet old data that already has them set.
  //
  // Given
  const std::vector<std::byte> bytes = every_operation_bytes();
  // The operations start behind the header (48 bytes) and the two clips
  // (4 + 16 and 4 + 4 * 16 bytes of rectangles, each with 4 bytes of
  // rounded rectangles, none).
  std::size_t at = 48 + 24 + 72;
  std::vector<std::size_t> starts;
  std::vector<OpCode> codes;
  for (std::uint32_t i = 0; i < every_operation()->op_count(); i++) {
    std::uint16_t code = 0;
    std::uint32_t size = 0;
    std::memcpy(&code, &bytes.at(at), sizeof(code));
    std::memcpy(&size, &bytes.at(at + 4), sizeof(size));
    starts.push_back(at);
    codes.push_back(static_cast<OpCode>(code));
    at += op_header_size + size;
  }
  const std::uint16_t set = 1;
  const std::uint16_t unknown = 999;

  // When / Then
  ASSERT_EQ(starts.size(), 13U);
  EXPECT_EQ(rejection(bytes), "");
  for (std::size_t i = 0; i < starts.size(); i++) {
    const std::string why = rejection(patched_at(bytes, starts[i] + 2, set));
    if (codes[i] == OpCode::draw_glyph_run) {
      EXPECT_EQ(why, "") << "operation " << i;
    } else {
      EXPECT_EQ(why, "reserved operation flags not zero") << "operation " << i;
    }
  }
  Path path;
  path.move_to({0, 0});
  path.line_to({10, 0});
  path.line_to({5, 8});
  path.close();
  for (const OpCode code : {OpCode::fill_path, OpCode::stroke_path}) {
    const std::vector<std::byte> drawn = one_clip_list(
        [&](details::DisplayListBuilder& builder, std::uint32_t clip) {
          builder.draw_path(code, clip, path, Paint{});
        });
    EXPECT_EQ(rejection(drawn), "");
    EXPECT_EQ(rejection(patched_at(drawn, first_op_at + 2, set)),
              "reserved operation flags not zero");
  }
  // the first operation, a fill_rect, as an opcode this version does not
  // know
  const std::vector<std::byte> strange =
      patched_at(patched_at(bytes, starts[0], unknown), starts[0] + 2, set);
  const auto kept = DisplayList::deserialize(strange);
  ASSERT_TRUE(kept.has_value()) << kept.error().message;
  EXPECT_EQ((*(*kept)->ops().begin()).flags(), 1U);
  EXPECT_EQ((*kept)->serialize(), strange);
}

TEST(DisplayListDeserializeTest, DeserializeChecksEveryFieldOfAPaint) {
  // What is tested: deserialize() of a fill_rect whose paint has, one at a
  // time, a cap, join, antialias or gradient flag out of range, gradient
  // bytes without a gradient, a gradient of 1 or 5 stops, a used stop
  // count of 2 with a third stop set, a color component above 1 and stops
  // out of order; and the same list with a valid gradient of 3 stops.
  // Success criteria: Each damaged list is rejected as "operation payload
  // invalid"; the valid one is accepted.
  // Why it matters: The backends turn the paint record into a Paint and
  // index tables with cap and join; a list from outside must not reach
  // them with values the Canvas never records (specification 11.3).
  //
  // Given
  const std::array<GradientStop, 3> stops = {{{.offset = 0, .color = red},
                                              {.offset = 0.5F, .color = blue},
                                              {.offset = 1, .color = red}}};
  const std::vector<std::byte> plain = one_clip_list(
      [](details::DisplayListBuilder& builder, std::uint32_t clip) {
        builder.fill_rect(clip, {0, 0, 10, 10}, Paint{.color = red});
      });
  const std::vector<std::byte> gradient = one_clip_list(
      [&stops](details::DisplayListBuilder& builder, std::uint32_t clip) {
        builder.fill_rect(
            clip, {0, 0, 10, 10},
            Paint{.gradient = *LinearGradient::create({0, 0}, {0, 10}, stops)});
      });
  const auto paint_of = [](const std::vector<std::byte>& bytes,
                           const auto& change) {
    return patched_record<RectRecord>(
        bytes, [&change](RectRecord& record) { change(record.paint); });
  };

  // When / Then
  EXPECT_EQ(rejection(gradient), "");
  EXPECT_EQ(rejection(paint_of(plain, [](PaintRecord& p) { p.cap = no_cap; })),
            bad_payload);
  EXPECT_EQ(
      rejection(paint_of(plain, [](PaintRecord& p) { p.join = no_join; })),
      bad_payload);
  EXPECT_EQ(rejection(paint_of(plain, [](PaintRecord& p) { p.antialias = 2; })),
            bad_payload);
  EXPECT_EQ(
      rejection(paint_of(plain, [](PaintRecord& p) { p.has_gradient = 2; })),
      bad_payload);
  EXPECT_EQ(
      rejection(paint_of(plain, [](PaintRecord& p) { p.gradient.count = 2; })),
      bad_payload);
  EXPECT_EQ(rejection(paint_of(gradient,
                               [](PaintRecord& p) { p.gradient.count = 1; })),
            bad_payload);
  EXPECT_EQ(rejection(paint_of(gradient,
                               [](PaintRecord& p) { p.gradient.count = 5; })),
            bad_payload);
  EXPECT_EQ(rejection(paint_of(gradient,
                               [](PaintRecord& p) { p.gradient.count = 2; })),
            bad_payload);
  EXPECT_EQ(
      rejection(paint_of(plain, [](PaintRecord& p) { p.color.g = 1.5F; })),
      bad_payload);
  EXPECT_EQ(rejection(paint_of(gradient,
                               [](PaintRecord& p) {
                                 p.gradient.stops[1].offset = 0.9F;
                                 p.gradient.stops[2].offset = 0.1F;
                               })),
            bad_payload);
}

TEST(DisplayListDeserializeTest, DeserializeChecksTheShapesOfEveryOperation) {
  // What is tested: deserialize() of single operations, each with one
  // field made invalid: a NaN edge or corner radius of a rectangle, a
  // rounded rectangle and both edges of a ring; a NaN oval, start or sweep
  // of an arc; an image handle 0, an alpha below 0 or above 1, a NaN
  // source or destination; a child index out of range or a NaN offset of
  // a nested list; and each fixed-size operation relabeled as another
  // operation whose record has a different size.
  // Success criteria: Every case is rejected as "operation payload
  // invalid"; the lists before damaging them are accepted.
  // Why it matters: A list from outside (remote rendering, specification
  // 11.3) must be rejected before a backend reads a field the Canvas
  // would never record.
  //
  // Given
  const auto rect = one_clip_list(
      [](details::DisplayListBuilder& builder, std::uint32_t clip) {
        builder.fill_rect(clip, {0, 0, 10, 10}, Paint{});
      });
  const auto rrect = one_clip_list([](details::DisplayListBuilder& builder,
                                      std::uint32_t clip) {
    builder.fill_rrect(
        clip, {.rect = {0, 0, 10, 10}, .radii = Radii::uniform(2)}, Paint{});
  });
  const auto ring = one_clip_list(
      [](details::DisplayListBuilder& builder, std::uint32_t clip) {
        builder.fill_ring(
            clip, {.rect = {0, 0, 10, 10}, .radii = Radii::uniform(2)},
            {.rect = {2, 2, 8, 8}, .radii = Radii::uniform(1)}, Paint{});
      });
  const auto arc = one_clip_list(
      [](details::DisplayListBuilder& builder, std::uint32_t clip) {
        builder.stroke_arc(clip, {0, 0, 10, 10}, 0, 90, Paint{});
      });
  const auto image = one_clip_list(
      [](details::DisplayListBuilder& builder, std::uint32_t clip) {
        builder.draw_image(clip, 7, {0, 0, 4, 4}, {0, 0, 8, 8}, 1);
      });
  details::DisplayListBuilder child_builder({0, 0, 1, 1});
  const DisplayListRef child = child_builder.finish();
  const auto nested = one_clip_list(
      [&child](details::DisplayListBuilder& builder, std::uint32_t clip) {
        builder.draw_list(clip, child, {1, 1});
      });
  const auto relabeled = [](std::vector<std::byte> bytes, OpCode code) {
    return patched_at(std::move(bytes), first_op_at, code);
  };

  // When / Then
  for (const auto* bytes : {&rect, &rrect, &ring, &arc, &image, &nested}) {
    EXPECT_EQ(rejection(*bytes), "");
  }
  EXPECT_EQ(rejection(patched_record<RectRecord>(
                rect, [](RectRecord& r) { r.rect.y1 = not_a_number; })),
            bad_payload);
  for (int corner = 0; corner < 5; corner++) {
    const auto damage = [corner](RRect& shape) {
      std::array<float*, 5> fields = {&shape.rect.x0, &shape.radii.tl,
                                      &shape.radii.tr, &shape.radii.br,
                                      &shape.radii.bl};
      *fields.at(static_cast<std::size_t>(corner)) = not_a_number;
    };
    EXPECT_EQ(rejection(patched_record<RRectRecord>(
                  rrect, [&](RRectRecord& r) { damage(r.rrect); })),
              bad_payload)
        << "field " << corner;
  }
  EXPECT_EQ(rejection(patched_record<RingRecord>(
                ring, [](RingRecord& r) { r.outer.radii.tl = not_a_number; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<RingRecord>(
                ring, [](RingRecord& r) { r.inner.radii.bl = not_a_number; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<RingRecord>(
                ring, [](RingRecord& r) { r.paint.cap = no_cap; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<ArcRecord>(
                arc, [](ArcRecord& r) { r.oval.x1 = not_a_number; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<ArcRecord>(
                arc, [](ArcRecord& r) { r.start_deg = not_a_number; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<ArcRecord>(
                arc, [](ArcRecord& r) { r.sweep_deg = not_a_number; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<ArcRecord>(
                arc, [](ArcRecord& r) { r.paint.join = no_join; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<ImageRecord>(
                image, [](ImageRecord& r) { r.image = 0; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<ImageRecord>(
                image, [](ImageRecord& r) { r.alpha = -0.5F; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<ImageRecord>(
                image, [](ImageRecord& r) { r.alpha = 1.5F; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<ImageRecord>(
                image, [](ImageRecord& r) { r.src.x0 = not_a_number; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<ImageRecord>(
                image, [](ImageRecord& r) { r.dst.y1 = not_a_number; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<ListRecord>(
                nested, [](ListRecord& r) { r.child = 1; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<ListRecord>(
                nested, [](ListRecord& r) { r.offset.y = not_a_number; })),
            bad_payload);
  // the list record (12 bytes) is shorter than every other record, the rect
  // record longer than the image record and shorter than the others
  for (const OpCode code :
       {OpCode::fill_rect, OpCode::fill_rrect, OpCode::fill_ring,
        OpCode::fill_convex_polygon, OpCode::fill_path, OpCode::stroke_arc,
        OpCode::draw_lines, OpCode::draw_image, OpCode::draw_glyph_run}) {
    EXPECT_EQ(rejection(relabeled(nested, code)), bad_payload)
        << static_cast<int>(code);
  }
  for (const OpCode code : {OpCode::fill_rrect, OpCode::fill_ring,
                            OpCode::stroke_arc, OpCode::draw_list}) {
    EXPECT_EQ(rejection(relabeled(rect, code)), bad_payload)
        << static_cast<int>(code);
  }
  EXPECT_EQ(rejection(relabeled(image, OpCode::fill_rect)), bad_payload);
}

TEST(DisplayListDeserializeTest, DeserializeChecksPointsPathsAndLines) {
  // What is tested: deserialize() of a polygon, a polyline, a fill and a
  // stroke path and draw_lines, each with one field made invalid: too few
  // points, a closed flag out of range, a count that does not match the
  // size, a bad paint, a NaN point; no verbs, reserved bytes set, a fill
  // rule out of range (and any rule for a stroke), a verb sequence not
  // starting with a move, a padding byte set; a NaN or negative width, a
  // cap out of range, no lines, a NaN end point and a color out of range.
  // Success criteria: Every case is rejected as "operation payload
  // invalid"; the lists before damaging them are accepted.
  // Why it matters: The backends walk the trailing arrays by the counts in
  // the record; a count or point a list from outside gets wrong must not
  // reach them.
  //
  // Given
  const std::array<Point, 3> triangle = {{{0, 0}, {10, 0}, {5, 8}}};
  const auto polygon = one_clip_list(
      [&triangle](details::DisplayListBuilder& builder, std::uint32_t clip) {
        builder.fill_convex_polygon(clip, triangle, Paint{});
      });
  const auto polyline = one_clip_list(
      [&triangle](details::DisplayListBuilder& builder, std::uint32_t clip) {
        builder.stroke_polyline(clip, triangle, false, Paint{});
      });
  Path path;
  path.move_to({0, 0});
  path.line_to({10, 0});
  path.line_to({5, 8});
  const auto fill = one_clip_list(
      [&path](details::DisplayListBuilder& builder, std::uint32_t clip) {
        builder.draw_path(OpCode::fill_path, clip, path, Paint{});
      });
  const auto stroke = one_clip_list(
      [&path](details::DisplayListBuilder& builder, std::uint32_t clip) {
        builder.draw_path(OpCode::stroke_path, clip, path, Paint{});
      });
  const std::array<Line, 1> line = {
      {{.p0 = {0, 0}, .p1 = {10, 0}, .color = red}}};
  const auto lines = one_clip_list(
      [&line](details::DisplayListBuilder& builder, std::uint32_t clip) {
        builder.draw_lines(clip, line, 1, Paint::Cap::butt);
      });
  const std::size_t first_point = first_payload_at + sizeof(PointsRecord);
  // the three verbs and one byte of padding precede the points
  const std::size_t first_verb = first_payload_at + sizeof(PathRecord);
  const std::size_t first_line = first_payload_at + sizeof(LinesRecord);

  // When / Then
  for (const auto* bytes : {&polygon, &polyline, &fill, &stroke, &lines}) {
    EXPECT_EQ(rejection(*bytes), "");
  }
  EXPECT_EQ(rejection(patched_record<PointsRecord>(
                polygon, [](PointsRecord& r) { r.count = 2; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<PointsRecord>(
                polyline, [](PointsRecord& r) { r.count = 1; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<PointsRecord>(
                polygon, [](PointsRecord& r) { r.closed = 1; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<PointsRecord>(
                polyline, [](PointsRecord& r) { r.closed = 2; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<PointsRecord>(
                polyline, [](PointsRecord& r) { r.count = 4; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<PointsRecord>(
                polygon, [](PointsRecord& r) { r.paint.antialias = 5; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_at(polygon, first_point + 12, not_a_number)),
            bad_payload);

  EXPECT_EQ(rejection(patched_record<PathRecord>(
                fill, [](PathRecord& r) { r.verb_count = 0; })),
            bad_payload);
  for (std::size_t i = 0; i < 3; i++) {
    EXPECT_EQ(rejection(patched_record<PathRecord>(
                  fill, [i](PathRecord& r) { r.reserved.at(i) = 1; })),
              bad_payload)
        << "reserved " << i;
  }
  EXPECT_EQ(rejection(patched_record<PathRecord>(
                fill, [](PathRecord& r) { r.fill_rule = FillRule::even_odd; })),
            "");
  EXPECT_EQ(rejection(patched_record<PathRecord>(
                fill, [](PathRecord& r) { r.fill_rule = no_fill_rule; })),
            bad_payload);
  EXPECT_EQ(
      rejection(patched_record<PathRecord>(
          stroke, [](PathRecord& r) { r.fill_rule = FillRule::even_odd; })),
      bad_payload);
  EXPECT_EQ(rejection(patched_record<PathRecord>(
                fill, [](PathRecord& r) { r.point_count = 4; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<PathRecord>(
                fill, [](PathRecord& r) { r.paint.has_gradient = 3; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_at(fill, first_verb, PathVerb::line)),
            bad_payload);
  EXPECT_EQ(rejection(patched_at(fill, first_verb + 3, std::uint8_t{1})),
            bad_payload);
  EXPECT_EQ(rejection(patched_at(fill, first_verb + 4 + 20, not_a_number)),
            bad_payload);

  EXPECT_EQ(rejection(patched_record<LinesRecord>(
                lines, [](LinesRecord& r) { r.width = not_a_number; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<LinesRecord>(
                lines, [](LinesRecord& r) { r.width = -1; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<LinesRecord>(
                lines, [](LinesRecord& r) { r.cap = no_cap; })),
            bad_payload);
  for (std::size_t i = 0; i < 3; i++) {
    EXPECT_EQ(rejection(patched_record<LinesRecord>(
                  lines, [i](LinesRecord& r) { r.reserved.at(i) = 1; })),
              bad_payload)
        << "reserved " << i;
  }
  EXPECT_EQ(rejection(patched_record<LinesRecord>(
                lines, [](LinesRecord& r) { r.count = 0; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<LinesRecord>(
                lines, [](LinesRecord& r) { r.count = 2; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_at(lines, first_line, not_a_number)),
            bad_payload);
  EXPECT_EQ(rejection(patched_at(lines, first_line + 12, not_a_number)),
            bad_payload);
  EXPECT_EQ(rejection(patched_at(lines, first_line + 16, 2.0F)), bad_payload);
}

TEST(DisplayListDeserializeTest, DeserializeChecksGlyphRuns) {
  // What is tested: deserialize() of glyph runs with a size that does not
  // match the counts, a NaN or zero size, a NaN origin, a color out of
  // range, no glyphs, clusters for only some glyphs, clusters without
  // text, a NaN position, clusters neither ascending nor descending, a
  // cluster past the end of the text and a padding byte set; and of runs
  // with descending clusters (right to left) and without clusters.
  // Success criteria: The damaged runs are rejected as "operation payload
  // invalid"; the runs with ascending, descending and no clusters are
  // accepted.
  // Why it matters: The text and the clusters of a run are read by the
  // accessibility and export code; offsets a list from outside gets wrong
  // must not let them read past the text.
  //
  // Given
  const std::array<std::uint32_t, 3> glyphs = {36, 72, 80};
  const std::array<Point, 3> positions = {{{0, 0}, {7, 0}, {14, 0}}};
  const auto run = [&](std::span<const std::uint32_t> run_glyphs,
                       std::span<const std::uint32_t> clusters,
                       std::string_view text) {
    return one_clip_list(
        [&](details::DisplayListBuilder& builder, std::uint32_t clip) {
          builder.draw_glyph_run(
              clip,
              {.font = 3,
               .size_px = 12,
               .glyphs = run_glyphs,
               .positions = std::span(positions).first(run_glyphs.size()),
               .text = text,
               .clusters = clusters},
              {10, 50}, red);
        });
  };
  const std::array<std::uint32_t, 3> ascending = {0, 1, 2};
  const std::array<std::uint32_t, 3> descending = {2, 1, 0};
  const std::array<std::uint32_t, 3> mixed = {0, 2, 1};
  const std::array<std::uint32_t, 3> too_far = {0, 1, 3};
  const std::array<std::uint32_t, 2> two = {0, 1};
  const auto good = run(glyphs, ascending, "abc");
  const std::size_t first_position =
      first_payload_at + sizeof(GlyphRunRecord) + std::size_t{12};
  // the text "abc" and one byte of padding end the payload, the font
  // list (one font) the list
  const std::size_t padding = good.size() - 4 - 1;

  // When / Then
  EXPECT_EQ(rejection(good), "");
  EXPECT_EQ(rejection(run(glyphs, descending, "abc")), "");
  EXPECT_EQ(rejection(run(glyphs, {}, {})), "");
  EXPECT_EQ(rejection(patched_record<GlyphRunRecord>(
                good, [](GlyphRunRecord& r) { r.text_bytes = 9; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<GlyphRunRecord>(
                good, [](GlyphRunRecord& r) { r.size_px = not_a_number; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<GlyphRunRecord>(
                good, [](GlyphRunRecord& r) { r.size_px = 0; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<GlyphRunRecord>(
                good, [](GlyphRunRecord& r) { r.origin.x = not_a_number; })),
            bad_payload);
  EXPECT_EQ(rejection(patched_record<GlyphRunRecord>(
                good, [](GlyphRunRecord& r) { r.color.a = 2; })),
            bad_payload);
  EXPECT_EQ(rejection(run({}, {}, {})), bad_payload);
  EXPECT_EQ(rejection(run(glyphs, two, "ab")), bad_payload);
  EXPECT_EQ(rejection(run(glyphs, ascending, {})), bad_payload);
  EXPECT_EQ(rejection(patched_at(good, first_position + 4, not_a_number)),
            bad_payload);
  EXPECT_EQ(rejection(run(glyphs, mixed, "abc")), bad_payload);
  EXPECT_EQ(rejection(run(glyphs, too_far, "abc")), bad_payload);
  EXPECT_EQ(rejection(patched_at(good, padding, std::uint8_t{1})), bad_payload);
}

TEST(DisplayListDeserializeTest, DeserializeChecksTheStructureOfTheList) {
  // What is tested: deserialize() with the reserved header field set,
  // NaN bounds, an operation size not a multiple of 4 or past the end, an
  // operation count that does not match, a font list that does not match,
  // clip regions not in canonical form (an empty rectangle, rectangles of
  // a band touching or of different heights, overlapping bands, two
  // touching bands with the same spans), clip shapes that are NaN, empty
  // or not normalized, and a list whose clips have shapes.
  // Success criteria: Each damaged list is rejected with its own message;
  // the list with clip shapes is accepted.
  // Why it matters: The clip table and the counts in the header decide
  // what the backends read; a list from outside must match them exactly.
  //
  // Given
  const auto rect = one_clip_list(
      [](details::DisplayListBuilder& builder, std::uint32_t clip) {
        builder.fill_rect(clip, {0, 0, 10, 10}, Paint{});
      });
  const std::array<std::uint32_t, 1> glyph = {36};
  const std::array<Point, 1> position = {{{0, 0}}};
  const auto text = one_clip_list(
      [&](details::DisplayListBuilder& builder, std::uint32_t clip) {
        builder.draw_glyph_run(clip,
                               {.font = 3,
                                .size_px = 12,
                                .glyphs = glyph,
                                .positions = position,
                                .text = {},
                                .clusters = {}},
                               {10, 50}, red);
      });
  // A list with one clip of the rectangles \a rects and the rounded
  // rectangles \a shapes, and one fill_rect under it.
  const auto clipped = [](std::span<const IntRect> rects,
                          std::span<const RRect> shapes) {
    details::DisplayListBuilder builder({0, 0, 100, 100});
    const std::uint32_t clip = builder.add_clip(full_clip(), shapes);
    builder.fill_rect(clip, {0, 0, 10, 10}, Paint{});
    std::vector<std::byte> bytes = builder.finish()->serialize();
    // replace the one rectangle of the clip by \a rects
    std::vector<std::byte> clip_bytes(sizeof(std::uint32_t));
    const auto count = static_cast<std::uint32_t>(rects.size());
    std::memcpy(clip_bytes.data(), &count, sizeof(count));
    const std::span<const std::byte> rect_bytes = std::as_bytes(rects);
    clip_bytes.insert(clip_bytes.end(), rect_bytes.begin(), rect_bytes.end());
    bytes.erase(bytes.begin() + 48, bytes.begin() + 48 + 4 + 16);
    bytes.insert(bytes.begin() + 48, clip_bytes.begin(), clip_bytes.end());
    return rejection(bytes);
  };
  const auto band = [](int x0, int y0, int x1, int y1) {
    return IntRect{.x0 = x0, .y0 = y0, .x1 = x1, .y1 = y1};
  };
  const std::string not_canonical = "clip region not in canonical form";
  const std::string bad_shape = "clip shape not finite and normalized";
  const RRect shape = {.rect = {10, 10, 50, 50}, .radii = Radii::uniform(4)};

  // When / Then
  EXPECT_EQ(rejection(patched_at(rect, 6, std::uint16_t{1})),
            "reserved header field not zero");
  EXPECT_EQ(rejection(patched_at(rect, 12, not_a_number)),
            "display list bounds not finite");
  EXPECT_EQ(rejection(patched_at(rect, first_op_at + 4, std::uint32_t{2})),
            "operation size invalid");
  EXPECT_EQ(rejection(patched_at(rect, first_op_at + 4, std::uint32_t{4096})),
            "operation size invalid");
  EXPECT_EQ(rejection(patched_at(rect, 24, std::uint32_t{2})),
            "operation count does not match");
  EXPECT_EQ(rejection(patched_at(text, text.size() - 4, std::uint32_t{4})),
            "font list does not match the operations");

  const std::array<IntRect, 1> empty = {band(0, 0, 0, 10)};
  const std::array<IntRect, 2> touching = {band(0, 0, 10, 10),
                                           band(10, 0, 20, 10)};
  const std::array<IntRect, 2> uneven = {band(0, 0, 10, 10),
                                         band(20, 0, 30, 12)};
  const std::array<IntRect, 2> overlapping = {band(0, 0, 10, 10),
                                              band(0, 5, 10, 20)};
  const std::array<IntRect, 2> same_spans = {band(0, 0, 10, 10),
                                             band(0, 10, 10, 20)};
  const std::array<IntRect, 3> canonical = {
      band(0, 0, 10, 10), band(20, 0, 30, 10), band(0, 10, 30, 20)};
  EXPECT_EQ(clipped(canonical, {}), "");
  EXPECT_EQ(clipped(empty, {}), not_canonical);
  EXPECT_EQ(clipped(touching, {}), not_canonical);
  EXPECT_EQ(clipped(uneven, {}), not_canonical);
  EXPECT_EQ(clipped(overlapping, {}), not_canonical);
  EXPECT_EQ(clipped(same_spans, {}), not_canonical);

  const std::array<RRect, 1> rounded = {shape};
  const std::array<RRect, 1> nan_shape = {
      {{.rect = {not_a_number, 10, 50, 50}, .radii = Radii::uniform(4)}}};
  const std::array<RRect, 1> empty_shape = {
      {{.rect = {10, 10, 10, 50}, .radii = Radii::uniform(4)}}};
  const std::array<RRect, 1> large_radii = {
      {{.rect = {10, 10, 50, 50}, .radii = Radii::uniform(40)}}};
  EXPECT_EQ(clipped(canonical, rounded), "");
  EXPECT_EQ(clipped(canonical, nan_shape), bad_shape);
  EXPECT_EQ(clipped(canonical, empty_shape), bad_shape);
  EXPECT_EQ(clipped(canonical, large_radii), bad_shape);
}

TEST(DisplayListDeserializeTest, DeserializeRejectsWhatDoesNotAddUp) {
  // What is tested: deserialize() of a 4-byte payload labeled as each
  // operation with a trailing array, an operation stream too short for an
  // operation header, a clip whose rounded rectangles are cut off, a
  // header naming more child lists than the operations use, two child
  // lists first used in reverse order, a polygon of 2^20 + 1 points, and
  // a rounded rectangle with a bad paint.
  // Success criteria: Each is rejected with its own message: "operation
  // payload invalid", "operation header truncated", "clip table
  // truncated", "child lists not used in order" (twice), "display list
  // draws too many operations"; a polygon of 2^20 points is accepted.
  // Why it matters: Every count in the binary form comes from outside
  // (specification 11.3); each one must agree with what follows before a
  // backend trusts it.
  //
  // Given
  const auto rect = one_clip_list(
      [](details::DisplayListBuilder& builder, std::uint32_t clip) {
        builder.fill_rect(clip, {0, 0, 10, 10}, Paint{});
      });
  // the fill_rect with its payload cut to 4 bytes and labeled \a code
  const auto short_payload = [&rect](OpCode code) {
    std::vector<std::byte> bytes = rect;
    const auto removed = static_cast<std::uint32_t>(sizeof(RectRecord) - 4);
    bytes.erase(
        bytes.begin() + static_cast<std::ptrdiff_t>(first_payload_at + 4),
        bytes.begin() + static_cast<std::ptrdiff_t>(first_payload_at) +
            static_cast<std::ptrdiff_t>(sizeof(RectRecord)));
    bytes = patched_at(std::move(bytes), first_op_at, code);
    bytes = patched_at(std::move(bytes), first_op_at + 4, std::uint32_t{4});
    return patched_at(
        std::move(bytes), 28,
        static_cast<std::uint32_t>(op_header_size + sizeof(RectRecord)) -
            removed);
  };
  details::DisplayListBuilder shaped_builder({0, 0, 100, 100});
  const std::array<RRect, 1> shape = {
      {{.rect = {10, 10, 50, 50}, .radii = Radii::uniform(4)}}};
  shaped_builder.fill_rect(shaped_builder.add_clip(full_clip(), shape),
                           {0, 0, 10, 10}, Paint{});
  std::vector<std::byte> shaped = shaped_builder.finish()->serialize();
  // header, clip count and rectangle, shape count and half the shape
  shaped.resize(48 + 4 + 16 + 4 + (sizeof(RRect) / 2));

  details::DisplayListBuilder first_builder({0, 0, 1, 1});
  first_builder.fill_rect(first_builder.add_clip(full_clip()), {0, 0, 1, 1},
                          Paint{});
  const DisplayListRef first = first_builder.finish();
  details::DisplayListBuilder second_builder({0, 0, 1, 1});
  const DisplayListRef second = second_builder.finish();
  const std::vector<std::byte> two_children = one_clip_list(
      [&](details::DisplayListBuilder& builder, std::uint32_t clip) {
        builder.draw_list(clip, first, {0, 0});
        builder.draw_list(clip, second, {0, 0});
      });
  const std::size_t second_payload_at =
      first_payload_at + sizeof(ListRecord) + op_header_size;
  std::vector<std::byte> reversed =
      patched_at(two_children, first_payload_at, std::uint32_t{1});
  reversed =
      patched_at(std::move(reversed), second_payload_at, std::uint32_t{0});

  const auto polygon = [](std::size_t count) {
    std::vector<Point> points(count, Point{0, 0});
    points[1] = {1, 0};
    points[2] = {0, 1};
    return one_clip_list(
        [&points](details::DisplayListBuilder& builder, std::uint32_t clip) {
          builder.fill_convex_polygon(clip, points, Paint{});
        });
  };
  const auto rrect = one_clip_list([](details::DisplayListBuilder& builder,
                                      std::uint32_t clip) {
    builder.stroke_rrect(clip,
                         {.rect = {0, 0, 10, 10}, .radii = Radii::uniform(2)},
                         Paint{.stroke_width = -1});
  });

  // When / Then
  for (const OpCode code :
       {OpCode::fill_convex_polygon, OpCode::stroke_polyline, OpCode::fill_path,
        OpCode::stroke_path, OpCode::draw_lines, OpCode::draw_glyph_run}) {
    EXPECT_EQ(rejection(short_payload(code)), bad_payload)
        << static_cast<int>(code);
  }
  EXPECT_EQ(rejection(patched_at(rect, 28, std::uint32_t{8})),
            "operation header truncated");
  EXPECT_EQ(rejection(shaped), "clip table truncated");
  EXPECT_EQ(rejection(two_children), "");
  EXPECT_EQ(rejection(patched_at(two_children, 44, std::uint32_t{3})),
            "child lists not used in order");
  EXPECT_EQ(rejection(reversed), "child lists not used in order");
  EXPECT_EQ(rejection(polygon(DisplayList::max_drawn_op_count)), "");
  EXPECT_EQ(rejection(polygon(DisplayList::max_drawn_op_count + 1)),
            "display list draws too many operations");
  EXPECT_EQ(rejection(rrect), bad_payload);
}

}  // namespace
