/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/rect.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <vector>

namespace {

using namespace ngui::gfx;

TEST(PathTest, ContoursAreBuiltAsInSkia) {
  // What is tested: A path of two move_to() in a row, a line_to(), a
  // cubic_to() and close(); then a line_to() after close() and a second
  // close(); a path whose first step is line_to(); clear(); the fill rule;
  // offset_by() and the bounds.
  // Success criteria: The second move_to() replaces the first; a line_to()
  // after close() starts a new contour where the last one started (Skia's
  // injected moveTo), as a line_to() of an empty path does at (0, 0); a
  // second close() adds nothing. The verbs and their points (one, three or
  // none) follow in order. Bounds cover all points, control points
  // included; offset_by() moves them all. clear() keeps the fill rule.
  // Why it matters: Shape and the DisplayList rely on one shape of
  // contours; backends get no surprises.
  //
  // Given
  Path path;

  // When
  path.move_to({5, 5});
  path.move_to({1, 2});
  path.line_to({10, 2});
  path.cubic_to({12, 0}, {14, 8}, {10, 12});
  path.close();
  path.line_to({0, 20});
  path.close();
  path.close();
  Path implicit;
  implicit.line_to({3, 4});
  path.set_fill_rule(FillRule::even_odd);
  const Rect bounds = path.bounds();
  Path moved = path;
  moved.offset_by(10, -2);

  // Then
  using V = PathVerb;
  EXPECT_EQ(std::vector<PathVerb>(path.verbs().begin(), path.verbs().end()),
            (std::vector<PathVerb>{V::move, V::line, V::cubic, V::close,
                                   V::move, V::line, V::close}));
  EXPECT_EQ(std::vector<Point>(path.points().begin(), path.points().end()),
            (std::vector<Point>{
                {1, 2}, {10, 2}, {12, 0}, {14, 8}, {10, 12}, {1, 2}, {0, 20}}));
  EXPECT_EQ(
      std::vector<PathVerb>(implicit.verbs().begin(), implicit.verbs().end()),
      (std::vector<PathVerb>{V::move, V::line}));
  EXPECT_EQ(implicit.points()[0], (Point{0, 0}));
  EXPECT_EQ(bounds, (Rect{0, 0, 14, 20}));
  EXPECT_EQ(moved.bounds(), (Rect{10, -2, 24, 18}));
  EXPECT_TRUE(Path::is_valid_sequence(path.verbs(), path.points().size()));
  EXPECT_FALSE(Path::is_valid_sequence(path.verbs(), path.points().size() - 1));
  const std::vector<PathVerb> starts_with_line = {V::line};
  EXPECT_FALSE(Path::is_valid_sequence(starts_with_line, 1));
  // a verb that does not exist, on purpose
  // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
  const std::vector<PathVerb> unknown = {V::move, static_cast<PathVerb>(7)};
  EXPECT_FALSE(Path::is_valid_sequence(unknown, 1));
  path.clear();
  EXPECT_TRUE(path.is_empty());
  EXPECT_EQ(path.fill_rule(), FillRule::even_odd);
  EXPECT_EQ(path.bounds(), (Rect{0, 0, 0, 0}));
}

TEST(PathTest, FlatteningStaysWithinTheTolerance) {
  // What is tested: A quarter circle as one cubic (control points at
  // 0.5523 of the radius 100) flattened with tolerances 1 and 0.1; a
  // closed triangle; a lone move_to(); a degenerate curve.
  // Success criteria: Every point of the flattened curve lies within the
  // tolerance of the circle (the cubic deviates by 0.03 at most); the
  // finer tolerance gives more points, ends at the curve's end and starts
  // at its start. The triangle is one closed polyline of its three
  // corners; the lone move_to() gives no polyline; a curve with all points
  // equal gives one line.
  // Why it matters: Backends without Bézier paths draw the flattened form
  // (Caps::bezier_paths); it must look like the curve.
  //
  // Given
  constexpr float c = 55.22847F;
  Path arc;
  arc.move_to({100, 0});
  arc.cubic_to({100, c}, {c, 100}, {0, 100});
  Path triangle;
  triangle.move_to({0, 0});
  triangle.line_to({10, 0});
  triangle.line_to({5, 8});
  triangle.close();
  Path lone;
  lone.move_to({1, 1});
  Path dot;
  dot.move_to({3, 3});
  dot.cubic_to({3, 3}, {3, 3}, {3, 3});

  // When
  const auto coarse = arc.flatten(1);
  const auto fine = arc.flatten(0.1F);
  const auto corners = triangle.flatten(0.25F);

  // Then
  ASSERT_EQ(coarse.size(), 1U);
  ASSERT_EQ(fine.size(), 1U);
  EXPECT_GT(fine[0].points.size(), coarse[0].points.size());
  EXPECT_EQ(fine[0].points.front(), (Point{100, 0}));
  EXPECT_EQ(fine[0].points.back(), (Point{0, 100}));
  EXPECT_FALSE(fine[0].closed);
  for (const auto* flattened : {&coarse, &fine}) {
    const float tolerance = flattened == &coarse ? 1.0F : 0.1F;
    const std::vector<Point>& points = (*flattened)[0].points;
    for (std::size_t i = 1; i < points.size(); i++) {
      // the middle of each line is within the tolerance of the circle
      const Point middle = {(points[i - 1].x + points[i].x) / 2,
                            (points[i - 1].y + points[i].y) / 2};
      EXPECT_NEAR(std::hypot(middle.x, middle.y), 100, tolerance + 0.03F);
    }
  }
  ASSERT_EQ(corners.size(), 1U);
  EXPECT_TRUE(corners[0].closed);
  EXPECT_EQ(corners[0].points, (std::vector<Point>{{0, 0}, {10, 0}, {5, 8}}));
  EXPECT_TRUE(lone.flatten(1).empty());
  ASSERT_EQ(dot.flatten(1).size(), 1U);
  EXPECT_EQ(dot.flatten(1)[0].points.size(), 2U);
}

TEST(PathTest, TinyTolerancesGiveTheFinestCurves) {
  // What is tested: A quarter circle as one cubic flattened with the
  // tolerances 1e-30 and 1e-4, which want about 10^16 and 600 lines, and
  // a cubic with control points at ±1e19 with tolerance 0.25 (about 10^10
  // lines).
  // Success criteria: The tiny tolerance and the far control points give
  // the most lines a curve may have, 1024 (1025 points); 1e-4 gives
  // fewer.
  // Why it matters: The wanted number of lines was cast to int before it
  // was clamped; beyond int that is undefined, and on x86 it gave the
  // coarsest curve, a single line.
  //
  // Given
  constexpr float c = 55.22847F;
  Path arc;
  arc.move_to({100, 0});
  arc.cubic_to({100, c}, {c, 100}, {0, 100});
  Path spread;
  spread.move_to({0, 0});
  spread.cubic_to({1e19F, -1e19F}, {-1e19F, 1e19F}, {1, 1});

  // When
  const auto tiny = arc.flatten(1e-30F);
  const auto fine = arc.flatten(1e-4F);
  const auto wide = spread.flatten(0.25F);

  // Then
  ASSERT_EQ(tiny.size(), 1U);
  EXPECT_EQ(tiny[0].points.size(), 1025U);
  ASSERT_EQ(fine.size(), 1U);
  EXPECT_GT(fine[0].points.size(), 2U);
  EXPECT_LT(fine[0].points.size(), 1025U);
  ASSERT_EQ(wide.size(), 1U);
  EXPECT_EQ(wide[0].points.size(), 1025U);
}

TEST(PathTest, PathsAreRecordedSerializedAndDumped) {
  // What is tested: A Canvas translated by (10, 20) recording fill_path()
  // of a square with an even-odd hole and a curve, stroke_path() of the
  // same path; an empty path and one with NaN; the list serialized,
  // deserialized and dumped; serialized bytes damaged in the verbs, the
  // fill rule of the stroke and the padding.
  // Success criteria: Both operations are recorded with the translation
  // applied, the fill rule kept for the fill and 0 for the stroke; the
  // empty path is dropped silently, the NaN one counted as discarded. The
  // list survives its binary form unchanged, and to_path() gives the path
  // back. The text dump shows the verbs as SVG letters. A damaged verb, a
  // fill rule on a stroke and non-zero padding are rejected as bad_data.
  // Why it matters: Paths are extended profile operations of the
  // DisplayList; its binary form is a boundary for data from outside.
  //
  // Given
  Path path;
  path.set_fill_rule(FillRule::even_odd);
  path.move_to({0, 0});
  path.line_to({10, 0});
  path.cubic_to({12, 5}, {12, 5}, {10, 10});
  path.line_to({0, 10});
  path.close();
  path.move_to({3, 3});
  path.line_to({6, 3});
  path.line_to({6, 6});
  path.close();
  Path broken;
  broken.move_to({0, std::numeric_limits<float>::quiet_NaN()});
  broken.line_to({1, 1});
  Canvas canvas({0, 0, 100, 100});
  canvas.translate(10, 20);

  // When
  canvas.fill_path(path, Paint{});
  canvas.stroke_path(path, Paint{.stroke_width = 2});
  canvas.fill_path(Path(), Paint{});
  canvas.stroke_path(broken, Paint{});
  const std::uint32_t discarded = canvas.discarded_operations();
  const DisplayListRef list = canvas.finish();
  const std::vector<std::byte> bytes = list->serialize();
  const auto restored = DisplayList::deserialize(bytes);
  const std::string text = dump_text(*list);
  // A copy of the bytes with one byte of the first operation's payload
  // changed, deserialized.
  const auto damaged = [&](std::size_t offset_in_payload, std::byte value) {
    std::vector<std::byte> copy = bytes;
    // the payload in the serialized bytes, found by its content
    const std::span<const std::byte> payload = (*list->ops().begin()).payload();
    const auto found = std::ranges::search(copy, payload).begin();
    EXPECT_NE(found, copy.end());
    *(found + static_cast<std::ptrdiff_t>(offset_in_payload)) = value;
    return DisplayList::deserialize(copy);
  };

  // Then
  EXPECT_EQ(discarded, 1U);
  ASSERT_EQ(list->op_count(), 2U);
  std::vector<Op> ops(list->ops().begin(), list->ops().end());
  EXPECT_EQ(ops[0].code(), OpCode::fill_path);
  EXPECT_EQ(ops[1].code(), OpCode::stroke_path);
  EXPECT_EQ(ops[0].as<PathRecord>().fill_rule, FillRule::even_odd);
  EXPECT_EQ(ops[1].as<PathRecord>().fill_rule, FillRule::non_zero);
  Path expected = path;
  expected.offset_by(10, 20);
  EXPECT_EQ(ops[0].to_path().points().size(), expected.points().size());
  EXPECT_EQ(
      std::vector<Point>(ops[0].path_points().begin(),
                         ops[0].path_points().end()),
      std::vector<Point>(expected.points().begin(), expected.points().end()));
  EXPECT_EQ(ops[0].to_path().fill_rule(), FillRule::even_odd);
  ASSERT_TRUE(restored.has_value());
  EXPECT_EQ((*restored)->serialize(), bytes);
  EXPECT_NE(
      text.find("FillPath path=M(10 20)L(20 20)C(22 25)(22 25)(20 30)L(10 30)Z"
                "M(13 23)L(16 23)L(16 26)Z rule=evenodd"),
      std::string::npos)
      << text;
  EXPECT_NE(text.find("StrokePath path=M(10 20)"), std::string::npos) << text;
  const std::size_t verbs_at = sizeof(PathRecord);
  const std::size_t rule_at = sizeof(PaintRecord) + 8;
  EXPECT_FALSE(damaged(verbs_at, std::byte{7}).has_value());
  EXPECT_FALSE(damaged(verbs_at, std::byte{1}).has_value());
  EXPECT_FALSE(damaged(rule_at, std::byte{2}).has_value());
  // 10 verbs: two bytes of padding after them
  EXPECT_FALSE(damaged(verbs_at + 10, std::byte{1}).has_value());
}

}  // namespace
