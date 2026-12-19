/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/shape.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <limits>
#include <span>
#include <utility>
#include <vector>

namespace {

using namespace ngui::gfx;

// An iterator that only counts the closes; everything else falls back to
// the empty defaults of ShapeIterator.
class CloseCounter : public ShapeIterator {
 public:
  void iterate_close() override { closes_++; }

  [[nodiscard]] int closes() const { return closes_; }

 private:
  int closes_ = 0;
};

// An iterator that adds contours to the shape it walks through when the
// first contour starts, and notes the steps it is called for with the sum
// of the coordinates they bring.
class GrowingIterator : public ShapeIterator {
 public:
  explicit GrowingIterator(Shape& shape) : shape_(shape) {}

  void iterate_move_to(Point point) override {
    steps_.push_back(point.x + point.y);
    if (steps_.size() == 1) {
      for (int i = 0; i < 64; i++) {
        const auto at = static_cast<float>(100 + i);
        shape_.move_to({at, at});
        shape_.line_to({at + 1, at});
      }
    }
  }

  void iterate_line_to(std::span<const Point> points) override {
    float sum = 0;
    for (const Point point : points) {
      sum += point.x + point.y;
    }
    steps_.push_back(sum);
  }

  void iterate_close() override { steps_.push_back(-1); }

  [[nodiscard]] const std::vector<float>& steps() const { return steps_; }

 private:
  Shape& shape_;
  std::vector<float> steps_;
};

TEST(ShapeEdgesTest, AHookThatChangesTheShapeEndsTheWalk) {
  // What is tested: ShapeIterator::iterate() over a shape of two contours
  // with an iterator whose first hook adds 64 contours to that shape.
  // Success criteria: Only that first hook is called, with the start of the
  // first contour; the shape has its 66 contours afterwards, and a second
  // walk goes through all of them.
  // Why it matters: iterate() takes the shape as constant, but a hook may
  // hold it otherwise. The steps and points the walk had in hand were freed
  // by the growth, and the next hooks got points read from freed memory.
  //
  // Given
  Shape shape;
  shape.move_to({1, 2});
  shape.line_to({10, 0});
  shape.line_to({10, 10});
  shape.close();
  shape.move_to({20, 20});
  shape.line_to({30, 20});
  shape.close();
  GrowingIterator growing(shape);

  // When
  growing.iterate(shape);
  CloseCounter counter;
  counter.iterate(shape);
  GrowingIterator again(shape);
  again.iterate(shape);

  // Then
  EXPECT_EQ(growing.steps(), std::vector<float>{3});
  EXPECT_EQ(counter.closes(), 2);
  // The second iterator grows the shape too, and ends as the first.
  EXPECT_EQ(again.steps(), std::vector<float>{3});
}

// The number of PathVerb::cubic in \a path.
std::size_t cubics(const Path& path) {
  std::size_t count = 0;
  for (const PathVerb verb : path.verbs()) {
    count += verb == PathVerb::cubic ? 1 : 0;
  }
  return count;
}

TEST(ShapeEdgesTest, AnIteratorMayIgnoreWhatItDoesNotNeed) {
  // What is tested: ShapeIterator::iterate() with an iterator that
  // overrides only iterate_close(), over a shape with a move, lines, a
  // curve, an arc and two contours.
  // Success criteria: The two closes arrive; the other steps go to the
  // empty defaults of ShapeIterator without effect.
  // Why it matters: Haiku's BShapeIterator lets a subclass override only
  // the steps it cares about (for instance to count contours).
  //
  // Given
  Shape shape;
  shape.move_to({0, 0});
  shape.line_to({10, 0});
  shape.cubic_to({10, 5}, {5, 10}, {0, 10});
  shape.arc_to(5, 5, 0, false, true, {0, 0});
  shape.close();
  shape.move_to({20, 20});
  shape.line_to({30, 20});
  shape.close();
  CloseCounter counter;

  // When
  counter.iterate(shape);

  // Then
  EXPECT_EQ(counter.closes(), 2);
}

TEST(ShapeEdgesTest, MovingAShapeTakesItsData) {
  // What is tested: The move constructor, move assignment and move
  // assignment to itself of a Shape.
  // Success criteria: The target equals the original, the source is
  // empty; a shape moved to itself keeps its data.
  // Why it matters: Shapes are handed around by value (BShape in a
  // BPicture, icons); a move must neither lose nor share the data.
  //
  // Given
  Shape original;
  original.move_to({0, 0});
  original.line_to({10, 0});
  original.line_to({10, 10});
  original.close();
  Shape source = original;
  Shape assigned_from = original;
  Shape assigned;

  // When
  const Shape constructed(std::move(source));
  assigned = std::move(assigned_from);
  Shape& alias = assigned;
  assigned = std::move(alias);
  // checks the moved-from state
  // NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
  const bool source_empty = source == Shape();
  const bool assigned_from_empty = assigned_from == Shape();
  // NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

  // Then
  EXPECT_EQ(constructed, original);
  EXPECT_EQ(assigned, original);
  EXPECT_TRUE(source_empty);
  EXPECT_TRUE(assigned_from_empty);
}

TEST(ShapeEdgesTest, ArcsThatCannotBeDrawnBecomeLines) {
  // What is tested: Shape::to_path() of arcs with a radius that is not
  // finite, an angle that is not finite, a zero vertical radius, radii too
  // small for the distance, and two arcs of the same kind in a row.
  // Success criteria: Arcs with a radius or angle that is not finite or a
  // zero radius become a straight line to their end (SVG 1.1, F.6.2);
  // radii too small are scaled up to a half ellipse of two curves
  // (F.6.6); the two arcs in a row each give their curves and end at
  // their target.
  // Why it matters: Shapes come from icons and from callers; an arc SVG
  // says to draw as a line or to scale must not disappear or produce NaN
  // points that the Canvas then drops.
  //
  // Given
  constexpr float infinity = std::numeric_limits<float>::infinity();
  const auto arc = [](float rx, float ry, float angle) {
    Shape shape;
    shape.move_to({0, 0});
    shape.arc_to(rx, ry, angle, false, false, {20, 0});
    return shape.to_path();
  };
  Shape twice;
  twice.move_to({0, 0});
  twice.arc_to(10, 10, 0, false, true, {20, 0});
  twice.arc_to(10, 10, 0, false, true, {40, 0});

  // When
  const Path infinite_radius = arc(infinity, 10, 0);
  const Path infinite_angle = arc(10, 10, infinity);
  const Path flat = arc(10, 0, 0);
  const Path scaled = arc(1, 1, 0);
  const Path two = twice.to_path();

  // Then
  for (const Path* line : {&infinite_radius, &infinite_angle, &flat}) {
    ASSERT_EQ(line->verbs().size(), 2U);
    EXPECT_EQ(line->verbs()[1], PathVerb::line);
    EXPECT_EQ(line->points().back(), (Point{20, 0}));
  }
  EXPECT_EQ(cubics(scaled), 2U);
  EXPECT_EQ(scaled.points().back(), (Point{20, 0}));
  EXPECT_EQ(cubics(two), 4U);
  EXPECT_EQ(two.points().back(), (Point{40, 0}));
  EXPECT_TRUE(scaled.is_finite());
  EXPECT_TRUE(two.is_finite());
}

}  // namespace
