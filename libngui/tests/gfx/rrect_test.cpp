/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/rrect.hpp>

#include <limits>
#include <type_traits>

#include <gtest/gtest.h>

namespace {

using ngui::gfx::Radii;
using ngui::gfx::Rect;
using ngui::gfx::RRect;

static_assert(std::is_aggregate_v<RRect>);
static_assert(std::is_trivially_copyable_v<RRect>);

TEST(RRectTest, NormalizedKeepsFittingRadii) {
  // What is tested: normalized() for radii that already fit the rectangle.
  // Success criteria: The radii come back unchanged.
  // Why it matters: The common case, a button with a radius of a few pixels,
  // must be drawn exactly as requested.
  //
  // Given
  const RRect rrect = {.rect = {0, 0, 40, 20},
                       .radii = {.tl = 3, .tr = 4, .br = 5, .bl = 6}};

  // When / Then
  EXPECT_EQ(rrect.normalized(), rrect);
}

TEST(RRectTest, NormalizedLimitsToHalfTheShorterSide) {
  // What is tested: normalized() for a uniform radius larger than half the
  // height of a wide rectangle.
  // Success criteria: Every radius becomes min(width, height) / 2, which makes
  // the short sides semicircles.
  // Why it matters: The limit from specification 5; a pill-shaped control is
  // drawn with an oversized radius on purpose.
  //
  // Given
  const RRect pill = {.rect = {0, 0, 100, 10}, .radii = Radii::uniform(50)};

  // When / Then
  EXPECT_EQ(pill.normalized().radii, Radii::uniform(5));
}

TEST(RRectTest, NormalizedScalesAllRadiiProportionally) {
  // What is tested: normalized() when two adjacent radii add up to more than
  // their edge.
  // Success criteria: All four radii shrink by the same factor (here 10 / 12),
  // then each is limited to half the shorter side.
  // Why it matters: The proportional rule of specification 5 (as in CSS and
  // Skia) keeps the shape of mixed radii instead of clipping just the large
  // one.
  //
  // Given
  const RRect rrect = {.rect = {0, 0, 10, 10},
                       .radii = {.tl = 10, .tr = 2, .br = 0, .bl = 0}};

  // When
  const Radii radii = rrect.normalized().radii;

  // Then
  EXPECT_FLOAT_EQ(radii.tl, 5.0F);
  EXPECT_FLOAT_EQ(radii.tr, 2.0F * 10.0F / 12.0F);
  EXPECT_EQ(radii.br, 0.0F);
  EXPECT_EQ(radii.bl, 0.0F);
}

TEST(RRectTest, NormalizedDropsInvalidRadii) {
  // What is tested: normalized() for negative, NaN and infinite radii and for
  // an empty rectangle.
  // Success criteria: Negative, NaN and infinite radii become 0, as in Skia;
  // an empty rectangle keeps its coordinates but has no radii.
  // Why it matters: Radii are >= 0 by definition (specification 5); invalid
  // values must not reach the backends.
  //
  // Given
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float infinity = std::numeric_limits<float>::infinity();
  const RRect invalid = {
      .rect = {0, 0, 10, 10},
      .radii = {.tl = -1, .tr = nan, .br = 2, .bl = infinity}};
  const RRect empty = {.rect = {5, 5, 5, 9}, .radii = Radii::uniform(3)};

  // When / Then
  EXPECT_EQ(invalid.normalized().radii, (Radii{0, 0, 2, 0}));
  EXPECT_EQ(empty.normalized(), (RRect{{5, 5, 5, 9}, Radii::uniform(0)}));
}

TEST(RRectTest, NormalizedFitsSubnormalExtents) {
  // What is tested: normalized() for a rectangle whose height is a subnormal
  // float, with huge radii (the first finding of the fuzz target Rect).
  // Success criteria: Two adjacent radii add up to at most the height.
  // Why it matters: Halving a subnormal rounds up; without the correction
  // the radii exceeded their edge by one step, which backends such as Skia
  // reject as an invalid rounded rectangle.
  //
  // Given
  const float height = 7.598821182494186e-41F;
  const RRect rrect = {.rect = {0, 0, 1e30F, height},
                       .radii = Radii::uniform(1e30F)};

  // When
  const Radii radii = rrect.normalized().radii;

  // Then
  EXPECT_LE(radii.tr + radii.br, height);
  EXPECT_LE(radii.tl + radii.bl, height);
  EXPECT_GT(radii.tl, 0.0F);
}

}  // namespace
