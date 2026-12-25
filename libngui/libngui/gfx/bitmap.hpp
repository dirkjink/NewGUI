// SPDX-FileCopyrightText: 2001-2015 Haiku, Inc.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief Bitmap: pixels in memory, with their color space.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>
#include <vector>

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
/// pixels. import_bits() returns an Error instead of a status_t.
///
/// Threads (\ref threads): one bitmap is not thread-safe, not even for
/// reading: image() is const but makes and keeps the image, so two threads
/// that only call const members of one bitmap still need the caller's lock
/// when one of them may call image(). Different bitmaps on different threads
/// need nothing.
class LIBNGUI_EXPORT Bitmap {
 public:
  /// A bitmap of the size of \a bounds (rounded up to whole pixels);
  /// init_check() tells whether it could be made (a valid, not too large size,
  /// a supported color space, \a bytes_per_row at least what a row needs, and
  /// enough memory).
  /// \param bounds The rectangle it covers, in pixels; its size is rounded up
  /// to whole pixels.
  /// \param color_space The pixel layout; not every one is supported.
  /// \param bytes_per_row Bytes of one row, at least what a row of
  /// \a color_space needs; any_bytes_per_row for rows padded to four bytes.
  /// Another negative value makes no bitmap (NewGUI: as in import_bits()).
  Bitmap(gfx::Rect bounds, ColorSpace color_space,
         std::int32_t bytes_per_row = any_bytes_per_row);
  /// A copy of the pixels; init_check() tells whether there was memory for it.
  /// \param source The bitmap to copy.
  Bitmap(const Bitmap& source);
  /// Becomes a copy of \a source; invalid if there is no memory for it
  /// (init_check()).
  /// \param source The bitmap to copy.
  /// \return This bitmap.
  Bitmap& operator=(const Bitmap& source);
  /// Takes the pixels of \a source, which becomes invalid.
  /// \param source The bitmap to move from.
  Bitmap(Bitmap&& source) noexcept;
  /// Takes the pixels of \a source, which becomes invalid.
  /// \param source The bitmap to move from.
  /// \return This bitmap.
  Bitmap& operator=(Bitmap&& source) noexcept;
  /// Gives its image back to the registry.
  ~Bitmap();

  /// Whether the bitmap was made.
  /// \return Nothing if the bitmap was made; ErrorCode::out_of_memory if there
  /// was no memory for its pixels, ErrorCode::invalid_argument otherwise.
  [[nodiscard]] std::expected<void, Error> init_check() const;
  /// init_check() succeeded.
  /// \return Whether init_check() succeeded.
  [[nodiscard]] bool is_valid() const;

  /// The pixels to change; image() takes them anew the next time. It is this
  /// call that drops the image, not a write through the span: a span kept
  /// across image() changes pixels that image() no longer looks at, so fetch
  /// it anew after each image().
  /// \return The pixels, row after row, bits_length() bytes; empty for an
  /// invalid bitmap. Valid until the bitmap is assigned to, moved from or
  /// destroyed.
  [[nodiscard]] std::span<std::uint8_t> bits();
  /// The pixels.
  /// \return The pixels, row after row, bits_length() bytes; empty for an
  /// invalid bitmap.
  [[nodiscard]] std::span<const std::uint8_t> bits() const;
  /// Bytes of all rows.
  /// \return The number of bytes of all rows, padding included; 0 for an
  /// invalid bitmap.
  [[nodiscard]] std::size_t bits_length() const;
  /// Bytes of one row, with its padding.
  /// \return The number of bytes of one row, padding included; 0 for an invalid
  /// bitmap.
  [[nodiscard]] std::int32_t bytes_per_row() const;
  /// The pixel layout.
  /// \return The pixel layout; ColorSpace::no_color_space for an invalid
  /// bitmap.
  [[nodiscard]] ColorSpace color_space() const;
  /// The rectangle it was made with, at whole pixels.
  /// \return The rectangle, half-open, its size rounded up to whole pixels;
  /// empty for an invalid bitmap.
  [[nodiscard]] gfx::Rect bounds() const;
  /// NewGUI: the number of pixels in a row, 0 for an invalid bitmap. Exact
  /// where bounds().width() of a bitmap away from 0, 0 can lose a pixel to
  /// float rounding.
  /// \return The number of pixels in a row; 0 for an invalid bitmap.
  [[nodiscard]] std::int32_t pixel_width() const;
  /// NewGUI: the number of rows, 0 for an invalid bitmap; exact as
  /// pixel_width().
  /// \return The number of rows; 0 for an invalid bitmap.
  [[nodiscard]] std::int32_t pixel_height() const;
  /// NewGUI: the size its image() is drawn at beside a label, in logical
  /// pixels: the one set, else as many as the bitmap has pixels.
  /// \return The size, in logical pixels.
  [[nodiscard]] gfx::Size logical_size() const;
  /// NewGUI: sets logical_size(), for a bitmap drawn for a scale other than 1
  /// (gfx::Icon): 32 × 32 pixels of an icon that is 16 × 16 on the screen.
  /// \param size The size, in logical pixels.
  void set_logical_size(gfx::Size size);

