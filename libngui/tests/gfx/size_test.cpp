/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/size.hpp>

#include <gtest/gtest.h>

#include <limits>
#include <type_traits>

namespace {

using ngui::gfx::Size;

static_assert(std::is_trivially_default_constructible_v<Size>);
static_assert(std::is_standard_layout_v<Size>);
static_assert(std::is_trivially_copyable_v<Size>);

TEST(SizeTest, EmptyUnlessBothExtentsPositive) {
  // What is tested: is_empty() and is_finite() for positive, zero, negative and
  // NaN extents.
  // Success criteria: Only a size with two positive extents is non-empty; NaN
  // counts as empty and as not finite.
  // Why it matters: Size is the extent of a half-open rectangle; unlike
  // Haiku's BSize, Size{0, 0} covers no pixel at all.
  //
  // When / Then
  static_assert(!(Size{1, 1}).is_empty());
  static_assert((Size{0, 1}).is_empty());
  static_assert((Size{1, -1}).is_empty());
  EXPECT_TRUE((Size{std::numeric_limits<float>::quiet_NaN(), 1}).is_empty());
  EXPECT_FALSE((Size{std::numeric_limits<float>::quiet_NaN(), 1}).is_finite());
  EXPECT_TRUE((Size{2, 3}).is_finite());
}

}  // namespace
