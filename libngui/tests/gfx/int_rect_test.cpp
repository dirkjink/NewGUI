/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/rect.hpp>

#include <limits>
#include <type_traits>

#include <gtest/gtest.h>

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

}  // namespace
