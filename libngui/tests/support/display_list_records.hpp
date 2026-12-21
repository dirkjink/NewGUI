/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the unit tests of DisplayList share: colors, a clip of the whole
// plane, a list with every operation and its serialized bytes, and where
// the first operation of a serialized list begins.

#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/private/display_list_builder.hpp>
#include <libngui/gfx/region.hpp>
#include <libngui/gfx/rrect.hpp>

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::test::display_list {

using namespace ngui::gfx;

inline constexpr Color red = {1, 0, 0, 1};
inline constexpr Color blue = {0, 0, 1, 1};

inline Region full_clip() {
  return Region(IntRect{.x0 = 0, .y0 = 0, .x1 = 100, .y1 = 100});
}

// A list with one operation of every kind, a gradient, two clips and a
// nested list, for the round-trip and rejection tests.
inline DisplayListRef every_operation() {
  details::DisplayListBuilder child_builder({0, 0, 10, 10});
  const std::uint32_t child_clip = child_builder.add_clip(
      Region(IntRect{.x0 = 0, .y0 = 0, .x1 = 10, .y1 = 10}));
  child_builder.fill_rect(child_clip, {1, 1, 9, 9}, Paint{.color = blue});
  const DisplayListRef child = child_builder.finish();

  const std::array<GradientStop, 2> stops = {
      {{.offset = 0, .color = red}, {.offset = 1, .color = blue}}};
  const Paint gradient = {.gradient =
                              *LinearGradient::create({0, 0}, {0, 10}, stops)};
  const std::array<Point, 3> triangle = {{{0, 0}, {10, 0}, {5, 8}}};
  const std::array<Line, 2> lines = {
      {{.p0 = {0, 0}, .p1 = {10, 0}, .color = red},
       {.p0 = {0, 5}, .p1 = {10, 5}, .color = blue}}};
  const std::array<std::uint32_t, 2> glyphs = {36, 72};
  const std::array<Point, 2> positions = {{{0, 0}, {7, 0}}};
  const std::array<std::uint32_t, 2> clusters = {0, 1};

  details::DisplayListBuilder builder({0, 0, 100, 100});
  const std::uint32_t full = builder.add_clip(full_clip());
  Region holed = full_clip();
  holed.exclude(IntRect{.x0 = 40, .y0 = 40, .x1 = 60, .y1 = 60});
  const std::uint32_t hole = builder.add_clip(holed);

  builder.fill_rect(full, {0, 0, 50, 50}, gradient);
  builder.fill_rrect(full, {.rect = {0, 0, 30, 20}, .radii = Radii::uniform(4)},
                     Paint{.color = red});
  builder.fill_ring(full, {.rect = {0, 0, 30, 20}, .radii = Radii::uniform(4)},
                    {.rect = {1, 1, 29, 19}, .radii = Radii::uniform(3)},
                    Paint{});
  builder.fill_ellipse(hole, {10, 10, 90, 90}, Paint{.antialias = false});
  builder.fill_convex_polygon(hole, triangle, Paint{});
  builder.stroke_rect(hole, {5, 5, 95, 95}, Paint{.stroke_width = 2});
  builder.stroke_rrect(
      full, {.rect = {0, 0, 30, 20}, .radii = Radii::uniform(4)}, Paint{});
  builder.stroke_polyline(
      full, triangle, true,
      Paint{.cap = Paint::Cap::round, .join = Paint::Join::bevel});
  builder.stroke_arc(full, {0, 0, 20, 20}, 0, 270, Paint{});
  builder.draw_lines(full, lines, 1, Paint::Cap::square);
  builder.draw_image(full, 7, {0, 0, 16, 16}, {20, 20, 36, 36}, 0.5F);
  builder.draw_glyph_run(full,
                         {.font = 3,
                          .size_px = 12,
                          .glyphs = glyphs,
                          .positions = positions,
                          .text = "Hi",
                          .clusters = clusters},
                         {10, 50}, red);
  builder.draw_list(hole, child, {50, 50});
  return builder.finish();
}

inline std::vector<std::byte> every_operation_bytes() {
  return every_operation()->serialize();
}

}  // namespace ngui::test::display_list
