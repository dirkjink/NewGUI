/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/test/image.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/private/color_conversion.hpp>
#include <libngui/private/foundation/byte_view.hpp>
#include <libngui/private/foundation/read_file.hpp>
#include <libngui/private/foundation/utf8_path.hpp>

#include <png.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ngui::test {

namespace {

bool fits_limits(std::int64_t width, std::int64_t height) {
  return width > 0 && height > 0 && width <= max_image_dimension &&
         height <= max_image_dimension && width * height <= max_image_pixels;
}

std::size_t offset(std::int32_t width, std::int32_t x, std::int32_t y) {
  return (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
          static_cast<std::size_t>(x)) *
         4;
}

// png_image is a C struct whose resources png_image_free() releases.
class PngImage {
 public:
  PngImage() {
    std::memset(&image_, 0, sizeof(image_));
    image_.version = PNG_IMAGE_VERSION;
  }

  ~PngImage() { png_image_free(&image_); }

  PngImage(const PngImage&) = delete;
  PngImage& operator=(const PngImage&) = delete;
  PngImage(PngImage&&) = delete;
  PngImage& operator=(PngImage&&) = delete;

  png_image* operator->() { return &image_; }

  png_image* get() { return &image_; }

  [[nodiscard]] std::string message() const {
    return {std::begin(image_.message),
            std::ranges::find(image_.message, '\0')};
  }

 private:
  png_image image_{};
};

}  // namespace

Image::Image(std::int32_t width, std::int32_t height, Rgba8 fill) {
  if (!fits_limits(width, height)) {
    return;
  }
  width_ = width;
  height_ = height;
  bytes_.resize(static_cast<std::size_t>(width) *
                static_cast<std::size_t>(height) * 4);
  for (std::size_t i = 0; i < bytes_.size(); i += 4) {
    bytes_[i] = fill.r;
    bytes_[i + 1] = fill.g;
    bytes_[i + 2] = fill.b;
    bytes_[i + 3] = fill.a;
  }
}

Image Image::from_cpu_pixels(const gfx::extension::CpuPixels& pixels) {
  Image image(pixels.width, pixels.height);
  if (image.is_empty() ||
      pixels.stride < static_cast<std::size_t>(pixels.width) * 4 ||
      pixels.bytes.size() <
          pixels.stride * static_cast<std::size_t>(pixels.height - 1) +
              static_cast<std::size_t>(pixels.width) * 4) {
    return {};
  }
  const bool bgra = pixels.format == gfx::extension::PixelFormat::bgra8_premul;
  for (std::int32_t y = 0; y < pixels.height; y++) {
    const std::span<const std::byte> row =
        pixels.bytes.subspan(static_cast<std::size_t>(y) * pixels.stride,
                             static_cast<std::size_t>(pixels.width) * 4);
    for (std::int32_t x = 0; x < pixels.width; x++) {
      const std::span<const std::byte> p =
          row.subspan(static_cast<std::size_t>(x) * 4, 4);
      const int c0 = static_cast<int>(p[0]);
      const int c1 = static_cast<int>(p[1]);
      const int c2 = static_cast<int>(p[2]);
      const int alpha = static_cast<int>(p[3]);
      const auto unpremultiply = [alpha](int value) {
        if (alpha == 0) {
          return std::uint8_t{0};
        }
        const int straight = (value * 255 + alpha / 2) / alpha;
        return static_cast<std::uint8_t>(straight > 255 ? 255 : straight);
      };
      const int red = bgra ? c2 : c0;
      const int blue = bgra ? c0 : c2;
      image.set(x, y,
                {.r = unpremultiply(red),
                 .g = unpremultiply(c1),
                 .b = unpremultiply(blue),
                 .a = static_cast<std::uint8_t>(alpha)});
    }
  }
  return image;
}

Image Image::from_bitmap(const gfx::Bitmap& bitmap) {
  if (!bitmap.is_valid()) {
    return {};
  }
  // the pixel counts: bounds().width() can lose a pixel away from 0, 0
  Image image(bitmap.pixel_width(), bitmap.pixel_height());
  if (image.is_empty()) {
    return image;
  }
  // B_RGBA32 lies in memory as B, G, R, A
  const std::size_t stride = static_cast<std::size_t>(image.width()) * 4;
  std::vector<std::uint8_t> bgra(stride *
                                 static_cast<std::size_t>(image.height()));
  if (!gfx::details::convert_bits(bitmap.bits(), bgra, bitmap.bytes_per_row(),
                                  static_cast<std::int32_t>(stride),
                                  bitmap.color_space(), gfx::ColorSpace::rgba32,
                                  0, 0, 0, 0, image.width(), image.height())
           .has_value()) {
    return {};
  }
  for (std::int32_t y = 0; y < image.height(); y++) {
    for (std::int32_t x = 0; x < image.width(); x++) {
      const std::span<const std::uint8_t> p =
          std::span(bgra).subspan((static_cast<std::size_t>(y) * stride) +
                                      (static_cast<std::size_t>(x) * 4),
                                  4);
      image.set(x, y, {.r = p[2], .g = p[1], .b = p[0], .a = p[3]});
    }
  }
  return image;
}

