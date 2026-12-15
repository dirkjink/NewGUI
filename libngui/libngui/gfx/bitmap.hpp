/*
 * Copyright 2001-2015, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Bitmap: pixels in memory, with their color space.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>

namespace ngui::gfx {

/// The pixel layout of a Bitmap (Haiku's color_space). The names give the order
/// of the components from the most significant bit of a pixel; a pixel is read
/// as a little endian integer, so B_RGBA32 lies in memory as B, G, R, A. The
/// "Big" variants are byte swapped.
enum class ColorSpace : std::uint8_t {
  no_color_space,  ///< B_NO_COLOR_SPACE: invalid.
  rgb32,           ///< B_RGB32: 8 bits each, the fourth byte unused (opaque).
  rgba32,          ///< B_RGBA32: 8 bits each with alpha, not premultiplied.
  rgb24,           ///< B_RGB24: three bytes, B, G, R in memory.
  rgb16,           ///< B_RGB16: 5, 6 and 5 bits.
  rgb15,           ///< B_RGB15: 5 bits each, the top bit unused.
  rgba15,          ///< B_RGBA15: 5 bits each and one bit of alpha.
  gray8,           ///< B_GRAY8: one byte of brightness.
  /// B_GRAY1: one bit, set for black; the leftmost pixel in the top bit of a
  /// byte.
  gray1,
  rgb32_big,   ///< B_RGB32_BIG
  rgba32_big,  ///< B_RGBA32_BIG
  rgb24_big,   ///< B_RGB24_BIG: R, G, B in memory.
  rgb16_big,   ///< B_RGB16_BIG
  rgb15_big,   ///< B_RGB15_BIG
  rgba15_big   ///< B_RGBA15_BIG
};

/// Bytes per row: as the color space needs, padded to four bytes
/// (B_ANY_BYTES_PER_ROW).
inline constexpr std::int32_t any_bytes_per_row = -1;

/// An image in memory (Haiku's BBitmap with B_BITMAP_NO_SERVER_LINK): pixels in
/// one of the color spaces, row after row. Canvas::draw_image() draws it
/// through image().
///
/// Differences to Haiku: there is no app_server, so a bitmap is never a drawing
/// target for views (no AddChild(), Lock(), offscreen views) and has no area or
/// overlay; CMAP8, the 48 and 64 bit and the YUV color spaces are not
/// supported. The pixels start as zeros. Bounds are half-open: a bitmap of {0,
/// 0, 32, 32} has 32 × 32 pixels (Haiku: BRect(0, 0, 31, 31)); sizes count
/// pixels. import_bits() returns an Error instead of a status_t. Not
/// thread-safe.
class LIBNGUI_EXPORT Bitmap {
 public:
  /// A bitmap of the size of \a bounds (rounded up to whole pixels);
  /// init_check() tells whether it could be made (a valid, not too large size,
  /// a supported color space, \a bytes_per_row at least what a row needs).
  Bitmap(gfx::Rect bounds, ColorSpace color_space,
         std::int32_t bytes_per_row = any_bytes_per_row);
  /// A copy of the pixels.
  Bitmap(const Bitmap& source);
  /// Becomes a copy of \a source.
  Bitmap& operator=(const Bitmap& source);
  /// Takes the pixels of \a source, which becomes invalid.
  Bitmap(Bitmap&& source) noexcept;
  /// Takes the pixels of \a source, which becomes invalid.
  Bitmap& operator=(Bitmap&& source) noexcept;
  /// Gives its image back to the registry.
  ~Bitmap();

  /// Whether the bitmap was made; invalid_argument otherwise.
  std::expected<void, Error> init_check() const;
  /// init_check() succeeded.
  bool is_valid() const;

  /// The pixels to change; image() takes them anew the next time.
  std::span<std::uint8_t> bits();
  /// The pixels.
  std::span<const std::uint8_t> bits() const;
  /// Bytes of all rows.
  std::size_t bits_length() const;
  /// Bytes of one row, with its padding.
  std::int32_t bytes_per_row() const;
  /// The pixel layout.
  ColorSpace color_space() const;
  /// The rectangle it was made with, at whole pixels.
  gfx::Rect bounds() const;
  /// NewGUI: the number of pixels in a row, 0 for an invalid bitmap. Exact
  /// where bounds().width() of a bitmap away from 0, 0 can lose a pixel to
  /// float rounding.
  std::int32_t pixel_width() const;
  /// NewGUI: the number of rows, 0 for an invalid bitmap; exact as
  /// pixel_width().
  std::int32_t pixel_height() const;

  /// Converts \a data (rows of \a bytes_per_row bytes, or any_bytes_per_row for
  /// padded rows of the bitmap's width, in \a color_space) into its pixels,
  /// starting \a offset bytes into them; as far as both reach.
  std::expected<void, Error> import_bits(std::span<const std::uint8_t> data,
                                         std::int32_t bytes_per_row,
                                         std::int32_t offset,
                                         ColorSpace color_space);
  /// Converts the part of \a data at \a from of \a size pixels into its pixels
  /// at \a to, clipped to both.
  std::expected<void, Error> import_bits(std::span<const std::uint8_t> data,
                                         std::int32_t bytes_per_row,
                                         ColorSpace color_space,
                                         gfx::Point from, gfx::Point to,
                                         gfx::Size size);
  /// Converts the pixels of \a bitmap, which must have the same bounds.
  std::expected<void, Error> import_bits(const Bitmap& bitmap);
  /// Converts the part of \a bitmap at \a from of \a size pixels into its
  /// pixels at \a to, clipped to both.
  std::expected<void, Error> import_bits(const Bitmap& bitmap, gfx::Point from,
                                         gfx::Point to, gfx::Size size);

  /// NewGUI: the pixels as an image of gfx::ImageRegistry::get_default(), for
  /// Canvas::draw_image() (source rectangle in pixels from 0, 0); 0 for an
  /// invalid bitmap. The bitmap keeps the reference; changed pixels give a new
  /// image.
  gfx::ImageHandle image() const;

 private:
  void changed();

  std::vector<std::uint8_t> bits_;
  gfx::Rect bounds_{};
  std::int32_t width_ = 0;
  std::int32_t height_ = 0;
  std::int32_t bytes_per_row_ = 0;
  ColorSpace color_space_ = ColorSpace::no_color_space;
  mutable gfx::ImageHandle image_ = 0;
  // registered from the current pixels, or 0
};

/// \a bitmap as a PNG file (specification 19.1, S4), by the encoder of the
/// backend \a backend (empty: the preferred one; with Skia, SkPngEncoder);
/// not_supported if it has none, invalid_argument for an invalid bitmap.
LIBNGUI_EXPORT
std::expected<std::vector<std::byte>, Error> encode_png(
    const Bitmap& bitmap, std::string_view backend = {});

}  // namespace ngui::gfx
