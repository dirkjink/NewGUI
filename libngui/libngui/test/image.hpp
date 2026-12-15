/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Image: RGBA pixels in tests, read from and written to PNG files.

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/export_testkit.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/extension/backend.hpp>

namespace ngui::test {

/// One pixel: RGBA, 8 bits per component, not premultiplied.
struct Rgba8 {
  std::uint8_t r = 0;  ///< Red.
  std::uint8_t g = 0;  ///< Green.
  std::uint8_t b = 0;  ///< Blue.
  std::uint8_t a = 0;  ///< Alpha, 255 is opaque.

  /// All four components equal.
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
  Image(std::int32_t width, std::int32_t height, Rgba8 fill = {});

  /// A copy of the pixels of a CPU surface, converted to RGBA and
  /// unpremultiplied.
  static Image from_cpu_pixels(const gfx::extension::CpuPixels& pixels);
  /// A copy of \a bitmap's pixels in RGBA, e.g. of a Window::snapshot(); empty
  /// for an invalid bitmap.
  static Image from_bitmap(const gfx::Bitmap& bitmap);

  /// Width in pixels.
  [[nodiscard]] std::int32_t width() const;
  /// Height in pixels.
  [[nodiscard]] std::int32_t height() const;
  /// No pixels.
  [[nodiscard]] bool is_empty() const;

  /// The pixel at (\a x, \a y); transparent black outside.
  [[nodiscard]] Rgba8 at(std::int32_t x, std::int32_t y) const;
  /// Sets the pixel at (\a x, \a y); ignored outside.
  void set(std::int32_t x, std::int32_t y, Rgba8 pixel);

  /// Width × height × 4 bytes.
  [[nodiscard]] std::span<const std::uint8_t> bytes() const;
  /// The bytes as PixelData, e.g. for ImageRegistry::add().
  [[nodiscard]] gfx::extension::PixelData pixels() const;

  /// Same size and same bytes.
  bool operator==(const Image& other) const = default;

 private:
  std::int32_t width_ = 0;
  std::int32_t height_ = 0;
  std::vector<std::uint8_t> bytes_;
};

/// Decodes a PNG of any color type and depth to RGBA8. Fails with bad_data if
/// \a data is no PNG, and with out_of_range if the image exceeds
/// max_image_dimension or max_image_pixels.
LIBNGUI_TESTKIT_EXPORT
std::expected<Image, Error> decode_png(std::span<const std::byte> data);

/// Reads and decodes the PNG file at \a path; io_error if it cannot be read.
LIBNGUI_TESTKIT_EXPORT
std::expected<Image, Error> read_png(const std::filesystem::path& path);

/// Encodes \a image as an 8-bit RGBA PNG. The same image gives the same bytes
/// with the same libpng and zlib.
LIBNGUI_TESTKIT_EXPORT
std::expected<std::vector<std::byte>, Error> encode_png(const Image& image);

/// Encodes \a image and writes it to \a path, replacing the file.
LIBNGUI_TESTKIT_EXPORT
std::expected<void, Error> write_png(const Image& image,
                                     const std::filesystem::path& path);

}  // namespace ngui::test