  /// Converts \a data (rows of \a bytes_per_row bytes, or any_bytes_per_row for
  /// padded rows of the bitmap's width, in \a color_space) into its pixels,
  /// starting \a offset bytes into them; as far as both reach.
  /// \param data The source pixels, which stay the caller's. They may be this
  /// bitmap's own (bits()): they are read as they are before the call.
  /// \param bytes_per_row Bytes of one row of \a data; any_bytes_per_row for
  /// rows of the bitmap's width padded to four bytes.
  /// \param offset Where in the bitmap's pixels the data starts, in bytes; 0 to
  /// bits_length().
  /// \param color_space The pixel layout of \a data.
  /// \return Nothing on success; ErrorCode::invalid_argument if this bitmap is
  /// invalid, \a offset is out of range, \a bytes_per_row is otherwise not
  /// positive or \a color_space is not supported; ErrorCode::out_of_memory if
  /// \a data is this bitmap's own and cannot be copied.
  [[nodiscard]] std::expected<void, Error> import_bits(
      std::span<const std::uint8_t> data, std::int32_t bytes_per_row,
      std::int32_t offset, ColorSpace color_space);
  /// Converts the part of \a data at \a from of \a size pixels into its pixels
  /// at \a to, clipped to both.
  /// \param data The source pixels, which stay the caller's. They may be this
  /// bitmap's own (bits()): they are read as they are before the call.
  /// \param bytes_per_row Bytes of one row of \a data; any_bytes_per_row for
  /// rows of the bitmap's width padded to four bytes.
  /// \param color_space The pixel layout of \a data.
  /// \param from The top left of the part to copy, in pixels of \a data; the
  /// pixel it lies in (rounded down).
  /// \param to Where it goes, in pixels of the bitmap from its top left;
  /// rounded down as \a from.
  /// \param size The part's width and height, in pixels; not negative, rounded
  /// up to whole pixels.
  /// \return Nothing on success; ErrorCode::invalid_argument if this bitmap is
  /// invalid, \a size is negative or too large, \a bytes_per_row is otherwise
  /// not positive or \a color_space is not supported; ErrorCode::out_of_memory
  /// if \a data is this bitmap's own and cannot be copied.
  [[nodiscard]] std::expected<void, Error> import_bits(
      std::span<const std::uint8_t> data, std::int32_t bytes_per_row,
      ColorSpace color_space, gfx::Point from, gfx::Point to, gfx::Size size);
  /// Converts the pixels of \a bitmap, which must have the same bounds.
  /// \param bitmap The source bitmap.
  /// \return Nothing on success; ErrorCode::invalid_argument if this bitmap is
  /// invalid, \a bitmap is invalid or has other bounds.
  [[nodiscard]] std::expected<void, Error> import_bits(const Bitmap& bitmap);
  /// Converts the part of \a bitmap at \a from of \a size pixels into its
  /// pixels at \a to, clipped to both.
  /// \param bitmap The source bitmap; it may be this bitmap, whose content
  /// then moves (the part is read as it is before the call).
  /// \param from The top left of the part to copy, in pixels of \a bitmap from
  /// its top left.
  /// \param to Where it goes, in pixels of this bitmap from its top left.
  /// Both points are rounded down, as by the overload for raw data.
  /// \param size The part's width and height, in pixels; not negative, rounded
  /// up to whole pixels.
  /// \return Nothing on success; ErrorCode::invalid_argument if this bitmap is
  /// invalid, \a bitmap is invalid, or \a size is negative or too large;
  /// ErrorCode::out_of_memory if \a bitmap is this bitmap and cannot be copied.
  [[nodiscard]] std::expected<void, Error> import_bits(const Bitmap& bitmap,
                                                       gfx::Point from,
                                                       gfx::Point to,
                                                       gfx::Size size);

  /// NewGUI: the pixels as an image of gfx::ImageRegistry::get_default(), for
  /// Canvas::draw_image() (source rectangle in pixels from 0, 0); 0 for an
  /// invalid bitmap. The bitmap keeps the reference; changed pixels give a new
  /// image, made by the first image() after the non-const bits(), an
  /// import_bits() or an assignment to the bitmap. Not thread-safe, although
  /// const (see the class).
  /// \return The handle of the image, owned by the bitmap: the bitmap
  /// releases it with the next non-const bits(), import_bits(), assignment or
  /// its destruction; 0 for an invalid bitmap or if the image cannot be made.
  [[nodiscard]] gfx::ImageHandle image() const;

 private:
  void changed();
  // The members of \a source but its image; invalid if there is no memory.
  void copy_from(const Bitmap& source);

  std::vector<std::uint8_t> bits_;
  gfx::Rect bounds_{};
  std::int32_t width_ = 0;
  std::int32_t height_ = 0;
  std::int32_t bytes_per_row_ = 0;
  ColorSpace color_space_ = ColorSpace::no_color_space;
  // why there is no bitmap: no memory, not a wrong argument
  bool out_of_memory_ = false;
  // nullopt: a logical pixel per pixel
  std::optional<gfx::Size> logical_size_;
  // registered from the current pixels, or 0
  mutable gfx::ImageHandle image_ = 0;
};

/// \a bitmap as a PNG file (specification 19.1, S4), by the encoder of the
/// backend \a backend (empty: the preferred one; with Skia, SkPngEncoder);
/// not_supported if it has none, invalid_argument for an invalid bitmap.
/// \param bitmap The bitmap to encode.
/// \param backend The name of the backend whose encoder is used; empty for the
/// preferred one.
/// \return The bytes of the PNG file; ErrorCode::invalid_argument for an
/// invalid bitmap, ErrorCode::not_supported if the backend has no encoder,
/// ErrorCode::out_of_memory if there is no memory for the converted pixels, or
/// the error of creating the backend.
[[nodiscard]] LIBNGUI_EXPORT std::expected<std::vector<std::byte>, Error>
encode_png(const Bitmap& bitmap, std::string_view backend = {});

}  // namespace ngui::gfx
