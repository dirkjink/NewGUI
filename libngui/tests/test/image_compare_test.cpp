/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/test/image.hpp>
#include <libngui/test/image_compare.hpp>

#include <gtest/gtest.h>

#include <cstdint>

namespace {

using namespace ngui::test;

// 10 × 10 white with \a count pixels of the first row changed by \a delta.
Image with_changes(int count, int delta) {
  Image image(10, 10, {.r = 255, .g = 255, .b = 255, .a = 255});
  for (int x = 0; x < count; x++) {
    const auto value = static_cast<std::uint8_t>(255 - delta);
    image.set(x, 0, {.r = value, .g = 255, .b = 255, .a = 255});
  }
  return image;
}

TEST(ImageCompareTest, TolerancesAreThoseOfTheSpecification) {
  // What is tested: compare_images() of a 10 × 10 reference against copies
  // with 1 or 2 changed pixels (1 % and 2 %) by 3, 4, 32 or 33, under the
  // four tolerances.
  // Success criteria: exact passes only the identical image; anti_aliased
  // passes 1 % up to 32 and fails 2 % or 33; gradient passes any number up
  // to 3 and fails 4; text passes 1 % with any difference and fails above
  // 3 %. Counts and the largest difference are reported.
  // Why it matters: These are the conformance criteria of specification
  // 21.2; an off-by-one in a limit would let a wrong rendering pass.
  //
  // Given
  const Image reference = with_changes(0, 0);

  // When / Then
  EXPECT_TRUE(compare_images(reference, reference, Tolerance::exact()).passed);
  EXPECT_FALSE(
      compare_images(reference, with_changes(1, 1), Tolerance::exact()).passed);

  EXPECT_TRUE(
      compare_images(reference, with_changes(1, 32), Tolerance::anti_aliased())
          .passed);
  EXPECT_FALSE(
      compare_images(reference, with_changes(1, 33), Tolerance::anti_aliased())
          .passed);
  EXPECT_FALSE(
      compare_images(reference, with_changes(2, 1), Tolerance::anti_aliased())
          .passed);

  EXPECT_TRUE(
      compare_images(reference, with_changes(10, 3), Tolerance::gradient())
          .passed);
  EXPECT_FALSE(
      compare_images(reference, with_changes(1, 4), Tolerance::gradient())
          .passed);

  EXPECT_TRUE(compare_images(reference, with_changes(3, 255), Tolerance::text())
                  .passed);
  EXPECT_FALSE(
      compare_images(reference, with_changes(4, 1), Tolerance::text()).passed);

  const ImageComparison comparison =
      compare_images(reference, with_changes(2, 33), Tolerance::anti_aliased());
  EXPECT_EQ(comparison.pixel_count, 100);
  EXPECT_EQ(comparison.differing_pixels, 2);
  EXPECT_EQ(comparison.max_channel_difference, 33);
  EXPECT_EQ(
      comparison.describe(),
      "2 of 100 pixels differ (2.000 %), largest component difference 33");
}

TEST(ImageCompareTest, DifferenceImageMarksThePixels) {
  // What is tested: The difference image of a comparison with one pixel
  // within and one beyond the tolerance, and a comparison of different
  // sizes.
  // Success criteria: Equal pixels are a light gray of the reference (white
  // stays white, black becomes 192); within the tolerance orange, beyond it
  // red. Different sizes fail with an empty difference image.
  // Why it matters: The difference image is what a developer looks at in
  // the report to see where a rendering went wrong.
  //
  // Given
  Image reference(3, 1, {.r = 255, .g = 255, .b = 255, .a = 255});
  reference.set(2, 0, {.r = 0, .g = 0, .b = 0, .a = 255});
  Image actual = reference;
  actual.set(0, 0, {.r = 250, .g = 255, .b = 255, .a = 255});
  actual.set(1, 0, {.r = 0, .g = 255, .b = 255, .a = 255});

  // When
  const ImageComparison comparison = compare_images(
      reference, actual,
      {.max_differing_fraction = 1, .max_channel_difference = 10});
  const ImageComparison sizes =
      compare_images(reference, Image(2, 1), Tolerance::exact());

  // Then
  EXPECT_FALSE(comparison.passed);
  EXPECT_EQ(comparison.difference.at(0, 0), (Rgba8{255, 160, 0, 255}));
  EXPECT_EQ(comparison.difference.at(1, 0), (Rgba8{255, 0, 0, 255}));
  EXPECT_EQ(comparison.difference.at(2, 0), (Rgba8{192, 192, 192, 255}));
  EXPECT_FALSE(sizes.passed);
  EXPECT_FALSE(sizes.sizes_match);
  EXPECT_TRUE(sizes.difference.is_empty());
  EXPECT_EQ(sizes.describe(), "the sizes differ");
}

}  // namespace
