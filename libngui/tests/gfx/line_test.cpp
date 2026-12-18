/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/line.hpp>

#include <gtest/gtest.h>

#include <type_traits>

namespace {

using ngui::gfx::Color;
using ngui::gfx::Line;

TEST(LineTest, IsPlainData) {
  // What is tested: That Line is an aggregate, trivially copyable, and
  // compares all its fields.
  // Success criteria: The type traits hold, and lines differing only in
  // color compare unequal.
  // Why it matters: draw_lines records arrays of Line in the DisplayList,
  // which copies them as plain bytes (specification 5 and 11).
  //
  // When / Then
  static_assert(std::is_aggregate_v<Line>);
  static_assert(std::is_trivially_copyable_v<Line>);
  constexpr Line red = {.p0 = {0, 0}, .p1 = {10, 0}, .color = {1, 0, 0, 1}};
  static_assert(red ==
                Line{.p0 = {0, 0}, .p1 = {10, 0}, .color = {1, 0, 0, 1}});
  static_assert(red !=
                Line{.p0 = {0, 0}, .p1 = {10, 0}, .color = Color{0, 0, 1, 1}});
  SUCCEED();
}

}  // namespace
