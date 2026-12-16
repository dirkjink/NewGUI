/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/gradient.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <cstdlib>

#include "skia/rendered.hpp"
#include "support/fixed_text_system.hpp"
#include "support/rendered_with.hpp"

namespace {

using namespace ngui;
using namespace ngui::compat;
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

TEST(CompatSkiaTest, VerticalGradientRowsAreHaikus) {
  // What is tested: fill_rect() of Rect(0, 0, 3, 9) with a gradient from
  // red at row 0 to blue at row 9 through the compatibility layer, rendered
  // by Skia, read row by row.
  // Success criteria: Each of the 10 rows has the color Haiku's app_server
  // gives it, within 1 per channel: row 0 is (230 0 26), row 9 is blue.
  // Why it matters: The Haiku look fills every button and bar with such
  // gradients; pixel fidelity to Haiku (conformance level C2) needs the
  // same color in every row, not just the same ends.
  //
  // Given
  GradientLinear gradient;
  gradient.add_color(make_color(255, 0, 0), 0);
  gradient.add_color(make_color(0, 0, 255), 255);
  gradient.set_start(compat::Point(0, 0));
  gradient.set_end(compat::Point(0, 9));
  gfx::Canvas canvas({0, 0, 4, 10});
  const gfx::extension::Caps caps;
  const FixedTextSystem text;
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = look::Palette::get_default(),
                            .text = text,
                            .scale = 1};
  {
    CompatView view(context);
    view.fill_rect(Rect(0, 0, 3, 9), gradient);
  }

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
