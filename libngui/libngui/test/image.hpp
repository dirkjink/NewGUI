/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Image: RGBA pixels in tests, read from and written to PNG files.

#include <libngui/error.hpp>
#include <libngui/export_testkit.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/extension/backend.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <vector>

namespace ngui::test {

/// One pixel: RGBA, 8 bits per component, not premultiplied.
struct Rgba8 {
  std::uint8_t r = 0;  ///< Red.
  std::uint8_t g = 0;  ///< Green.
  std::uint8_t b = 0;  ///< Blue.
  std::uint8_t a = 0;  ///< Alpha, 255 is opaque.

  /// All four components equal.
  /// \param other The pixel to compare with.
  /// \return true if all four components are equal.
  constexpr bool operator==(const Rgba8& other) const = default;
};

/// The largest width or height an Image may have, in pixels.
inline constexpr std::int32_t max_image_dimension = 16384;

/// The largest number of pixels an Image may have (16 M, 64 MB).
inline constexpr std::int64_t max_image_pixels = std::int64_t{1} << 24;

/// A picture for the test kit (specification 20.5, 21): RGBA8, not
/// premultiplied, rows from top to bottom without padding, as a PNG holds it.
/// Rendered results, references and difference images are Images.
class LIBNGUI_TESTKIT_EXPORT Image {
 public:
  /// An empty image, 0 × 0.
  Image() = default;
  /// \a width × \a height pixels of \a fill; empty if a dimension is not
  /// positive or the size exceeds the limits.
  /// \param width Width in pixels, at most max_image_dimension.
  /// \param height Height in pixels, at most max_image_dimension.
  /// \param fill The color of every pixel; transparent black by default.
  Image(std::int32_t width, std::int32_t height, Rgba8 fill = {});

  /// A copy of the pixels of a CPU surface, converted to RGBA and
  /// unpremultiplied.
  /// \param pixels The surface's pixels; only read during the call.
  /// \return The image; empty if \a pixels is empty, too large or has too few
  /// bytes for its size and stride.
  [[nodiscard]] static Image from_cpu_pixels(
      const gfx::extension::CpuPixels& pixels);
  /// A copy of \a bitmap's pixels in RGBA, e.g. of a Window::snapshot(); empty
  /// for an invalid bitmap.
  /// \param bitmap The bitmap to copy.
  /// \return The image; empty for an invalid bitmap.
  [[nodiscard]] static Image from_bitmap(const gfx::Bitmap& bitmap);

  /// Width in pixels.
  /// \return The width in pixels; 0 for an empty image.
  [[nodiscard]] std::int32_t width() const;
  /// Height in pixels.
  /// \return The height in pixels; 0 for an empty image.
  [[nodiscard]] std::int32_t height() const;
  /// No pixels.
  /// \return true if the image has no pixels.
  [[nodiscard]] bool is_empty() const;

  /// The pixel at (\a x, \a y); transparent black outside.
  /// \param x Column in pixels, from 0 at the left.
  /// \param y Row in pixels, from 0 at the top.
  /// \return The pixel; transparent black outside the image.
  [[nodiscard]] Rgba8 at(std::int32_t x, std::int32_t y) const;
  /// Sets the pixel at (\a x, \a y); ignored outside.
  /// \param x Column in pixels, from 0 at the left.
  /// \param y Row in pixels, from 0 at the top.
  /// \param pixel The new value.
  void set(std::int32_t x, std::int32_t y, Rgba8 pixel);

  /// Width × height × 4 bytes.
  /// \return The RGBA bytes, rows from top to bottom without padding; valid
  /// until the image changes or is destroyed.
  [[nodiscard]] std::span<const std::uint8_t> bytes() const;
  /// The bytes as PixelData, e.g. for ImageRegistry::add().
  /// \return A view of the bytes, not a copy; valid until the image changes or
  /// is destroyed.
  [[nodiscard]] gfx::extension::PixelData pixels() const;

  /// Same size and same bytes.
  /// \param other The image to compare with.
  /// \return true if both have the same size and the same bytes.
  bool operator==(const Image& other) const = default;

 private:
  std::int32_t width_ = 0;
  std::int32_t height_ = 0;
  std::vector<std::uint8_t> bytes_;
};

/// Decodes a PNG of any color type and depth to RGBA8. Fails with bad_data if
/// \a data is no PNG, and with out_of_range if the image exceeds
/// max_image_dimension or max_image_pixels.
/// \param data The PNG file's bytes.
/// \return The image; ErrorCode::bad_data if \a data is no PNG,
/// ErrorCode::out_of_range if the image is too large.
[[nodiscard]] LIBNGUI_TESTKIT_EXPORT std::expected<Image, Error> decode_png(
    std::span<const std::byte> data);

/// Reads and decodes the PNG file at \a path; io_error if it cannot be read.
/// \param path The PNG file.
/// \return The image; ErrorCode::io_error if the file cannot be read, else the
/// errors of decode_png().
[[nodiscard]] LIBNGUI_TESTKIT_EXPORT std::expected<Image, Error> read_png(
    const std::filesystem::path& path);

/// Encodes \a image as an 8-bit RGBA PNG. The same image gives the same bytes
/// with the same libpng and zlib.
/// \param image The image to encode; must not be empty.
/// \return The PNG file's bytes; ErrorCode::invalid_argument for an empty
/// image or if libpng cannot encode it.
[[nodiscard]] LIBNGUI_TESTKIT_EXPORT
    std::expected<std::vector<std::byte>, Error>
    encode_png(const Image& image);

/// Encodes \a image and writes it to \a path, replacing the file.
/// \param image The image to write; must not be empty.
/// \param path The file to write; replaced if it exists.
/// \return Nothing on success; the errors of encode_png(), or
/// ErrorCode::io_error if the file cannot be written.
[[nodiscard]] LIBNGUI_TESTKIT_EXPORT std::expected<void, Error> write_png(
    const Image& image, const std::filesystem::path& path);

}  // namespace ngui::test
