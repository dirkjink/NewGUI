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

namespace {

// The largest difference of a component of \a a and \a b.
int difference_of(const Rgba8& a, const Rgba8& b) {
  return std::max({std::abs(a.r - b.r), std::abs(a.g - b.g),
                   std::abs(a.b - b.b), std::abs(a.a - b.a)});
}

// The number of pixels of the box around those that differ by more than
// \a noise_floor from the top left pixel of \a reference, in it or in
// \a actual, which has its size; 0 if none does.
std::int64_t drawn_area(const Image& reference, const Image& actual,
                        int noise_floor) {
  if (reference.is_empty()) {
    return 0;
  }
  const Rgba8 background = reference.at(0, 0);
  std::int32_t x0 = reference.width();
  std::int32_t y0 = reference.height();
  std::int32_t x1 = 0;
  std::int32_t y1 = 0;
  for (std::int32_t y = 0; y < reference.height(); y++) {
    for (std::int32_t x = 0; x < reference.width(); x++) {
      if (difference_of(reference.at(x, y), background) > noise_floor ||
          difference_of(actual.at(x, y), background) > noise_floor) {
        x0 = std::min(x0, x);
        y0 = std::min(y0, y);
        x1 = std::max(x1, x + 1);
        y1 = std::max(y1, y + 1);
      }
    }
  }
  return x1 > x0 ? static_cast<std::int64_t>(x1 - x0) * (y1 - y0) : 0;
}

}  // namespace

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
      tolerance.of_drawn_area
          ? drawn_area(reference, actual, tolerance.noise_floor)
          : static_cast<std::int64_t>(reference.width()) * reference.height();
  result.difference = Image(reference.width(), reference.height());
  for (std::int32_t y = 0; y < reference.height(); y++) {
    for (std::int32_t x = 0; x < reference.width(); x++) {
      const Rgba8 a = reference.at(x, y);
      const Rgba8 b = actual.at(x, y);
      const int difference = difference_of(a, b);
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
      const int difference = difference_of(p, q);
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
