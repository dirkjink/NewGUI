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

/*! How far an image may deviate from its reference (specification 21.2).
    A pixel deviates if any component differs. An image passes if at most
    max_differing_fraction of its pixels deviate and no component differs by
    more than maxChannelDifference.
*/
struct Tolerance {
  double max_differing_fraction = 0;
  /*!< Share of deviating pixels, 0 to 1. */
  int max_channel_difference = 0;
  /*!< Largest difference of one component, 0 to 255. */

  static constexpr Tolerance exact();
  /*!< Pixel-identical: axis-parallel primitives (A1/A3). */
  static constexpr Tolerance anti_aliased();
  /*!< ≤ 1 % of the pixels, ≤ 32/255: ellipses, rounded
       corners, arcs, diagonals. */
  static constexpr Tolerance gradient();
  /*!< Any number of pixels, ≤ 3/255: gradients. */
  static constexpr Tolerance text();
  /*!< ≤ 3 % of the pixels, any difference: text; meant for
       an image cut to the text's bounding box. */

  constexpr bool operator==(const Tolerance& other) const = default;
  /*!< Same limits. */
};

/*! The result of compare_images(). */
struct LIBNGUI_TESTKIT_EXPORT ImageComparison {
  bool passed = false;
  /*!< Within the tolerance, and the sizes match. */
  bool sizes_match = false;
  /*!< Reference and result have the same size. */
  std::int64_t pixel_count = 0;
  /*!< Pixels compared. */
  std::int64_t differing_pixels = 0;
  /*!< Pixels with any difference. */
  int max_channel_difference = 0;
  /*!< Largest difference of one component. */
  Image difference;
  /*!< The reference faded to light gray, deviating pixels
       in orange (within the tolerance) or red (beyond);
       empty if the sizes differ. */

  std::string describe() const;
  /*!< One line for a test failure. */
};

/*! Compares \a actual with \a reference under \a tolerance. */
LIBNGUI_TESTKIT_EXPORT
ImageComparison compare_images(const Image& reference, const Image& actual,
                               const Tolerance& tolerance);

/*! The result of compare_rasterizers(). */
struct LIBNGUI_TESTKIT_EXPORT RasterizerComparison {
  bool passed = false;
  /*!< They look alike, and the sizes match. */
  double mean_difference = 0;
  /*!< The mean of each pixel's largest component
       difference, in 1/255. */
  std::int64_t strong_pixels = 0;
  /*!< Pixels more than 64/255 apart. */
  int max_channel_difference = 0;
  /*!< Largest difference of one component. */

  std::string describe() const;
  /*!< One line for a test failure. */
};

/*! Whether two rasterizers drew the same antialiased drawing alike
    (specification 21.2: backend against backend, CPU against GPU): their
    edge pixels cover differently, so many pixels differ a little and a few,
    at thin diagonals, a lot. Alike means a mean difference of at most
    3/255 and at most 0.5 % of the pixels more than 64/255 apart. */
LIBNGUI_TESTKIT_EXPORT
RasterizerComparison compare_rasterizers(const Image& reference,
                                         const Image& actual);

constexpr Tolerance Tolerance::exact() { return {0, 0}; }

constexpr Tolerance Tolerance::anti_aliased() { return {0.01, 32}; }

constexpr Tolerance Tolerance::gradient() { return {1, 3}; }

constexpr Tolerance Tolerance::text() { return {0.03, 255}; }

}  // namespace ngui::test
