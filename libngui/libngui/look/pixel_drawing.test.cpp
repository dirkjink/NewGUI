/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/look/private/pixel_drawing.hpp>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/paint.hpp>

#include <gtest/gtest.h>

#include <array>
#include <string>
#include <vector>

using namespace ngui;

TEST(PixelDrawingTest, FractionalCoordinatesMeanThePixelTheyLieIn) {
  // What is tested: fill_rect(), stroke_rect() and fill_pixel() with
  // fractional, also negative coordinates, recorded in a display list.
  // Success criteria: Every edge is rounded down: the rectangles are
  // {-3, 1, 4, 6} and {1, 1, 3, 3}, the pixel is {-2, 2, -1, 3}.
  // Why it matters: With a font that is not 12 points high, the resize knob
  // of a window frame has fractional edges. Unrounded they would be drawn as
  // blurred lines.
  //
  // Given
  const gfx::Color color = gfx::Color::from_rgba8(255, 0, 0);
  gfx::Canvas canvas({-10, -10, 10, 10});

  // When
  look::details::fill_rect(canvas, {-2.5F, 1.25F, 4.75F, 6.5F}, color);
  look::details::stroke_rect(canvas, {1.5F, 1.5F, 3.5F, 3.5F}, color);
  look::details::fill_pixel(canvas, {-1.5F, 2.5F}, color);
  const std::string drawn = gfx::dump_text(*canvas.finish());

  // Then
  EXPECT_NE(drawn.find("FillRect rect=[-3 1 4 6]"), std::string::npos) << drawn;
  EXPECT_NE(drawn.find("StrokeRect rect=[1 1 3 3]"), std::string::npos)
      << drawn;
  EXPECT_NE(drawn.find("FillRect rect=[-2 2 -1 3]"), std::string::npos)
      << drawn;
}

TEST(PixelDrawingTest, AGradientStraightDownGivesEveryRowOneColor) {
  // What is tested: fill_gradient() from pixel row 2 down to row 6, and one
  // from the pixel (1, 2) to the pixel (5, 6).
  // Success criteria: The first runs from 1.5 to 6.5, so that the centers of
  // the first and the last row are half a pixel inside it; the second keeps
  // its points.
  // Why it matters: Haiku fills vertical gradients row by row and others by
  // their points. The tabs of the window frames would be a shade off in every
  // row otherwise.
  //
  // Given
  const auto stops = std::to_array<gfx::GradientStop>(
      {{.offset = 0, .color = gfx::Color::from_rgba8(255, 255, 255)},
       {.offset = 1, .color = gfx::Color::from_rgba8(0, 0, 0)}});
  gfx::Canvas canvas({0, 0, 10, 10});

  // When
  look::details::fill_gradient(canvas, {1, 2, 6, 7}, {1, 2}, {1, 6}, stops);
  look::details::fill_gradient(canvas, {1, 2, 6, 7}, {1, 2}, {5, 6}, stops);
  const std::string drawn = gfx::dump_text(*canvas.finish());

  // Then
  EXPECT_NE(drawn.find("gradient=(1 1.5)->(1 6.5)"), std::string::npos)
      << drawn;
  EXPECT_NE(drawn.find("gradient=(1 2)->(5 6)"), std::string::npos) << drawn;
}

TEST(PixelDrawingTest, AGradientOfOneColorIsThatColor) {
  // What is tested: gradient_paint() with two stops of one color, with two
  // colors, without stops and with stops out of order.
  // Success criteria: One color gives a paint of that color without a
  // gradient, two give a gradient; the two that cannot be drawn give nullopt.
  // Why it matters: Many surfaces of the look Flat go from a color to the same
  // color. As a gradient they cost a shader each in the backend.
  //
  // Given
  const gfx::Color red = gfx::Color::from_rgba8(255, 0, 0);
  const gfx::Color blue = gfx::Color::from_rgba8(0, 0, 255);
  const auto paint_of = [](const std::vector<gfx::GradientStop>& stops) {
    return look::details::gradient_paint({0, 0}, {0, 9}, stops);
  };

  // When
  const auto solid =
      paint_of({{.offset = 0, .color = red}, {.offset = 1, .color = red}});
  const auto gradient =
      paint_of({{.offset = 0, .color = red}, {.offset = 1, .color = blue}});
  const auto none = paint_of({});
  const auto reversed =
      paint_of({{.offset = 1, .color = red}, {.offset = 0, .color = blue}});

  // Then
  EXPECT_TRUE(solid.has_value());
  EXPECT_EQ(solid.value_or(gfx::Paint{}).color, red);
  EXPECT_FALSE(solid.value_or(gfx::Paint{}).gradient.has_value());
  EXPECT_TRUE(gradient.value_or(gfx::Paint{}).gradient.has_value());
  EXPECT_FALSE(none.has_value());
  EXPECT_FALSE(reversed.has_value());
}
