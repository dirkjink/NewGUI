/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/look/private/brightness.hpp>

#include <libngui/gfx/color.hpp>

#include <gtest/gtest.h>

#include <limits>

using namespace ngui;

TEST(BrightnessTest, DisabledColorsAreMixedAsInHaiku) {
  // What is tested: disable_color() of black on white, of white on black, of
  // a color on itself, and of colors with alpha.
  // Success criteria: Each component moves by 185/255 of the way to the
  // background, computed on 8-bit components and cut off towards the color
  // it starts from; alpha is mixed the same way.
  // Why it matters: Disabled text fields take their colors from it. Computed
  // with floating-point colors a shade could differ by one from Haiku's, and
  // from the snapshots of the looks.
  //
  // Given
  const gfx::Color black = gfx::Color::from_rgba8(0, 0, 0);
  const gfx::Color white = gfx::Color::from_rgba8(255, 255, 255);
  const gfx::Color panel = gfx::Color::from_rgba8(216, 216, 216);
  const gfx::Color clear = gfx::Color::from_rgba8(216, 216, 216, 0);

  // When
  const gfx::Color text = look::details::disable_color(black, white);
  const gfx::Color light = look::details::disable_color(white, black);
  const gfx::Color same = look::details::disable_color(panel, panel);
  const gfx::Color field = look::details::disable_color(panel, white);
  const gfx::Color faded = look::details::disable_color(panel, clear);

  // Then
  EXPECT_EQ(text, gfx::Color::from_rgba8(185, 185, 185));
  EXPECT_EQ(light, gfx::Color::from_rgba8(70, 70, 70));
  EXPECT_EQ(same, panel);
  // 39 * 185 / 255 = 28.3
  EXPECT_EQ(field, gfx::Color::from_rgba8(244, 244, 244));
  EXPECT_EQ(faded, gfx::Color::from_rgba8(216, 216, 216, 70));
}

TEST(BrightnessTest, TheSumOfTheComponentsDecidesWhatIsLight) {
  // What is tested: is_light_by_sum() of a gray of 128, of the next lighter
  // color, of a saturated yellow and blue, and of a color with a component
  // that is not a number.
  // Success criteria: Light is what adds up to more than 384: the color just
  // above the gray and yellow, not the gray itself and not blue; a component
  // that is not a number counts as 0.
  // Why it matters: Lists and menus darken the text of a disabled item on
  // this answer and lighten it otherwise. The wrong one makes the text of
  // disabled items vanish in the background.
  //
  // Given
  const gfx::Color gray = gfx::Color::from_rgba8(128, 128, 128);
  const gfx::Color above = gfx::Color::from_rgba8(128, 129, 128);
  const gfx::Color yellow = gfx::Color::from_rgba8(255, 255, 0);
  const gfx::Color blue = gfx::Color::from_rgba8(0, 0, 255);
  gfx::Color broken = gfx::Color::from_rgba8(0, 200, 184);
  broken.r = std::numeric_limits<float>::quiet_NaN();

  // When
  using look::details::is_light_by_sum;

  // Then
  EXPECT_FALSE(is_light_by_sum(gray));
  EXPECT_TRUE(is_light_by_sum(above));
  EXPECT_TRUE(is_light_by_sum(yellow));
  EXPECT_FALSE(is_light_by_sum(blue));
  EXPECT_FALSE(is_light_by_sum(broken));
}

TEST(BrightnessTest, OneStepLighterStopsAtWhite) {
  // What is tested: one_lighter() of a gray, and of a color with components of
  // 255 and with alpha.
  // Success criteria: Every component is one more, 255 stays 255, alpha stays.
  // Why it matters: The look Be lightens the face of buttons this way. If 255
  // went on to 0, as in Haiku, a button on a white background would be black.
  //
  // Given
  const gfx::Color gray = gfx::Color::from_rgba8(231, 231, 231);
  const gfx::Color yellow = gfx::Color::from_rgba8(255, 254, 0, 128);

  // When
  const gfx::Color lighter_gray = look::details::one_lighter(gray);
  const gfx::Color lighter_yellow = look::details::one_lighter(yellow);

  // Then
  EXPECT_EQ(lighter_gray, gfx::Color::from_rgba8(232, 232, 232));
  EXPECT_EQ(lighter_yellow, gfx::Color::from_rgba8(255, 255, 1, 128));
}
