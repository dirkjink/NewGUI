/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/private/pixel_line.hpp>

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/private/axis_line.hpp>
#include <libngui/gfx/rect.hpp>

#include <gtest/gtest.h>

using namespace ngui::gfx;

TEST(PixelLineTest, ItCoversTheFirstAndTheLastPixel) {
  // What is tested: The rectangles that backends fill for pixel_line(): a
  // horizontal line, a vertical one from bottom to top, one of a single
  // pixel, and one whose points lie within pixels, a negative one included.
  // Success criteria: Each rectangle is one pixel thick and holds the first
  // and the last pixel whole.
  // Why it matters: The controls name the pixels of their lines, as Haiku's
  // do. A line that ends half a pixel early or late shows gaps in the frames
  // that are made of lines, or blurred edges.
  //
  // Given
  const Color color = Color::from_rgba8(1, 2, 3);
  const auto covered = [&color](Point first, Point last) {
    return details::axis_line_rect(details::pixel_line(first, last, color),
                                   Paint::Cap::square, 1);
  };

  // When
  const auto horizontal = covered({2, 5}, {9, 5});
  const auto vertical = covered({4, 8}, {4, 3});
  const auto single = covered({7, 7}, {7, 7});
  const auto within = covered({-1.5F, 2.75F}, {3.9F, 2.25F});

  // Then
  EXPECT_EQ(horizontal, (Rect{2, 5, 10, 6}));
  EXPECT_EQ(vertical, (Rect{4, 3, 5, 9}));
  EXPECT_EQ(single, (Rect{7, 7, 8, 8}));
  EXPECT_EQ(within, (Rect{-2, 2, 4, 3}));
  EXPECT_EQ(details::pixel_line({0, 0}, {1, 0}, color).color, color);
}
