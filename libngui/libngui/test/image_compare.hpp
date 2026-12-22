/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Images compared with a Tolerance, and rasterizers compared with each
/// other.

#include <libngui/export_testkit.hpp>
#include <libngui/test/image.hpp>

#include <cstdint>
#include <string>

namespace ngui::test {

/// How far an image may deviate from its reference (specification 21.2). A
/// pixel deviates if any component differs. An image passes if at most
/// max_differing_fraction of its pixels deviate and no component differs by
/// more than max_channel_difference.
struct Tolerance {
  /// Share of deviating pixels, 0 to 1.
  double max_differing_fraction = 0;
  /// Largest difference of one component, 0 to 255.
  int max_channel_difference = 0;
  /// Component differences up to this, 0 to 255, do not make a pixel count
  /// towards max_differing_fraction: the noise of gradients and blending
  /// that differs by a step or two between platforms.
  int noise_floor = 0;
  /// max_differing_fraction is a share of the bounding box of what is drawn
  /// instead of the whole image: of the pixels that differ by more than
  /// noise_floor from the reference's top left one, in either image. Without
  /// it, a line of text in a large empty image may be missing within the
  /// tolerance.
  bool of_drawn_area = false;

  /// Pixel-identical: axis-parallel primitives (A1/A3).
  /// \return No deviating pixel and no component difference.
  [[nodiscard]] static constexpr Tolerance exact();
  /// ≤ 1 % of the pixels, ≤ 32/255: ellipses, rounded corners, arcs, diagonals.
  /// \return At most 1 % deviating pixels, components at most 32 apart.
  [[nodiscard]] static constexpr Tolerance anti_aliased();
  /// Any number of pixels, ≤ 3/255: gradients.
  /// \return Any share of deviating pixels, components at most 3 apart.
  [[nodiscard]] static constexpr Tolerance gradient();
  /// ≤ 3 % of the pixels of the drawn area, any difference: text. A pixel
  /// deviates only by more than 3/255: the gradients of the controls around the
  /// text differ by a step or two between platforms.
  /// \return At most 3 % pixels of the drawn area (of_drawn_area) deviating by
  /// more than 3, components any distance apart.
  [[nodiscard]] static constexpr Tolerance text();

  /// Same limits.
  /// \param other The tolerance to compare with.
  /// \return true if both limits are equal, false otherwise.
  constexpr bool operator==(const Tolerance& other) const = default;
};

/// The result of compare_images().
struct LIBNGUI_TESTKIT_EXPORT ImageComparison {
  /// Within the tolerance, and the sizes match.
  bool passed = false;
  /// Reference and result have the same size.
  bool sizes_match = false;
  /// Pixels the share of differing ones is measured by: all, or those of the
  /// drawn area (Tolerance::of_drawn_area).
  std::int64_t pixel_count = 0;
  /// Pixels with any difference.
  std::int64_t differing_pixels = 0;
  /// Of those, the pixels within the tolerance's noise floor, which do not
  /// count towards its max_differing_fraction.
  std::int64_t noise_pixels = 0;
  /// Largest difference of one component.
  int max_channel_difference = 0;
  /// The reference faded to light gray, deviating pixels in orange (within the
  /// tolerance) or red (beyond); empty if the sizes differ.
  Image difference;

  /// One line for a test failure.
  /// \return The number and share of differing pixels, those within the noise
  /// floor if any, and the largest component difference; "the sizes differ"
  /// if they do.
  [[nodiscard]] std::string describe() const;
};

/// Compares \a actual with \a reference under \a tolerance.
/// \param reference The expected image.
/// \param actual The image to check.
/// \param tolerance How far \a actual may deviate from \a reference.
/// \return Whether \a actual passed, the counts and the difference image;
/// passed and sizes_match are false and difference is empty if the sizes
/// differ.
[[nodiscard]] LIBNGUI_TESTKIT_EXPORT ImageComparison compare_images(
    const Image& reference, const Image& actual, const Tolerance& tolerance);

/// The result of compare_rasterizers().
struct LIBNGUI_TESTKIT_EXPORT RasterizerComparison {
  /// They look alike, and the sizes match.
  bool passed = false;
  /// The mean of each pixel's largest component difference, in 1/255.
  double mean_difference = 0;
  /// Pixels more than 64/255 apart.
  std::int64_t strong_pixels = 0;
  /// Largest difference of one component.
  int max_channel_difference = 0;

  /// One line for a test failure.
  /// \return The mean difference, the number of pixels more than 64/255 apart
  /// and the largest component difference.
  [[nodiscard]] std::string describe() const;
};

/// Whether two rasterizers drew the same antialiased drawing alike
/// (specification 21.2: backend against backend, CPU against GPU): their edge
/// pixels cover differently, so many pixels differ a little and a few, at thin
/// diagonals, a lot. Alike means a mean difference of at most 3/255 and at most
/// 0.5 % of the pixels more than 64/255 apart.
/// \param reference The drawing of one rasterizer.
/// \param actual The same drawing by the other rasterizer, of the same size.
/// \return The differences and whether they look alike; not passed if the sizes
/// differ or the images are empty.
[[nodiscard]] LIBNGUI_TESTKIT_EXPORT RasterizerComparison
compare_rasterizers(const Image& reference, const Image& actual);

constexpr Tolerance Tolerance::exact() {
  return {.max_differing_fraction = 0, .max_channel_difference = 0};
}

constexpr Tolerance Tolerance::anti_aliased() {
  return {.max_differing_fraction = 0.01, .max_channel_difference = 32};
}

constexpr Tolerance Tolerance::gradient() {
  return {.max_differing_fraction = 1, .max_channel_difference = 3};
}

constexpr Tolerance Tolerance::text() {
  return {.max_differing_fraction = 0.03,
          .max_channel_difference = 255,
          .noise_floor = 3,
          .of_drawn_area = true};
}

}  // namespace ngui::test
