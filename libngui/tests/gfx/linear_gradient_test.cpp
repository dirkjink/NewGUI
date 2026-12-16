/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/point.hpp>

#include <array>
#include <limits>
#include <type_traits>

#include <gtest/gtest.h>

namespace {

using ngui::gfx::Color;
using ngui::gfx::GradientStop;
using ngui::gfx::haiku_gradient_offset;
using ngui::gfx::LinearGradient;

static_assert(std::is_aggregate_v<LinearGradient>);
static_assert(std::is_trivially_copyable_v<LinearGradient>);

constexpr Color black = {0, 0, 0, 1};
constexpr Color white = {1, 1, 1, 1};

LinearGradient black_to_white() {
  const std::array<GradientStop, 2> stops = {
      {{.offset = 0, .color = black}, {.offset = 1, .color = white}}};
  return *LinearGradient::create({0, 0}, {10, 0}, stops);
}

TEST(LinearGradientTest, InterpolatesAlongTheAxis) {
  // What is tested: color_at() of a black-to-white gradient from (0, 0) to
  // (10, 0) at the ends, in the middle and off the axis.
  // Success criteria: The ends give the stop colors exactly, x = 5 gives
  // mid-grey, and the y coordinate does not matter.
  // Why it matters: This is the formula of specification 8, interpolated
  // in sRGB-encoded space without premultiplication; the conformance limit
  // for gradients is 3/255 per channel (21.2).
  //
  // Given
  const LinearGradient gradient = black_to_white();

  // When / Then
  EXPECT_EQ(gradient.color_at({0, 0}), black);
  EXPECT_EQ(gradient.color_at({10, 0}), white);
  EXPECT_FLOAT_EQ(gradient.color_at({5, 0}).r, 0.5F);
  EXPECT_EQ(gradient.color_at({5, 100}), gradient.color_at({5, -100}));
}

TEST(LinearGradientTest, ClampsBeyondTheEnds) {
  // What is tested: color_at() before the start, after the end, and for a
  // gradient whose start and end coincide.
  // Success criteria: Before p0 the first stop's color, after p1 the last
  // stop's; with p0 == p1 always the last stop's.
  // Why it matters: The clamp of t and the p0 == p1 rule are spelled out in
  // specification 8; every backend must agree on them.
  //
  // Given
  const LinearGradient gradient = black_to_white();
  const std::array<GradientStop, 2> stops = {
      {{.offset = 0, .color = black}, {.offset = 1, .color = white}}};
  const LinearGradient point = *LinearGradient::create({3, 3}, {3, 3}, stops);

  // When / Then
  EXPECT_EQ(gradient.color_at({-50, 0}), black);
  EXPECT_EQ(gradient.color_at({50, 0}), white);
  EXPECT_EQ(point.color_at({0, 0}), white);
}

TEST(LinearGradientTest, HardEdgesTakeTheLaterStop) {
  // What is tested: color_at() for two stops at the same offset, in the
  // middle and with both stops at the end (the first finding of the fuzz
  // target Gradient).
  // Success criteria: Exactly at the edge and beyond it the later stop's
  // color applies, before it the earlier one's; beyond p1 the color is the
  // last stop's even when all stops are at offset 1.
  // Why it matters: Specification 8 promises the last stop's color after
  // the end; a hard edge must be deterministic on every backend.
  //
  // Given
  const Color red = {1, 0, 0, 1};
  const std::array<GradientStop, 2> middle = {
      {{.offset = 0.5F, .color = black}, {.offset = 0.5F, .color = red}}};
  const std::array<GradientStop, 2> at_end = {
      {{.offset = 1, .color = black}, {.offset = 1, .color = red}}};
  const LinearGradient edge = *LinearGradient::create({0, 0}, {10, 0}, middle);
  const LinearGradient end = *LinearGradient::create({0, 0}, {2, 0}, at_end);

  // When / Then
  EXPECT_EQ(edge.color_at({4.9F, 0}), black);
  EXPECT_EQ(edge.color_at({5, 0}), red);
  EXPECT_EQ(edge.color_at({5.1F, 0}), red);
  EXPECT_EQ(end.color_at({1, 0}), black);
  EXPECT_EQ(end.color_at({4, 0}), red);
}

TEST(LinearGradientTest, GlossyStopsFromHaiku) {
  // What is tested: The four stops of Haiku's glossy look at 0, 132, 136
  // and 255, converted with haiku_gradient_offset().
  // Success criteria: The offsets are 0, 0.518, 0.533 and 1; just below the
  // second stop the color is close to it, just above the third close to it.
  // Why it matters: These are the only stop patterns Haiku's looks use
  // (specification 8 and 22); the narrow band between them is the visible
  // gloss edge.
  //
  // Given
  const Color top = {0.9F, 0.9F, 0.9F, 1};
  const Color edge_above = {0.8F, 0.8F, 0.8F, 1};
  const Color edge_below = {0.6F, 0.6F, 0.6F, 1};
  const Color bottom = {0.7F, 0.7F, 0.7F, 1};
  const std::array<GradientStop, 4> stops = {
      {{.offset = haiku_gradient_offset(0), .color = top},
       {.offset = haiku_gradient_offset(132), .color = edge_above},
       {.offset = haiku_gradient_offset(136), .color = edge_below},
       {.offset = haiku_gradient_offset(255), .color = bottom}}};

  // When
  const auto gradient = LinearGradient::create({0, 0}, {0, 255}, stops);

  // Then
  ASSERT_TRUE(gradient.has_value());
  EXPECT_NEAR(stops[1].offset, 0.518F, 0.001F);
  EXPECT_NEAR(stops[2].offset, 0.533F, 0.001F);
  EXPECT_NEAR(gradient->color_at({0, 131.9F}).r, 0.8F, 0.001F);
  EXPECT_NEAR(gradient->color_at({0, 136.1F}).r, 0.6F, 0.001F);
}

TEST(LinearGradientTest, CreateRejectsInvalidStops) {
  // What is tested: create() with too few, too many, descending, out of
  // range and NaN stops, an invalid color and a NaN point.
  // Success criteria: Every case fails with ErrorCode::invalid_argument.
  // Why it matters: The Canvas drops operations with invalid input
  // (specification 6.2); an invalid gradient must be caught before it
  // reaches a backend.
  //
  // Given
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const std::array<GradientStop, 1> one = {{{.offset = 0, .color = black}}};
  const std::array<GradientStop, 5> five = {{{.offset = 0, .color = black},
                                             {.offset = 0.2F, .color = black},
                                             {.offset = 0.4F, .color = black},
                                             {.offset = 0.6F, .color = black},
                                             {.offset = 1, .color = black}}};
  const std::array<GradientStop, 2> descending = {
      {{.offset = 0.8F, .color = black}, {.offset = 0.2F, .color = white}}};
  const std::array<GradientStop, 2> out_of_range = {
      {{.offset = 0, .color = black}, {.offset = 1.5F, .color = white}}};
  const std::array<GradientStop, 2> nan_offset = {
      {{.offset = nan, .color = black}, {.offset = 1, .color = white}}};
  const std::array<GradientStop, 2> bad_color = {
      {{.offset = 0, .color = black}, {.offset = 1, .color = {2, 0, 0, 1}}}};
  const std::array<GradientStop, 2> good = {
      {{.offset = 0, .color = black}, {.offset = 1, .color = white}}};

  // When / Then
  for (const auto& result :
       {LinearGradient::create({0, 0}, {1, 0}, one),
        LinearGradient::create({0, 0}, {1, 0}, five),
        LinearGradient::create({0, 0}, {1, 0}, descending),
        LinearGradient::create({0, 0}, {1, 0}, out_of_range),
        LinearGradient::create({0, 0}, {1, 0}, nan_offset),
        LinearGradient::create({0, 0}, {1, 0}, bad_color),
        LinearGradient::create({nan, 0}, {1, 0}, good)}) {
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, ngui::ErrorCode::invalid_argument);
  }
}

