/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/paint.hpp>

#include <gtest/gtest.h>

#include <limits>
#include <type_traits>

namespace {

using ngui::gfx::Color;
using ngui::gfx::LinearGradient;
using ngui::gfx::Paint;

static_assert(std::is_aggregate_v<Paint>);
static_assert(std::is_trivially_copyable_v<Paint>);

TEST(PaintTest, DefaultsFollowTheSpecification) {
  // What is tested: A default-constructed Paint.
  // Success criteria: Opaque black, no gradient, stroke width 1, butt caps,
  // miter joins, antialiasing on, and valid.
  // Why it matters: The defaults are part of the API (specification 8);
  // ported code that only sets a color relies on the rest.
  //
  // Given
  const Paint paint;

  // When / Then
  EXPECT_EQ(paint.color, (Color{0, 0, 0, 1}));
  EXPECT_FALSE(paint.gradient.has_value());
  EXPECT_EQ(paint.stroke_width, 1.0F);
  EXPECT_EQ(paint.cap, Paint::Cap::butt);
  EXPECT_EQ(paint.join, Paint::Join::miter);
  EXPECT_TRUE(paint.antialias);
  EXPECT_TRUE(paint.is_valid());
}

TEST(PaintTest, IsValidRejectsBadInput) {
  // What is tested: is_valid() with an invalid color, a negative, NaN and
  // zero stroke width, and an invalid gradient.
  // Success criteria: Only the zero width is valid, the others are not.
  // Why it matters: The Canvas discards operations whose Paint is invalid
  // (specification 6.2), deterministically on every backend.
  //
  // When / Then
  EXPECT_FALSE((Paint{.color = {1, 1, 1, 2}}).is_valid());
  EXPECT_FALSE((Paint{.stroke_width = -1}).is_valid());
  EXPECT_FALSE((Paint{.stroke_width = std::numeric_limits<float>::quiet_NaN()})
                   .is_valid());
  EXPECT_TRUE((Paint{.stroke_width = 0}).is_valid());
  EXPECT_FALSE(
      (Paint{.gradient = LinearGradient{{0, 0}, {1, 0}, {}, 1}}).is_valid());
}

TEST(PaintTest, CapsAndJoinsOutsideTheirEnumerationAreInvalid) {
  // What is tested: is_valid() of paints whose cap or join is a value no
  // enumerator has (only a cast makes one), and of every enumerator.
  // Success criteria: The enumerators are valid; the cast values are not.
  // Why it matters: The Canvas discards operations whose Paint is invalid
  // (specification 6.2); a list recorded with such a cap or join was one
  // that deserialize() refuses, and the backends switch over the values.
  //
  // Given
  // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): on purpose
  const auto no_cap = static_cast<Paint::Cap>(3);
  // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): on purpose
  const auto no_join = static_cast<Paint::Join>(3);
  // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): on purpose
  const auto far_join = static_cast<Paint::Join>(255);

  // When / Then
  EXPECT_TRUE((Paint{.cap = Paint::Cap::square}).is_valid());
  EXPECT_TRUE((Paint{.join = Paint::Join::bevel}).is_valid());
  EXPECT_FALSE((Paint{.cap = no_cap}).is_valid());
  EXPECT_FALSE((Paint{.join = no_join}).is_valid());
  EXPECT_FALSE((Paint{.join = far_join}).is_valid());
}

}  // namespace