std::int32_t Image::width() const { return width_; }

std::int32_t Image::height() const { return height_; }

bool Image::is_empty() const { return bytes_.empty(); }

Rgba8 Image::at(std::int32_t x, std::int32_t y) const {
  if (x < 0 || y < 0 || x >= width_ || y >= height_) {
    return {};
  }
  const std::span<const std::uint8_t> p =
      std::span(bytes_).subspan(offset(width_, x, y), 4);
  return {.r = p[0], .g = p[1], .b = p[2], .a = p[3]};
}

void Image::set(std::int32_t x, std::int32_t y, Rgba8 pixel) {
  if (x < 0 || y < 0 || x >= width_ || y >= height_) {
    return;
  }
  const std::span<std::uint8_t> p =
      std::span(bytes_).subspan(offset(width_, x, y), 4);
  p[0] = pixel.r;
  p[1] = pixel.g;
  p[2] = pixel.b;
  p[3] = pixel.a;
}

std::span<const std::uint8_t> Image::bytes() const { return bytes_; }

gfx::extension::PixelData Image::pixels() const {
  return {.width = width_,
          .height = height_,
          .stride = static_cast<std::size_t>(width_) * 4,
          .bytes = bytes_};
}

std::expected<Image, Error> decode_png(std::span<const std::byte> data) {
  PngImage png;
  if (data.empty() || png_image_begin_read_from_memory(png.get(), data.data(),
                                                       data.size()) == 0) {
    return failure(ErrorCode::bad_data, "no PNG: " + png.message());
  }
  if (!fits_limits(png->width, png->height)) {
    return failure(ErrorCode::out_of_range, "PNG too large");
  }

  png->format = PNG_FORMAT_RGBA;
  Image image(static_cast<std::int32_t>(png->width),
              static_cast<std::int32_t>(png->height));
  std::vector<std::uint8_t> buffer(PNG_IMAGE_SIZE(*png.get()));
  if (png_image_finish_read(png.get(), nullptr, buffer.data(), 0, nullptr) ==
      0) {
    return failure(ErrorCode::bad_data, "broken PNG: " + png.message());
  }
  for (std::int32_t y = 0; y < image.height(); y++) {
    for (std::int32_t x = 0; x < image.width(); x++) {
      const std::span<const std::uint8_t> p =
          std::span(buffer).subspan(offset(image.width(), x, y), 4);
      image.set(x, y, {.r = p[0], .g = p[1], .b = p[2], .a = p[3]});
    }
  }
  return image;
}

std::expected<Image, Error> read_png(const std::filesystem::path& path) {
  // not through iterators over the file's buffer, which let its exception
  // out for a path that opens and cannot be read, a directory say
  const std::optional<std::vector<char>> chars = ngui::details::read_file(path);
  if (!chars.has_value()) {
    return failure(ErrorCode::io_error,
                   "cannot read " + ngui::details::utf8_from_path(path));
  }
  return decode_png(std::as_bytes(std::span(*chars)));
}

std::expected<std::vector<std::byte>, Error> encode_png(const Image& image) {
  if (image.is_empty()) {
    return failure(ErrorCode::invalid_argument, "empty image");
  }
  PngImage png;
  png->width = static_cast<png_uint_32>(image.width());
  png->height = static_cast<png_uint_32>(image.height());
  png->format = PNG_FORMAT_RGBA;
  png_alloc_size_t size = 0;
  if (png_image_write_to_memory(png.get(), nullptr, &size, 0,
                                image.bytes().data(), 0, nullptr) == 0) {
    return failure(ErrorCode::invalid_argument,
                   "cannot encode: " + png.message());
  }
  std::vector<std::byte> bytes(size);
  if (png_image_write_to_memory(png.get(), bytes.data(), &size, 0,
                                image.bytes().data(), 0, nullptr) == 0) {
    return failure(ErrorCode::invalid_argument,
                   "cannot encode: " + png.message());
  }
  bytes.resize(size);
  return bytes;
}

std::expected<void, Error> write_png(const Image& image,
                                     const std::filesystem::path& path) {
  const std::expected<std::vector<std::byte>, Error> bytes = encode_png(image);
  if (!bytes.has_value()) {
    return std::unexpected(bytes.error());
  }
  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  file.write(ngui::details::byte_pointer<char>(bytes->data()),
             static_cast<std::streamsize>(bytes->size()));
  if (!file) {
    return failure(ErrorCode::io_error,
                   "cannot write " + ngui::details::utf8_from_path(path));
  }
  return {};
}

}  // namespace ngui::test
