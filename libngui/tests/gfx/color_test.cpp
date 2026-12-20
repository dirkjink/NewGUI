/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/color.hpp>

#include <gtest/gtest.h>

#include <limits>
#include <optional>
#include <type_traits>

namespace {

using ngui::gfx::Color;

static_assert(std::is_trivially_default_constructible_v<Color>);
static_assert(std::is_standard_layout_v<Color>);
static_assert(std::is_trivially_copyable_v<Color>);

TEST(ColorTest, FromRgba8DividesBy255) {
  // What is tested: The conversion of 8-bit components, as in Haiku's
  // rgb_color, to float components.
  // Success criteria: 0 becomes 0, 255 becomes 1, 51 becomes 0.2, and the
  // alpha defaults to opaque.
  // Why it matters: Every color of the ported looks goes through this
  // conversion; a different divisor would shift all of them.
  //
  // When / Then
  static_assert(Color::from_rgba8(0, 255, 51) ==
                Color{0.0F, 1.0F, 51 / 255.0F, 1.0F});
  static_assert(Color::from_rgba8(0, 0, 0, 0).a == 0.0F);
  EXPECT_FLOAT_EQ(Color::from_rgba8(51, 0, 0).r, 0.2F);
}

TEST(ColorTest, IsValidRequiresUnitRange) {
  // What is tested: is_valid() for components inside, at the bounds of and
  // outside [0, 1], and for NaN.
  // Success criteria: 0 and 1 are valid; -0.01, 1.01 and NaN are not.
  // Why it matters: Colors are not premultiplied and must stay in [0, 1]
  // (specification 4.3); the Canvas uses this check to reject bad input.
  //
  // When / Then
  EXPECT_TRUE((Color{0, 0, 0, 0}).is_valid());
  EXPECT_TRUE((Color{1, 1, 1, 1}).is_valid());
  EXPECT_FALSE((Color{-0.01F, 0, 0, 1}).is_valid());
  EXPECT_FALSE((Color{0, 1.01F, 0, 1}).is_valid());
  EXPECT_FALSE(
      (Color{0, 0, std::numeric_limits<float>::quiet_NaN(), 1}).is_valid());
  static_assert((Color{0.1F, 0.2F, 0.3F, 1}).with_alpha(0.5F) ==
                Color{0.1F, 0.2F, 0.3F, 0.5F});
}

TEST(ColorTest, NormalizedBringsTheComponentsIntoTheirRange) {
  // What is tested: normalized() of a valid color, of one with components
  // below 0 and above 1 (infinite ones too), and of colors with a
  // component that is not a number.
  // Success criteria: The valid color is unchanged; the others are clamped
  // to [0, 1] and valid; a NaN component gives std::nullopt.
  // Why it matters: Views and palettes keep only colors the looks can
  // turn into bytes; NaN has no nearest color, so the caller keeps what
  // it had.
  //
  // Given
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float infinity = std::numeric_limits<float>::infinity();

  // When / Then
  EXPECT_EQ((Color{0.1F, 0.2F, 0.3F, 1}).normalized(),
            (Color{0.1F, 0.2F, 0.3F, 1}));
  EXPECT_EQ((Color{-0.5F, 1.5F, infinity, -infinity}).normalized(),
            (Color{0, 1, 1, 0}));
  EXPECT_EQ((Color{nan, 0, 0, 1}).normalized(), std::nullopt);
  EXPECT_EQ((Color{0, 0, 0, nan}).normalized(), std::nullopt);
}

}  // namespace
