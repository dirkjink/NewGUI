// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/gfx/private/rgba_pixels.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/private/color_conversion.hpp>
#include <libngui/gfx/private/pixel_memory.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <utility>

namespace ngui::gfx::details {

std::expected<RgbaPixels, Error> rgba_pixels(const Bitmap& bitmap) {
  if (!bitmap.is_valid()) {
    return failure(ErrorCode::invalid_argument, "an invalid bitmap");
  }
  RgbaPixels pixels{.width = bitmap.pixel_width(),
                    .height = bitmap.pixel_height()};
  const std::int32_t stride = pixels.width * 4;
  if (auto allocated = try_allocate_pixels([&] {
        pixels.bytes.resize(static_cast<std::size_t>(stride) *
                            static_cast<std::size_t>(pixels.height));
      });
      !allocated.has_value()) {
    return std::unexpected(allocated.error());
  }
  if (auto converted =
          convert_bits(bitmap.bits(), pixels.bytes, bitmap.bytes_per_row(),
                       stride, bitmap.color_space(), ColorSpace::rgba32, 0, 0,
                       0, 0, pixels.width, pixels.height);
      !converted.has_value()) {
    return std::unexpected(converted.error());
  }
  // ColorSpace::rgba32 lies as B, G, R, A in memory
  for (std::size_t i = 0; i + 3 < pixels.bytes.size(); i += 4) {
    std::swap(pixels.bytes[i], pixels.bytes[i + 2]);
  }
  return pixels;
}

}  // namespace ngui::gfx::details
