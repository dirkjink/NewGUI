/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "skia/rendered.hpp"
#include "support/rendered_with.hpp"
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/look/private/pixel_drawing.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdlib>

namespace {

using namespace ngui;
using namespace ngui::test;

// The color of row \a row of \a rows in Haiku's vertical gradient from
// \a from to \a to (Painter::_MakeGradient() for two stops at 0 and 255):
// the first row is a step away from \a from, the last row is \a to.
int haiku_channel(int from, int to, int row, int rows) {
  const float f = static_cast<float>(rows - 1 - row) / static_cast<float>(rows);
  return static_cast<int>(std::floor((static_cast<float>(from) * f) +
                                     (static_cast<float>(to) * (1 - f)) +
                                     0.5F));
}

TEST(PixelDrawingSkiaTest, VerticalGradientRowsAreHaikus) {
  // What is tested: fill_gradient() on 4 × 10 pixels from red in row 0 to blue
  // in row 9, rendered by Skia, read row by row.
  // Success criteria: Each of the 10 rows has the color Haiku's app_server
  // gives it, within 1 per channel: row 0 is (230 0 26), row 9 is blue.
  // Why it matters: The Haiku look fills every button and bar with such
  // gradients; its shades are Haiku's only if every row has the right color,
  // not just the first and the last.
  //
  // Given
  const auto stops = std::to_array<gfx::GradientStop>(
      {{.offset = 0, .color = gfx::Color::from_rgba8(255, 0, 0)},
       {.offset = 1, .color = gfx::Color::from_rgba8(0, 0, 255)}});
  gfx::Canvas canvas({0, 0, 4, 10});
  look::details::fill_gradient(canvas, {0, 0, 4, 10}, {0, 0}, {0, 9}, stops);

  // When
  const Rendered rendered(canvas.finish(), {4, 10});

  // Then
  for (int row = 0; row < 10; row++) {
    const Rgba pixel = rendered.at(2, row);
    EXPECT_LE(std::abs(pixel.r - haiku_channel(255, 0, row, 10)), 1)
        << "row " << row;
    EXPECT_EQ(pixel.g, 0) << "row " << row;
    EXPECT_LE(std::abs(pixel.b - haiku_channel(0, 255, row, 10)), 1)
        << "row " << row;
  }
  EXPECT_EQ(haiku_channel(255, 0, 0, 10), 230);
  EXPECT_EQ(rendered.at(2, 9), opaque_blue);
}

}  // namespace
