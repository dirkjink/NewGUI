/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cstdint>
#include <string>

#include <libngui/export_testkit.hpp>
#include <libngui/test/image.hpp>

namespace ngui::test {

/// How far an image may deviate from its reference (specification 21.2). A
/// pixel deviates if any component differs. An image passes if at most
/// max_differing_fraction of its pixels deviate and no component differs by
/// more than maxChannelDifference.
struct Tolerance {
  /// Share of deviating pixels, 0 to 1.
  double max_differing_fraction = 0;
  /// Largest difference of one component, 0 to 255.
  int max_channel_difference = 0;

  /// Pixel-identical: axis-parallel primitives (A1/A3).
  static constexpr Tolerance exact();
  /// ≤ 1 % of the pixels, ≤ 32/255: ellipses, rounded corners, arcs, diagonals.
  static constexpr Tolerance anti_aliased();
  /// Any number of pixels, ≤ 3/255: gradients.
  static constexpr Tolerance gradient();
  /// ≤ 3 % of the pixels, any difference: text; meant for an image cut to the
  /// text's bounding box.
  static constexpr Tolerance text();

  /// Same limits.
  constexpr bool operator==(const Tolerance& other) const = default;
};

/// The result of compare_images().
struct LIBNGUI_TESTKIT_EXPORT ImageComparison {
  /// Within the tolerance, and the sizes match.
  bool passed = false;
  /// Reference and result have the same size.
  bool sizes_match = false;
  /// Pixels compared.
  std::int64_t pixel_count = 0;
  /// Pixels with any difference.
  std::int64_t differing_pixels = 0;
  /// Largest difference of one component.
  int max_channel_difference = 0;
  /// The reference faded to light gray, deviating pixels in orange (within the
  /// tolerance) or red (beyond); empty if the sizes differ.
  Image difference;

  /// One line for a test failure.
  std::string describe() const;
};

/// Compares \a actual with \a reference under \a tolerance.
LIBNGUI_TESTKIT_EXPORT
ImageComparison compare_images(const Image& reference, const Image& actual,
                               const Tolerance& tolerance);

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
  std::string describe() const;
};

/// Whether two rasterizers drew the same antialiased drawing alike
/// (specification 21.2: backend against backend, CPU against GPU): their edge
/// pixels cover differently, so many pixels differ a little and a few, at thin
/// diagonals, a lot. Alike means a mean difference of at most 3/255 and at most
/// 0.5 % of the pixels more than 64/255 apart.
LIBNGUI_TESTKIT_EXPORT
RasterizerComparison compare_rasterizers(const Image& reference,
                                         const Image& actual);

constexpr Tolerance Tolerance::exact() { return {0, 0}; }

constexpr Tolerance Tolerance::anti_aliased() { return {0.01, 32}; }

constexpr Tolerance Tolerance::gradient() { return {1, 3}; }

constexpr Tolerance Tolerance::text() { return {0.03, 255}; }

}  // namespace ngui::test
