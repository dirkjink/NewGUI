/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/polygon.hpp>
#include <libngui/gfx/shape.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>
#include <string>
#include <vector>

namespace {

using namespace ngui;

// Records the hooks it is called with, as text.
class RecordingIterator : public gfx::ShapeIterator {
 public:
  std::vector<std::string> calls;

  void iterate_move_to(gfx::Point point) override {
    calls.push_back("M" + text(point));
  }

  void iterate_line_to(std::span<const gfx::Point> points) override {
    std::string call = "L";
    for (const gfx::Point& point : points) {
      call += text(point);
    }
    calls.push_back(call);
  }

  void iterate_cubic_to(std::span<const gfx::Point> points) override {
    std::string call = "C";
    for (const gfx::Point& point : points) {
      call += text(point);
    }
    calls.push_back(call);
  }

  void iterate_close() override { calls.emplace_back("Z"); }

  void iterate_arc_to(float rx, float ry, float angle, bool large_arc,
                      bool counter_clock_wise, gfx::Point point) override {
    calls.push_back("A" + std::to_string(static_cast<int>(rx)) + "," +
                    std::to_string(static_cast<int>(ry)) + "," +
                    std::to_string(static_cast<int>(angle)) +
                    (large_arc ? ",large" : ",small") +
                    (counter_clock_wise ? ",ccw" : ",cw") + text(point));
  }

