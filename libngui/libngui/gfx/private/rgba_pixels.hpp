/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// A bitmap's pixels as others take them: the image registry, the PNG writer,
// cursors, notifications and the test kit.

#include <libngui/error.hpp>
#include <libngui/export.hpp>

#include <cstdint>
#include <expected>
#include <vector>

namespace ngui::gfx {
class Bitmap;
}

namespace ngui::gfx::details {

// Pixels as R, G, B, A, not premultiplied, the top row first, the rows
// without padding: width * height * 4 bytes.
struct RgbaPixels {
  std::int32_t width = 0;
  std::int32_t height = 0;
  std::vector<std::uint8_t> bytes{};
};

// The pixels of \a bitmap, whatever its color space. invalid_argument for an
// invalid bitmap. The size is that of its pixels: bounds().width() can lose
// one away from 0, 0. Exported for the test kit.
[[nodiscard]] LIBNGUI_EXPORT std::expected<RgbaPixels, Error> rgba_pixels(
    const Bitmap& bitmap);

}  // namespace ngui::gfx::details
