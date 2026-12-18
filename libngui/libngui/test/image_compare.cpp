/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/test/image_compare.hpp>

#include <libngui/test/image.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <string>

namespace ngui::test {

std::string ImageComparison::describe() const {
  if (!sizes_match) {
    return "the sizes differ";
  }
  const double percent = pixel_count > 0
                             ? 100.0 * static_cast<double>(differing_pixels) /
                                   static_cast<double>(pixel_count)
                             : 0;
  const std::string noise =
      noise_pixels > 0
          ? std::format(", {} of them within the noise floor", noise_pixels)
          : std::string();
  return std::format(
      "{} of {} pixels differ ({:.3f} %){}, largest component difference {}",
      differing_pixels, pixel_count, percent, noise, max_channel_difference);
}

ImageComparison compare_images(const Image& reference, const Image& actual,
                               const Tolerance& tolerance) {
  ImageComparison result;
  result.sizes_match = reference.width() == actual.width() &&
                       reference.height() == actual.height();
  if (!result.sizes_match) {
    return result;
  }

  result.pixel_count =
      static_cast<std::int64_t>(reference.width()) * reference.height();
  result.difference = Image(reference.width(), reference.height());
  for (std::int32_t y = 0; y < reference.height(); y++) {
    for (std::int32_t x = 0; x < reference.width(); x++) {
      const Rgba8 a = reference.at(x, y);
      const Rgba8 b = actual.at(x, y);
      const int difference =
          std::max({std::abs(a.r - b.r), std::abs(a.g - b.g),
                    std::abs(a.b - b.b), std::abs(a.a - b.a)});
      if (difference == 0) {
        // Faded: light enough that every marked pixel stands out.
        const int luma = (a.r * 3 + a.g * 6 + a.b + 5) / 10;
        const auto faded = static_cast<std::uint8_t>(255 - ((255 - luma) / 4));
        result.difference.set(x, y,
                              {.r = faded, .g = faded, .b = faded, .a = 255});
        continue;
      }
      result.differing_pixels++;
      if (difference <= tolerance.noise_floor) {
        result.noise_pixels++;
      }
      result.max_channel_difference =
          std::max(result.max_channel_difference, difference);
      result.difference.set(x, y,
                            difference <= tolerance.max_channel_difference
                                ? Rgba8{.r = 255, .g = 160, .b = 0, .a = 255}
                                : Rgba8{.r = 255, .g = 0, .b = 0, .a = 255});
    }
  }
  const double fraction =
      result.pixel_count > 0
          ? static_cast<double>(result.differing_pixels - result.noise_pixels) /
                static_cast<double>(result.pixel_count)
          : 0;
  result.passed =
      result.max_channel_difference <= tolerance.max_channel_difference &&
      fraction <= tolerance.max_differing_fraction;
  return result;
}

RasterizerComparison compare_rasterizers(const Image& reference,
                                         const Image& actual) {
  // Measured with Skia and Blend2D 0.12 over every drawing method of the
  // BeOS and Haiku looks (the mean at most 2.04/255, more than 64/255 at
  // most 10 of 4,000 pixels) and with Skia on Mesa's llvmpipe against
  // Skia's CPU raster (the galleries of the three looks: the mean at most
  // 0.17/255, none more than 64/255).
  constexpr double mean_limit = 3;
  constexpr double strong_limit = 0.005;

  RasterizerComparison result;
  if (reference.width() != actual.width() ||
      reference.height() != actual.height() || reference.is_empty()) {
    return result;
  }
  double sum = 0;
  for (std::int32_t y = 0; y < reference.height(); y++) {
    for (std::int32_t x = 0; x < reference.width(); x++) {
      const Rgba8 p = reference.at(x, y);
      const Rgba8 q = actual.at(x, y);
      const int difference =
          std::max({std::abs(p.r - q.r), std::abs(p.g - q.g),
                    std::abs(p.b - q.b), std::abs(p.a - q.a)});
      sum += difference;
      result.strong_pixels += difference > 64 ? 1 : 0;
      result.max_channel_difference =
          std::max(result.max_channel_difference, difference);
    }
  }
  const double pixels =
      static_cast<double>(reference.width()) * reference.height();
  result.mean_difference = sum / pixels;
  result.passed =
      result.mean_difference <= mean_limit &&
      static_cast<double>(result.strong_pixels) / pixels <= strong_limit;
  return result;
}

std::string RasterizerComparison::describe() const {
  return "mean difference " + std::to_string(mean_difference) + ", " +
         std::to_string(strong_pixels) +
         " pixels more than 64 apart, largest " +
         std::to_string(max_channel_difference);
}

}  // namespace ngui::test
