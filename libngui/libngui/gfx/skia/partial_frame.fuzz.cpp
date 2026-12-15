/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <vector>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/skia_backend.hpp>

LIBNGUI_FUZZ_TARGET(PartialFrame) {
  // What is tested: A Skia surface of 1 to 64 × 1 to 64 device pixels at
  // scale 1 to 4 (the first two bytes), drawn all red, then a partial frame
  // whose damage are the rectangles of the other bytes (four floats each,
  // any values: negative, huge, infinite, NaN) and whose list is all blue.
  // Success criteria: No crash or sanitizer report. If every rectangle is
  // finite, no pixel outside the rectangle around the damage (rounded
  // outwards, within the surface) changed: it is still red.
  // Why it matters: Windows raster only their damage (specification
  // 24.12); the damage reaches the backend through a public interface.
  //
  if (data.size() < 2) {
    return;
  }
  const auto side = static_cast<float>(1 + (data[0] % 64));
  const auto scale = static_cast<float>(1 + (data[1] % 4));
  std::vector<ngui::gfx::Rect> damage;
  for (std::size_t at = 2; at + 16 <= data.size() && damage.size() < 16;
       at += 16) {
    std::array<float, 4> values{};
    std::memcpy(values.data(), data.data() + at, sizeof(values));
    damage.emplace_back(values[0], values[1], values[2], values[3]);
  }
  ngui::gfx::Canvas red({0, 0, side, side});
  red.fill_rect({0, 0, side, side}, {.color = {1, 0, 0, 1}});
  ngui::gfx::Canvas blue({0, 0, side, side});
  blue.fill_rect({0, 0, side, side}, {.color = {0, 0, 1, 1}});
  ngui::gfx::SkiaBackend backend;
  const ngui::gfx::extension::SurfaceRef surface =
      backend.create_offscreen_surface({side * scale, side * scale}, scale);
  LIBNGUI_FUZZ_CHECK(surface != nullptr);

  // When
  backend.begin_frame(*surface, {1, 1, 1, 1});
  backend.render(*red.finish(), {0, 0});
  backend.end_frame(*surface);
  backend.begin_partial_frame(*surface, {1, 1, 1, 1}, damage);
  backend.render(*blue.finish(), {0, 0});
  backend.end_frame(*surface);
  const std::optional<ngui::gfx::extension::CpuPixels> pixels =
      surface->pixels();

  // Then
  LIBNGUI_FUZZ_CHECK(pixels.has_value());
  if (!pixels.has_value()) {
    return;
  }
  bool finite = !damage.empty();
  float x0 = INFINITY;
  float y0 = INFINITY;
  float x1 = -INFINITY;
  float y1 = -INFINITY;
  for (const ngui::gfx::Rect& rect : damage) {
    finite = finite && rect.is_finite();
    x0 = std::min(x0, std::floor(rect.x0 * scale));
    y0 = std::min(y0, std::floor(rect.y0 * scale));
    x1 = std::max(x1, std::ceil(rect.x1 * scale));
    y1 = std::max(y1, std::ceil(rect.y1 * scale));
  }
  if (!finite) {
    return;
  }
  for (std::int32_t y = 0; y < pixels->height; y++) {
    for (std::int32_t x = 0; x < pixels->width; x++) {
      const auto fx = static_cast<float>(x);
      const auto fy = static_cast<float>(y);
      if (fx >= x0 && fx < x1 && fy >= y0 && fy < y1) {
        continue;
      }
      const std::span<const std::byte> pixel =
          pixels->bytes.subspan((static_cast<std::size_t>(y) * pixels->stride) +
                                    (static_cast<std::size_t>(x) * 4),
                                4);
      // red and opaque in either byte order: R or B is 255, G is 0
      const auto at = [pixel](std::size_t i) {
        return static_cast<int>(pixel[i]);
      };
      const bool red_pixel =
          at(1) == 0 && at(3) == 255 &&
          ((pixels->format == ngui::gfx::extension::PixelFormat::rgba8_premul &&
            at(0) == 255 && at(2) == 0) ||
           (pixels->format == ngui::gfx::extension::PixelFormat::bgra8_premul &&
            at(2) == 255 && at(0) == 0));
      LIBNGUI_FUZZ_CHECK(red_pixel);
    }
  }
}
