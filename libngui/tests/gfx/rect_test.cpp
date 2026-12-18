/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>

#include <gtest/gtest.h>

#include <limits>
#include <type_traits>

namespace {

using ngui::gfx::Point;
using ngui::gfx::Rect;
using ngui::gfx::Size;

static_assert(std::is_trivially_default_constructible_v<Rect>);
static_assert(std::is_trivially_copyable_v<Rect>);
static_assert(std::is_standard_layout_v<Rect>);

TEST(RectTest, ExtentIsHalfOpen) {
  // What is tested: Width, height and size of a rectangle against the
  // half-open model, including the rectangle Haiku writes as BRect(0, 0, 9, 9).
  // Success criteria: Rect{0, 0, 10, 10} is 10 × 10, from_size() builds the
  // same rectangle, and a one pixel rectangle is Rect{3, 4, 4, 5}.
  // Why it matters: The half-open model is the main semantic break from
  // Haiku (specification 4.1); every off-by-one in ported code shows up here
  // first.
  //
  // Given
  constexpr Rect rect = {0, 0, 10, 10};

  // When / Then
  static_assert(rect.width() == 10 && rect.height() == 10);
  EXPECT_EQ(rect.size(), (Size{10, 10}));
  EXPECT_EQ(Rect::from_size({0, 0}, {10, 10}), rect);
  EXPECT_EQ(Rect::from_size({3, 4}, {1, 1}), (Rect{3, 4, 4, 5}));
  EXPECT_EQ(rect.left_top(), (Point{0, 0}));
}

TEST(RectTest, EmptinessFollowsTheEdges) {
  // What is tested: is_empty() for proper, zero-width, inverted and NaN
  // rectangles.
  // Success criteria: Only a rectangle with x0 < x1 and y0 < y1 is non-empty;
  // a NaN edge makes it empty.
  // Why it matters: The Canvas drops operations on empty rectangles
  // (specification 4.1); a NaN that counted as non-empty would reach the
  // backends.
  //
  // When / Then
  const float nan = std::numeric_limits<float>::quiet_NaN();
  EXPECT_FALSE((Rect{0, 0, 1, 1}).is_empty());
  EXPECT_TRUE((Rect{0, 0, 0, 1}).is_empty());
  EXPECT_TRUE((Rect{0, 0, 1, 0}).is_empty());
  EXPECT_TRUE((Rect{5, 5, 1, 1}).is_empty());
  EXPECT_TRUE((Rect{0, 0, nan, 1}).is_empty());
  EXPECT_FALSE((Rect{0, 0, nan, 1}).is_finite());
  EXPECT_TRUE((Rect{0, 0, 1, 1}).is_finite());
}

TEST(RectTest, ContainsPointExcludesFarEdges) {
  // What is tested: contains(Point) at the four edges of a rectangle.
  // Success criteria: Points on the left and top edges are inside, points on
  // the right and bottom edges are outside.
  // Why it matters: This is the definition of half-open; with inclusive far
  // edges two adjacent rectangles would both claim the shared pixel row.
  //
  // Given
  constexpr Rect rect = {0, 0, 10, 10};

  // When / Then
  static_assert(rect.contains(Point{0, 0}));
  static_assert(rect.contains(Point{9.999F, 9.999F}));
  static_assert(!rect.contains(Point{10, 5}));
  static_assert(!rect.contains(Point{5, 10}));
  static_assert(!rect.contains(Point{-0.001F, 5}));
  static_assert(!(Rect{0, 0, 0, 0}).contains(Point{0, 0}));
}

TEST(RectTest, SetOperationsTreatTouchingAsDisjoint) {
  // What is tested: intersects(), operator& and contains(Rect) for
  // overlapping, touching and nested rectangles.
  // Success criteria: Overlapping rectangles intersect in their common part;
  // rectangles sharing only an edge do not intersect and their intersection is
  // empty; an empty rectangle is contained in every rectangle.
  // Why it matters: The clip region and the damage tracking are built from
  // these operations (specification 7); touching rectangles must tile the
  // plane without overlap.
  //
  // Given
  constexpr Rect left = {0, 0, 10, 10};
  constexpr Rect overlapping = {5, 5, 15, 15};
  constexpr Rect touching = {10, 0, 20, 10};

  // When / Then
  static_assert((left & overlapping) == Rect{5, 5, 10, 10});
  static_assert(left.intersects(overlapping) && overlapping.intersects(left));
  static_assert(!left.intersects(touching));
  static_assert((left & touching).is_empty());
  static_assert(left.contains(Rect{2, 2, 8, 8}));
  static_assert(left.contains(left));
  static_assert(!left.contains(overlapping));
  static_assert(left.contains(Rect{50, 50, 50, 50}));
  static_assert(!(Rect{0, 0, 0, 0}).intersects(left));
}

TEST(RectTest, UnionIgnoresEmptyOperands) {
  // What is tested: operator| with two proper rectangles and with an empty
  // operand far away from the other.
  // Success criteria: The union of two rectangles is their bounding box; an
  // empty operand leaves the other unchanged, wherever its coordinates are.
  // Why it matters: Haiku's BRect::operator| would stretch the result to the
  // coordinates of an invalid rectangle; accumulating damage from an empty
  // rectangle must not grow the area to repaint.
  //
  // Given
  constexpr Rect a = {0, 0, 10, 10};
  constexpr Rect b = {20, 5, 30, 8};
  constexpr Rect empty_far_away = {-100, -100, -200, -200};

  // When / Then
  static_assert((a | b) == Rect{0, 0, 30, 10});
  static_assert((a | empty_far_away) == a);
  static_assert((empty_far_away | a) == a);
}

TEST(RectTest, OffsetAndInsetKeepHaikuMeaning) {
  // What is tested: offset_by, offset_to and inset_by, in place and as the
  // *Copy variants.
  // Success criteria: Offsetting moves all edges, offset_to moves the left top
  // corner to the target, inset_by shrinks by the inset on each side; the
  // *Copy variants leave the original unchanged.
  // Why it matters: The names are taken over from BRect because the meaning
  // is the same (rule K5); ported code relies on in place versus copy.
  //
  // Given
  Rect rect = {0, 0, 10, 10};

  // When
  rect.offset_by(5, 5);
  rect.inset_by(1, 2);

  // Then
  EXPECT_EQ(rect, (Rect{6, 7, 14, 13}));
  rect.offset_to({0, 0});
  EXPECT_EQ(rect, (Rect{0, 0, 8, 6}));
  static_assert((Rect{0, 0, 10, 10}).offset_by_copy(Point{1, 2}) ==
                Rect{1, 2, 11, 12});
  static_assert((Rect{4, 4, 10, 10}).offset_to_copy({0, 0}) ==
                Rect{0, 0, 6, 6});
  static_assert((Rect{0, 0, 10, 10}).inset_by_copy(-1, -1) ==
                Rect{-1, -1, 11, 11});
}

TEST(RectTest, RoundedUsesFloorOfValuePlusHalf) {
  // What is tested: rounded() for positive, negative and exact .5 values.
  // Success criteria: Every edge becomes floor(v + 0.5): 0.5 rounds up to 1,
  // -0.5 rounds up to 0, -0.6 down to -1.
  // Why it matters: Clip rectangles and A1 primitives are rounded this way in
  // every backend (specification 4.4, 7); std::round would round -0.5 to -1
  // and shift negative edges by a pixel.
  //
  // When / Then
  EXPECT_EQ((Rect{0.5F, -0.5F, 2.49F, -0.6F}).rounded(), (Rect{1, 0, 2, -1}));
  EXPECT_EQ((Rect{1, 2, 3, 4}).rounded(), (Rect{1, 2, 3, 4}));
}

}  // namespace
