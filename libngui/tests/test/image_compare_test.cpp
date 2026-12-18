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
  // 3 %, but passes any number of pixels differing by at most 3 (its noise
  // floor). Counts, the noise and the largest difference are reported.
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
      compare_images(reference, with_changes(4, 4), Tolerance::text()).passed);
  EXPECT_TRUE(
      compare_images(reference, with_changes(10, 3), Tolerance::text()).passed);
  const ImageComparison noisy =
      compare_images(reference, with_changes(10, 3), Tolerance::text());

  const ImageComparison comparison =
      compare_images(reference, with_changes(2, 33), Tolerance::anti_aliased());
  EXPECT_EQ(comparison.pixel_count, 100);
  EXPECT_EQ(comparison.differing_pixels, 2);
  EXPECT_EQ(comparison.max_channel_difference, 33);
  EXPECT_EQ(
      comparison.describe(),
      "2 of 100 pixels differ (2.000 %), largest component difference 33");
  EXPECT_EQ(noisy.noise_pixels, 10);
  EXPECT_EQ(noisy.describe(),
            "10 of 100 pixels differ (10.000 %), 10 of them within the noise "
            "floor, largest component difference 3");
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

TEST(ImageCompareTest, RasterizersMayDifferAtEdgesOnly) {
  // What is tested: compare_rasterizers() of images whose widths or
  // heights differ, of two empty images, of equal images, of images with
  // three pixels strongly different in 400, and of images that differ by 4
  // in every pixel; compare_images() of two empty images and of images
  // whose heights differ.
  // Success criteria: Different sizes and empty images do not pass. Equal
  // images pass with a mean of 0. Three strong pixels in 400 are too many
  // (more than 0.5 %); a mean of 4 is beyond the limit of 3. The
  // description names the mean, the strong pixels and the largest
  // difference. Two empty images compare as equal with 0 of 0 pixels.
  // Why it matters: Images of two rasterizers are compared with these
  // limits; they must fail where the drawing itself differs.
  //
  // Given
  const Rgba8 white{.r = 255, .g = 255, .b = 255, .a = 255};
  const Image reference(20, 20, white);
  const Image narrow(19, 20, white);
  const Image low(20, 19, white);
  Image strong = reference;
  for (std::int32_t x = 3; x < 6; x++) {
    strong.set(x, 3, {.r = 0, .g = 0, .b = 0, .a = 255});
  }
  const Image gray(20, 20, {.r = 251, .g = 251, .b = 251, .a = 255});

  // When
  const RasterizerComparison widths = compare_rasterizers(reference, narrow);
  const RasterizerComparison heights = compare_rasterizers(reference, low);
  const RasterizerComparison empty = compare_rasterizers(Image(), Image());
  const RasterizerComparison same = compare_rasterizers(reference, reference);
  const RasterizerComparison three = compare_rasterizers(reference, strong);
  const RasterizerComparison mean = compare_rasterizers(reference, gray);
  const ImageComparison nothing =
      compare_images(Image(), Image(), Tolerance::exact());
  const ImageComparison lower =
      compare_images(reference, low, Tolerance::exact());

  // Then
  EXPECT_FALSE(widths.passed);
  EXPECT_FALSE(heights.passed);
  EXPECT_FALSE(empty.passed);
  EXPECT_TRUE(same.passed);
  EXPECT_EQ(same.mean_difference, 0);
  EXPECT_FALSE(three.passed);
  EXPECT_EQ(three.strong_pixels, 3);
  EXPECT_EQ(three.max_channel_difference, 255);
  EXPECT_EQ(three.describe(),
            "mean difference 1.912500, 3 pixels more than 64 apart, "
            "largest 255");
  EXPECT_FALSE(mean.passed);
  EXPECT_EQ(mean.strong_pixels, 0);
  EXPECT_EQ(mean.mean_difference, 4);
  EXPECT_TRUE(nothing.passed);
  EXPECT_EQ(nothing.describe(),
            "0 of 0 pixels differ (0.000 %), largest component difference 0");
  EXPECT_FALSE(lower.sizes_match);
}

}  // namespace