 private:
  static std::string text(gfx::Point point) {
    return "(" + std::to_string(static_cast<int>(point.x)) + " " +
           std::to_string(static_cast<int>(point.y)) + ")";
  }
};

// The points of \a path flattened finely, all contours.
std::vector<gfx::Point> flattened(const gfx::Path& path) {
  std::vector<gfx::Point> points;
  for (const gfx::Path::Polyline& line : path.flatten(0.01F)) {
    points.insert(points.end(), line.points.begin(), line.points.end());
  }
  return points;
}

TEST(ShapeTest, StepsAreGroupedAsInHaiku) {
  // What is tested: A shape built with move_to(), three line_to(), two
  // cubic_to() (one from an array), close(), a second close(), two arc_to(),
  // move_to() twice and line_to(); its iteration; current_position(); copies,
  // add_shape(), move_from() and Clear().
  // Success criteria: Haiku's grouping: the lines after a move_to() come in
  // one iterate_line_to() of three points, the two curves in one
  // iterate_cubic_to() of six; the second close() is dropped; each arc is
  // its own iterate_arc_to() with its radii, angle and flags; a move_to()
  // right after a move_to() replaces it. The current position is the last
  // point. A copy is equal; add_shape() appends; move_from() empties the
  // other shape; Clear() leaves nothing.
  // Why it matters: Haiku code walks shapes with ShapeIterator (Icon-O-
  // Matic, WebPositive); the steps must come as in Haiku.
  //
  // Given
  gfx::Shape shape;
  const std::array<gfx::Point, 3> curve = {{{40, 0}, {50, 10}, {40, 20}}};

  // When
  shape.move_to({0, 0});
  shape.line_to({10, 0});
  shape.line_to({10, 10});
  shape.line_to({0, 10});
  shape.cubic_to({20, 0}, {30, 10}, {20, 20});
  shape.cubic_to(curve);
  shape.close();
  shape.close();
  shape.arc_to(5, 6, 1, true, false, {60, 0});
  shape.arc_to(7, 8, 0, false, true, {70, 0});
  shape.move_to({90, 90});
  shape.move_to({100, 100});
  shape.line_to({110, 100});
  RecordingIterator iterator;
  iterator.iterate(shape);
  const gfx::Point current = shape.current_position();
  gfx::Shape copy(shape);
  gfx::Shape appended;
  appended.move_to({1, 1});
  appended.add_shape(shape);
  gfx::Shape moved;
  moved.move_from(copy);

  // Then
  EXPECT_EQ(iterator.calls,
            (std::vector<std::string>{
                "M(0 0)", "L(10 0)(10 10)(0 10)",
                "C(20 0)(30 10)(20 20)(40 0)(50 10)(40 20)", "Z",
                "A5,6,1,large,cw(60 0)", "A7,8,0,small,ccw(70 0)", "M(100 100)",
                "L(110 100)"}));
  EXPECT_EQ(current, (gfx::Point{110, 100}));
  EXPECT_EQ(moved, shape);
  EXPECT_EQ(copy, gfx::Shape());
  EXPECT_NE(appended, shape);
  RecordingIterator appended_calls;
  appended_calls.iterate(appended);
  EXPECT_EQ(appended_calls.calls.size(), iterator.calls.size() + 1);
  shape.clear();
  EXPECT_EQ(shape, gfx::Shape());
  EXPECT_EQ(shape.current_position(), (gfx::Point{0, 0}));
  EXPECT_EQ(shape.bounds(), (gfx::Rect{0, 0, 0, 0}));
}

TEST(ShapeTest, AShapeCanBeAddedToItself) {
  // What is tested: add_shape() of a shape to itself (a move, two lines and
  // a curve), compared with adding a copy of it.
  // Success criteria: The shape has its steps twice, the same as with the
  // copy; iterating it gives every step twice.
  // Why it matters: vector::insert() must not read from the vector it
  // inserts into; a shape added to itself was undefined and could make
  // the iterator read beyond the points with libc++ or the MSVC STL.
  //
  // Given
  gfx::Shape shape;
  shape.move_to({0, 0});
  shape.line_to({10, 0});
  shape.line_to({10, 10});
  shape.cubic_to({20, 0}, {30, 10}, {20, 20});
  gfx::Shape expected(shape);
  const gfx::Shape copy(shape);
  expected.add_shape(copy);
  RecordingIterator once;
  once.iterate(shape);

  // When
  shape.add_shape(shape);

  // Then
  EXPECT_EQ(shape, expected);
  RecordingIterator twice;
  twice.iterate(shape);
  EXPECT_EQ(twice.calls.size(), 2 * once.calls.size());
}

TEST(ShapeTest, ArcsBecomeBezierCurves) {
  // What is tested: Arcs from (0, 0) to (20, 0) of radius 10, clockwise
  // and counterclockwise; the small and the large arc of radius 20; one of
  // radius 1 (too small); one of radius 0; one to its own start; an
  // ellipse of radii 10 and 5 turned by a quarter turn from (0, 0) to
  // (0, 20); an arc as the first step; the bounds of a shape with an arc.
  // Success criteria: As SVG's elliptical arcs (AGG's arc_to() in Haiku's
  // app_server): the clockwise half circle passes the top (y −10), the
  // counterclockwise one the bottom, all points 10 from the center
  // (10, 0). The large arc of radius 20 reaches far beyond the small one
  // (y +37.3 against y −2.7). The too small radius is scaled up to a half
  // circle; radius 0 is a straight line; an arc to its own start adds
  // nothing. The turned ellipse bulges 5 sideways. A first arc only moves
  // to its end. bounds() covers the curve's control points, not the arc's
  // radii (Haiku counted them as points).
  // Why it matters: Haiku's shapes keep arcs as parameters; they must
  // look the same when drawn as Bézier curves.
  //
  // Given
  const auto arc = [](float rx, float ry, float angle, bool large, bool ccw,
                      gfx::Point to) {
    gfx::Shape shape;
    shape.move_to({0, 0});
    shape.arc_to(rx, ry, angle, large, ccw, to);
    return shape.to_path();
  };
  const auto extreme_y = [](const gfx::Path& path, bool lowest) {
    const std::vector<gfx::Point> points = flattened(path);
    float y = points.front().y;
    for (const gfx::Point& point : points) {
      y = lowest ? std::min(y, point.y) : std::max(y, point.y);
    }
    return y;
  };

  // When
  const gfx::Path clockwise = arc(10, 10, 0, false, false, {20, 0});
  const gfx::Path counter = arc(10, 10, 0, false, true, {20, 0});
  const gfx::Path small = arc(20, 20, 0, false, true, {20, 0});
  const gfx::Path large = arc(20, 20, 0, true, true, {20, 0});
  const gfx::Path too_small = arc(1, 1, 0, false, false, {20, 0});
  const gfx::Path zero = arc(0, 5, 0, false, false, {20, 0});
  const gfx::Path same = arc(10, 10, 0, false, false, {0, 0});
  const gfx::Path turned =
      arc(10, 5, std::numbers::pi_v<float> / 2, false, false, {0, 20});
  gfx::Shape first;
  first.arc_to(10, 10, 0, false, false, {20, 0});
  gfx::Shape bounded;
  bounded.move_to({0, 0});
  bounded.arc_to(500, 500, 0, false, false, {20, 0});

  // Then
  EXPECT_NEAR(extreme_y(clockwise, true), -10, 0.01F);
  EXPECT_NEAR(extreme_y(clockwise, false), 0, 0.01F);
  EXPECT_NEAR(extreme_y(counter, false), 10, 0.01F);
  for (const gfx::Point& point : flattened(clockwise)) {
    EXPECT_NEAR(std::hypot(point.x - 10, point.y), 10, 0.02F);
  }
  EXPECT_NEAR(extreme_y(small, false), 2.68F, 0.02F);
  EXPECT_NEAR(extreme_y(large, false), 37.32F, 0.02F);
  EXPECT_NEAR(extreme_y(too_small, true), -10, 0.01F);
  EXPECT_EQ(
      std::vector<gfx::PathVerb>(zero.verbs().begin(), zero.verbs().end()),
      (std::vector<gfx::PathVerb>{gfx::PathVerb::move, gfx::PathVerb::line}));
  EXPECT_EQ(same.verbs().size(), 1U);
  float sideways = 0;
  for (const gfx::Point& point : flattened(turned)) {
    sideways = std::max(sideways, std::fabs(point.x));
  }
  EXPECT_NEAR(sideways, 5, 0.01F);
  EXPECT_EQ(flattened(turned).back(), (gfx::Point{0, 20}));
  EXPECT_EQ(first.to_path().points().size(), 1U);
  EXPECT_EQ(first.to_path().points()[0], (gfx::Point{20, 0}));
  EXPECT_LT(bounded.bounds().height(), 10);
  EXPECT_EQ(bounded.bounds().x0, 0);
}

TEST(PolygonTest, PointsFrameMappingAndPath) {
  // What is tested: A polygon of three points, one more added; an empty
  // span added; its frame; map_to() from (0, 0, 10, 10) to (100, 50, 120,
  // 60), and from a source of no height; to_path() closed and open; a
  // polygon of one point.
  // Success criteria: Four points in order, the frame around them. map_to()
  // scales by 2 and 1 and moves by (100, 50); an axis of no source size
  // maps to the destination's start. to_path() is a closed or an open
  // contour of the points; one point gives no path.
  // Why it matters: Haiku programs draw polygons (FillPolygon()); here
  // through the Canvas as paths.
  //
  // Given
  const std::vector<gfx::Point> three = {{0, 0}, {10, 0}, {10, 10}};
  const std::vector<gfx::Point> fourth = {{0, 10}};
  gfx::Polygon polygon(three);

  // When
  polygon.add_points(fourth);
  polygon.add_points({});
  const gfx::Rect frame = polygon.bounds();
  gfx::Polygon mapped = polygon;
  mapped.map_to({0, 0, 10, 10}, {100, 50, 120, 60});
  gfx::Polygon flat = polygon;
  flat.map_to({0, 5, 10, 5}, {0, 30, 10, 40});
  const gfx::Path closed = polygon.to_path();
  const gfx::Path open = polygon.to_path(false);
  const gfx::Polygon single(fourth);

  // Then
  EXPECT_EQ(polygon.count_points(), 4);
  EXPECT_EQ(polygon.points()[3], (gfx::Point{0, 10}));
  EXPECT_EQ(frame, (gfx::Rect{0, 0, 10, 10}));
  EXPECT_EQ(mapped.points()[2], (gfx::Point{120, 60}));
  EXPECT_EQ(mapped.bounds(), (gfx::Rect{100, 50, 120, 60}));
  EXPECT_EQ(flat.points()[2], (gfx::Point{10, 30}));
  EXPECT_EQ(closed.verbs().back(), gfx::PathVerb::close);
  EXPECT_EQ(closed.points().size(), 4U);
  EXPECT_EQ(open.verbs().back(), gfx::PathVerb::line);
  EXPECT_TRUE(single.to_path().is_empty());
  EXPECT_EQ(gfx::Polygon().bounds(), (gfx::Rect{0, 0, 0, 0}));
  EXPECT_EQ(gfx::Polygon(three), gfx::Polygon(three));
}

TEST(PolygonTest, APolygonMayAppendItsOwnPoints) {
  // What is tested: add_points() with the first two points of the
  // polygon's own points(), on a polygon of three points whose storage is
  // full, and once more on one with room to spare.
  // Success criteria: No freed memory is touched (the address sanitizer
  // tells). Each polygon has five points: its three, then copies of its
  // first two.
  // Why it matters: points() hands out a span into the polygon, and
  // repeating a part of the outline is an ordinary use of it. add_points()
  // gave that span to the vector's insert(), which must not be given a
  // range of the vector itself: it is undefined behavior, and when the
  // vector grows, the range lies in the storage it has just freed.
  //
  // Given
  const std::vector<gfx::Point> three = {{0, 0}, {10, 0}, {10, 10}};
  const std::vector<gfx::Point> expected = {
      {0, 0}, {10, 0}, {10, 10}, {0, 0}, {10, 0}};
  gfx::Polygon full(three);
  gfx::Polygon roomy;
  for (int i = 0; i < 64; i++) {
    roomy.add_points(three);
  }
  gfx::Polygon reference = roomy;
  reference.add_points(std::span<const gfx::Point>(three).first(2));

  // When
  full.add_points(full.points().first(2));
  roomy.add_points(roomy.points().first(2));

  // Then
  ASSERT_EQ(full.count_points(), 5);
  EXPECT_TRUE(std::ranges::equal(full.points(), expected));
  EXPECT_EQ(roomy, reference);
}

}  // namespace
