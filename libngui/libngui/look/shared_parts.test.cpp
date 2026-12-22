/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/look/private/shared_parts.hpp>

#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>

using namespace ngui;

TEST(SharedPartsTest, ALabelThatIsTooLargeSticksOutAnIconDoesNot) {
  // What is tested: aligned_on() and aligned_in() at the right and the bottom,
  // for a box that fits the rectangle and for a larger one.
  // Success criteria: Both place the small box at the right bottom. The large
  // one begins left of and above the rectangle with aligned_on(), and at its
  // left top corner with aligned_in().
  // Why it matters: Labels are placed with the first, icons without a label
  // with the second, as in Haiku. Mixed up, a large icon in a small button
  // would lose its left top part instead of its right bottom one.
  //
  // Given
  const gfx::Rect rect{10, 20, 40, 40};
  const layout::Alignment right_bottom(layout::HorizontalAlignment::right,
                                       layout::VerticalAlignment::bottom);

  // When
  const gfx::Point small_on =
      look::details::aligned_on(rect, {8, 6}, right_bottom);
  const gfx::Point small_in =
      look::details::aligned_in(rect, {8, 6}, right_bottom);
  const gfx::Point large_on =
      look::details::aligned_on(rect, {50, 30}, right_bottom);
  const gfx::Point large_in =
      look::details::aligned_in(rect, {50, 30}, right_bottom);

  // Then
  EXPECT_EQ(small_on, gfx::Point(32, 34));
  EXPECT_EQ(small_in, gfx::Point(32, 34));
  EXPECT_EQ(large_on, gfx::Point(-10, 10));
  EXPECT_EQ(large_in, gfx::Point(10, 20));
}

TEST(SharedPartsTest, HashMarksAreAtLeastTwoAndAtMostOneForEachPixel) {
  // What is tested: hash_marks_along() a slider 30 x 8 for no, a few and the
  // largest number of marks, along both directions, and along a slider that is
  // infinitely long.
  // Success criteria: 2, the number itself, the pixels along the direction;
  // 65536 for the infinite one.
  // Why it matters: Every mark is two lines. A number from a computation must
  // not decide how long the window's thread draws (ADR-138).
  //
  // Given
  constexpr auto many = std::numeric_limits<std::int32_t>::max();
  const gfx::Rect slider{0, 0, 30, 8};
  const gfx::Rect endless{0, 0, std::numeric_limits<float>::infinity(), 8};
  constexpr auto horizontal = layout::Orientation::horizontal;

  // When
  const std::int32_t none =
      look::details::hash_marks_along(slider, 0, horizontal);
  const std::int32_t few =
      look::details::hash_marks_along(slider, 5, horizontal);
  const std::int32_t wide =
      look::details::hash_marks_along(slider, many, horizontal);
  const std::int32_t high = look::details::hash_marks_along(
      slider, many, layout::Orientation::vertical);
  const std::int32_t most =
      look::details::hash_marks_along(endless, many, horizontal);

  // Then
  EXPECT_EQ(none, 2);
  EXPECT_EQ(few, 5);
  EXPECT_EQ(wide, 30);
  EXPECT_EQ(high, 8);
  EXPECT_EQ(most, 65536);
}