TEST(LinearGradientTest, EqualityLooksAtTheUsedStopsOnly) {
  // What is tested: operator== of gradients with the same points and used
  // stops but different unused stops, with another end point, another
  // stop color and another stop count; is_valid() of aggregates with 1 and
  // 5 stops and with an end point that is not finite.
  // Success criteria: Only the unused stops do not matter; the aggregates
  // outside the rules are invalid.
  // Why it matters: Paint compares its gradient when the Canvas and the
  // looks decide whether two paints are the same; leftovers in the unused
  // stops must not make equal gradients differ (specification 8).
  //
  // Given
  const LinearGradient gradient = black_to_white();
  LinearGradient leftovers = gradient;
  leftovers.stops[3] = {.offset = 0.5F, .color = white};
  LinearGradient moved = gradient;
  moved.p1 = {20, 0};
  LinearGradient recolored = gradient;
  recolored.stops[1].color = black;
  LinearGradient three = gradient;
  three.stops[2] = {.offset = 1, .color = white};
  three.count = 3;
  LinearGradient one = gradient;
  one.count = 1;
  LinearGradient five = gradient;
  five.count = 5;
  LinearGradient infinite = gradient;
  infinite.p1.y = std::numeric_limits<float>::infinity();

  // When / Then
  EXPECT_TRUE(gradient == leftovers);
  EXPECT_FALSE(gradient == moved);
  EXPECT_FALSE(gradient == recolored);
  EXPECT_FALSE(gradient == three);
  EXPECT_TRUE(three.is_valid());
  EXPECT_FALSE(one.is_valid());
  EXPECT_FALSE(five.is_valid());
  EXPECT_FALSE(infinite.is_valid());
  EXPECT_TRUE(gradient.stops[0] == leftovers.stops[0]);
  EXPECT_FALSE(gradient.stops[1] == recolored.stops[1]);
}

}  // namespace
