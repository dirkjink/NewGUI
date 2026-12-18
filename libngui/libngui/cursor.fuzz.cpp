/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/cursor.hpp>

#include "fuzz_target.hpp"
#include <libngui/gfx/bitmap.hpp>
#include <libngui/platform/extension/platform.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

LIBNGUI_FUZZ_TARGET(Cursor) {
  // What is tested: Arbitrary bytes as R5 cursor data; then, from the
  // same bytes, a bitmap of 1 to 32 × 1 to 32 pixels in any color space
  // with those bytes as pixels, made a cursor with a hot spot of any float
  // value (NaN and infinity included).
  // Success criteria: No crash or sanitizer report. R5 data are accepted
  // exactly when they are 68 bytes of size 16, depth 1 and a hot spot in
  // the 16 × 16 pixels, and give a 16 × 16 image. A cursor of a valid
  // bitmap is valid, its image as large as the bitmap with all its bytes,
  // the hot spot inside it.
  // Why it matters: Cursor data come from applications and resources;
  // the conversion reads bitmaps of any color space.
  //
  using namespace ngui;
  const Cursor r5(std::as_bytes(data));
  const bool well_formed = data.size() == 68 && data[0] == 16 && data[1] == 1 &&
                           data[2] < 16 && data[3] < 16;
  LIBNGUI_FUZZ_CHECK(r5.init_check().has_value() == well_formed);
  if (well_formed) {
    LIBNGUI_FUZZ_CHECK(
        r5.shape().image != nullptr && r5.shape().image->width == 16 &&
        r5.shape().image->rgba.size() == static_cast<std::size_t>(16 * 16 * 4));
  }

  if (data.size() < 11) {
    return;
  }
  const auto width = static_cast<float>(1 + (data[0] % 32));
  const auto height = static_cast<float>(1 + (data[1] % 32));
  const auto space = static_cast<gfx::ColorSpace>(data[2] % 15);
  float hotspot_x = 0;
  float hotspot_y = 0;
  std::memcpy(&hotspot_x, data.data() + 3, 4);
  std::memcpy(&hotspot_y, data.data() + 7, 4);
  gfx::Bitmap bitmap({0, 0, width, height}, space);
  if (bitmap.is_valid()) {
    const std::span<const std::uint8_t> pixels = data.subspan(11);
    (void)bitmap.import_bits(pixels, bitmap.bytes_per_row(), 0, space);
  }
  const Cursor cursor(bitmap, {hotspot_x, hotspot_y});
  LIBNGUI_FUZZ_CHECK(cursor.init_check().has_value() == bitmap.is_valid());
  if (bitmap.is_valid()) {
    const platform::extension::CursorImage& image = *cursor.shape().image;
    LIBNGUI_FUZZ_CHECK(image.width == static_cast<std::int32_t>(width) &&
                       image.height == static_cast<std::int32_t>(height));
    LIBNGUI_FUZZ_CHECK(image.rgba.size() ==
                       static_cast<std::size_t>(image.width) *
                           static_cast<std::size_t>(image.height) * 4);
    LIBNGUI_FUZZ_CHECK(image.hotspot.x >= 0 && image.hotspot.x < width &&
                       image.hotspot.y >= 0 && image.hotspot.y < height);
  }
}
