/*
 * Copyright 2001-2015, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/bitmap.hpp>

#include <cstdint>
#include <expected>
#include <span>

namespace ngui::gfx::details {

// Bytes per row of \a width pixels in \a color_space, without padding; 0 for
// a color space bitmaps do not support (Haiku's get_raw_bytes_per_row()).
std::int32_t raw_bytes_per_row(gfx::ColorSpace color_space, std::int32_t width);

// Bytes per row padded to four bytes (Haiku's get_bytes_per_row()).
std::int32_t bytes_per_row(gfx::ColorSpace color_space, std::int32_t width);

// Converts \a width × \a height pixels of \a source (rows of \a source_bpr
// bytes in \a source_space) from (\a from_x, \a from_y) into \a dest (rows of
// \a dest_bpr bytes in \a dest_space) at (\a to_x, \a to_y); Haiku's
// BPrivate::ConvertBits(). Clipped to both buffers; never reads or writes
// outside them. invalid_argument for negative sizes or an unsupported color
// space. Exported for the test kit.
[[nodiscard]] LIBNGUI_EXPORT std::expected<void, Error> convert_bits(
    std::span<const std::uint8_t> source, std::span<std::uint8_t> dest,
    std::int32_t source_bpr, std::int32_t dest_bpr,
    gfx::ColorSpace source_space, gfx::ColorSpace dest_space,
    std::int32_t from_x, std::int32_t from_y, std::int32_t to_x,
    std::int32_t to_y, std::int32_t width, std::int32_t height);

}  // namespace ngui::gfx::details
