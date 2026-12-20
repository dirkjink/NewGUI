/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/rect.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <type_traits>

namespace {

using ngui::gfx::IntRect;
using ngui::gfx::Rect;

static_assert(std::is_aggregate_v<IntRect>);
static_assert(std::is_trivially_copyable_v<IntRect>);

TEST(IntRectTest, HalfOpenLikeRect) {
  // What is tested: Width, height, emptiness and the conversion to Rect.
  // Success criteria: IntRect{0, 0, 10, 10} is 10 × 10; zero-width and
  // inverted rectangles are empty; to_rect() keeps every edge.
  // Why it matters: The clip region and the Canvas exchange rectangles in
  // both types; they must agree on the half-open model.
  //
  // When / Then
  static_assert((IntRect{.x0 = 0, .y0 = 0, .x1 = 10, .y1 = 10}).width() == 10);
  static_assert((IntRect{.x0 = 0, .y0 = 0, .x1 = 10, .y1 = 10}).height() == 10);
  static_assert((IntRect{.x0 = 3, .y0 = 3, .x1 = 3, .y1 = 9}).is_empty());
  static_assert((IntRect{.x0 = 5, .y0 = 5, .x1 = 1, .y1 = 1}).is_empty());
  static_assert(!(IntRect{.x0 = 0, .y0 = 0, .x1 = 1, .y1 = 1}).is_empty());
  static_assert((IntRect{.x0 = -2, .y0 = 1, .x1 = 4, .y1 = 7}).to_rect() ==
                Rect{-2, 1, 4, 7});
}

TEST(IntRectTest, ContainsIntersectsAndCombinesAsRect) {
  // What is tested: contains() of pixels inside and on the right and bottom
  // edges, of a rectangle inside, of one reaching out and of an empty one;
  // intersects() of overlapping, touching and empty rectangles; & and | of
  // overlapping, apart and empty rectangles.
  // Success criteria: As Rect's: the right and bottom edges are outside;
  // an empty rectangle is contained; touching rectangles do not intersect;
  // & gives the common part (empty if apart), | the bounding rectangle,
  // leaving an empty operand out.
  // Why it matters: IntRect is the rectangle of Region and the clip; it
  // lacked the operations of Rect (API consistency analysis
  // 2026-12-16T15-02-14, finding 81).
  //
  // When / Then
  constexpr IntRect square{.x0 = 0, .y0 = 0, .x1 = 10, .y1 = 10};
  constexpr IntRect overlap{.x0 = 5, .y0 = 5, .x1 = 15, .y1 = 15};
  constexpr IntRect apart{.x0 = 20, .y0 = 0, .x1 = 30, .y1 = 10};
  constexpr IntRect empty{.x0 = 3, .y0 = 3, .x1 = 3, .y1 = 3};
  static_assert(square.contains(0, 0));
  static_assert(square.contains(9, 9));
  static_assert(!square.contains(10, 5));
  static_assert(!square.contains(5, 10));
  static_assert(square.contains(IntRect{.x0 = 2, .y0 = 2, .x1 = 10, .y1 = 10}));
  static_assert(!square.contains(overlap));
  static_assert(square.contains(empty));
  static_assert(square.intersects(overlap));
  static_assert(
      !square.intersects(IntRect{.x0 = 10, .y0 = 0, .x1 = 20, .y1 = 10}));
  static_assert(!square.intersects(empty));
  static_assert((square & overlap) ==
                IntRect{.x0 = 5, .y0 = 5, .x1 = 10, .y1 = 10});
  static_assert((square & apart).is_empty());
  static_assert((square | apart) ==
                IntRect{.x0 = 0, .y0 = 0, .x1 = 30, .y1 = 10});
  static_assert((square | empty) == square);
  static_assert((empty | square) == square);
}

TEST(IntRectTest, RoundedFromFollowsTheClipRule) {
  // What is tested: rounded_from() for fractional, negative, huge and NaN
  // edges.
  // Success criteria: Edges are rounded with floor(v + 0.5); values beyond
  // ±2^30 are clamped; a NaN edge gives the empty rectangle {0, 0, 0, 0}.
  // Why it matters: clip_rect() rounds this way after the translation
  // (specification 7); without the clamp a huge float would overflow int32,
  // which is undefined behavior.
  //
  // Given
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float huge = 1e20F;

  // When / Then
  EXPECT_EQ(IntRect::rounded_from(Rect{0.5F, -0.5F, 9.49F, 9.5F}),
            (IntRect{1, 0, 9, 10}));
  EXPECT_EQ(IntRect::rounded_from(Rect{-huge, 0, huge, 1}),
            (IntRect{-(1 << 30), 0, 1 << 30, 1}));
  EXPECT_EQ(IntRect::rounded_from(Rect{0, nan, 1, 1}), (IntRect{0, 0, 0, 0}));
}

TEST(IntRectTest, RoundedFromKeepsWholeEdgesBeyondFloatsHalves) {
  // What is tested: rounded_from() of rectangles one pixel wide at
  // 8 388 609 and at -8 388 610, where a float has no halves any more, and
  // of the last halves a float has, 8 388 607.5 and -8 388 607.5.
  // Success criteria: The whole edges stay as they are, so each rectangle
  // is one pixel wide; the halves round up, to 8 388 608 and -8 388 607.
  // Why it matters: From 2^23 on, a float steps by one, so the sum v + 0.5
  // of the rule floor(v + 0.5) cannot be told and is rounded to the even
  // neighbor before floor() sees it: an odd edge moved up by one pixel and
  // a clip rectangle one pixel wide became empty.
  //
  // Given
  const Rect right{8388609.0F, 0, 8388610.0F, 1};
  const Rect left{-8388610.0F, 0, -8388609.0F, 1};

  // When
  const IntRect rounded_right = IntRect::rounded_from(right);
  const IntRect rounded_left = IntRect::rounded_from(left);
  const IntRect halves =
      IntRect::rounded_from(Rect{-8388607.5F, 0, 8388607.5F, 1});

  // Then
  EXPECT_EQ(rounded_right, (IntRect{8388609, 0, 8388610, 1}));
  EXPECT_EQ(rounded_left, (IntRect{-8388610, 0, -8388609, 1}));
  EXPECT_EQ(halves, (IntRect{-8388607, 0, 8388608, 1}));
}

TEST(IntRectTest, WidthAndHeightStayWithinInt32) {
  // What is tested: width() and height() of the rectangle rounded_from()
  // gives for edges beyond ±2^30 (it reaches from -2^30 to 2^30), of a
  // rectangle from the smallest to the largest std::int32_t, and of that
  // one reversed.
  // Success criteria: The first two are the largest std::int32_t (the
  // true 2^31 and 2^32 - 1 do not fit), the reversed one the smallest; an
  // ordinary rectangle keeps x1 - x0 and y1 - y0.
  // Why it matters: The clamp of rounded_from() alone does not keep the
  // width within 32 bits, and a signed overflow is undefined behavior;
  // the presenter hands widths to the window system.
  //
  // Given
  const float huge = 1e20F;
  const std::int32_t smallest = std::numeric_limits<std::int32_t>::min();
  const std::int32_t largest = std::numeric_limits<std::int32_t>::max();
  const IntRect clamped = IntRect::rounded_from(Rect{-huge, -huge, huge, huge});
  const IntRect whole{
      .x0 = smallest, .y0 = smallest, .x1 = largest, .y1 = largest};
  const IntRect reversed{
      .x0 = largest, .y0 = largest, .x1 = smallest, .y1 = smallest};

  // When / Then
  EXPECT_EQ(clamped.width(), largest);
  EXPECT_EQ(clamped.height(), largest);
  EXPECT_EQ(whole.width(), largest);
  EXPECT_EQ(whole.height(), largest);
  EXPECT_EQ(reversed.width(), smallest);
  EXPECT_EQ(reversed.height(), smallest);
  EXPECT_EQ((IntRect{.x0 = -3, .y0 = 2, .x1 = 7, .y1 = 4}).width(), 10);
  EXPECT_EQ((IntRect{.x0 = -3, .y0 = 2, .x1 = 7, .y1 = 4}).height(), 2);
  static_assert((IntRect{.x0 = 0, .y0 = 0, .x1 = 9, .y1 = 9}).width() == 9);
}

}  // namespace
