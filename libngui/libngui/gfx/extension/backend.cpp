/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/extension/backend.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <vector>

namespace ngui::gfx::extension {

bool PixelData::is_valid() const {
  if (width <= 0 || height <= 0) {
    return false;
  }
  const std::size_t row = static_cast<std::size_t>(width) * 4;
  if (stride < row || bytes.size() < row) {
    return false;
  }
  // All rows but the last need the full stride, the last only its pixels;
  // divided instead of multiplied, so that a huge stride cannot overflow.
  const std::size_t rows_before_last = static_cast<std::size_t>(height) - 1;
  return rows_before_last == 0 ||
         (bytes.size() - row) / stride >= rows_before_last;
}

std::expected<void, Error> Backend::add_font(
    FontId /*unused*/, std::span<const std::byte> /*unused*/,
    std::uint32_t /*unused*/) {
  return failure(ErrorCode::not_supported, "the backend draws no text");
}

void Backend::remove_fonts() {}

void Backend::set_blending(Blending /*unused*/) {}

void Backend::begin_partial_frame(Surface& surface, const Color& clear,
                                  std::span<const Rect> /*unused*/) {
  begin_frame(surface, clear);
}

std::expected<std::vector<std::byte>, Error> Backend::encode_png(
    const PixelData& /*unused*/) {
  return failure(ErrorCode::not_supported, "this backend encodes no PNG");
}

Size Surface::logical_size() const {
  const Size device = device_size();
  const float factor = scale();
  return {device.w / factor, device.h / factor};
}

}  // namespace ngui::gfx::extension
