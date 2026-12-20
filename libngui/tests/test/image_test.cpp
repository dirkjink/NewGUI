/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/test/image.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;

// The CRC-32 of PNG chunks (ISO 3309).
std::uint32_t crc32(std::span<const std::byte> bytes) {
  std::uint32_t crc = 0xffffffffU;
  for (const std::byte byte : bytes) {
    crc ^= static_cast<std::uint32_t>(byte);
    for (int bit = 0; bit < 8; bit++) {
      crc = (crc >> 1) ^ (0xedb88320U & (0U - (crc & 1U)));
    }
  }
  return crc ^ 0xffffffffU;
}

TEST(ImageTest, PngRoundTripKeepsEveryByte) {
  // What is tested: encode_png() and decode_png() of a 3 × 2 image with
  // opaque, transparent and half transparent pixels, and write_png() and
  // read_png() through a file.
  // Success criteria: Both round trips give the same image byte for byte;
  // encoding twice gives the same bytes; a semi-transparent pixel keeps
  // its unpremultiplied color.
  // Why it matters: References are PNG files; a lossy or nondeterministic
  // round trip would make snapshots fail or churn.
  //
  // Given
  Image image(3, 2, {.r = 255, .g = 255, .b = 255, .a = 255});
  image.set(0, 0, {.r = 255, .g = 0, .b = 0, .a = 255});
  image.set(1, 0, {.r = 0, .g = 0, .b = 0, .a = 0});
  image.set(2, 1, {.r = 10, .g = 200, .b = 30, .a = 128});
  const std::filesystem::path file =
      std::filesystem::temp_directory_path() / "ngui-image-test.png";

  // When
  const auto encoded = encode_png(image);
  const auto again = encode_png(image);
  const auto decoded = decode_png(*encoded);
  ASSERT_TRUE(write_png(image, file).has_value());
  const auto read = read_png(file);
  std::filesystem::remove(file);

  // Then
  ASSERT_TRUE(encoded.has_value());
  EXPECT_EQ(*encoded, *again);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(*decoded, image);
  EXPECT_EQ(decoded->at(2, 1), (Rgba8{10, 200, 30, 128}));
  ASSERT_TRUE(read.has_value());
  EXPECT_EQ(*read, image);
}

TEST(ImageTest, BadInputIsAnErrorNotACrash) {
  // What is tested: decode_png() of empty data, of bytes that are no PNG, of
  // a truncated PNG and of a PNG header that claims 100000 × 100000
  // pixels; read_png() of a missing file and of a directory; an Image
  // larger than the limits.
  // Success criteria: bad_data for the first three, out_of_range for the
  // huge one (before any allocation), io_error for the missing file and
  // for the directory, an empty Image for the oversized one.
  // Why it matters: References come from files that may be damaged or
  // replaced; the test kit must report that, not allocate 40 GB. A
  // directory opens for reading on Linux and fails at the first read:
  // read through iterators over the file's buffer, that was an exception
  // (systemic pattern 3 of the defect analysis 2026-12-19T12-40-14).
  //
  // Given
  const Image tiny(2, 2, {.r = 1, .g = 2, .b = 3, .a = 255});
  std::vector<std::byte> png = *encode_png(tiny);
  const std::vector<std::byte> truncated(
      png.begin(), png.begin() + static_cast<std::ptrdiff_t>(png.size() / 2));
  std::vector<std::byte> huge = png;
  // The IHDR data start at byte 16 with width and height, big-endian; its
  // CRC over type and data (bytes 12 to 28) follows at byte 29.
  const std::array<std::uint8_t, 8> size = {0, 1, 0x86, 0xa0, 0, 1, 0x86, 0xa0};
  for (std::size_t i = 0; i < size.size(); i++) {
    huge[16 + i] = static_cast<std::byte>(size.at(i));
  }
  const std::uint32_t crc = crc32(std::span(huge).subspan(12, 17));
  for (std::size_t i = 0; i < 4; i++) {
    huge[29 + i] = static_cast<std::byte>(crc >> (24 - 8 * i));
  }
  const std::array<std::byte, 4> garbage = {std::byte{1}, std::byte{2},
                                            std::byte{3}, std::byte{4}};

  // When / Then
  EXPECT_EQ(decode_png({}).error().code, ErrorCode::bad_data);
  EXPECT_EQ(decode_png(garbage).error().code, ErrorCode::bad_data);
  EXPECT_EQ(decode_png(truncated).error().code, ErrorCode::bad_data);
  EXPECT_EQ(decode_png(huge).error().code, ErrorCode::out_of_range);
  EXPECT_EQ(read_png("/nonexistent/ngui.png").error().code,
            ErrorCode::io_error);
  const auto directory = read_png(std::filesystem::temp_directory_path());
  ASSERT_FALSE(directory.has_value());
  EXPECT_EQ(directory.error().code, ErrorCode::io_error);
  EXPECT_TRUE(Image(max_image_dimension + 1, 1).is_empty());
  EXPECT_TRUE(Image(8192, 8192).is_empty());
  EXPECT_EQ(encode_png(Image()).error().code, ErrorCode::invalid_argument);
}

TEST(ImageTest, CpuPixelsAreUnpremultiplied) {
  // What is tested: Image::from_cpu_pixels() for BGRA and RGBA surfaces with
  // a row stride larger than the width.
  // Success criteria: Components are reordered to RGBA; premultiplied
  // (64, 0, 0, 128) becomes (128, 0, 0, 128); alpha 0 becomes transparent
  // black; the padding at the end of a row is skipped.
  // Why it matters: Skia renders into premultiplied BGRA on x86; PNG
  // files and the comparison work on straight RGBA (specification 9).
  //
  // Given: 2 × 2 pixels, stride 12 (one padding pixel per row).
  std::array<std::byte, 24> bytes{};
  const auto put = [&](std::size_t offset, std::uint8_t c0, std::uint8_t c1,
                       std::uint8_t c2, std::uint8_t alpha) {
    bytes.at(offset) = std::byte{c0};
    bytes.at(offset + 1) = std::byte{c1};
    bytes.at(offset + 2) = std::byte{c2};
    bytes.at(offset + 3) = std::byte{alpha};
  };
  put(0, 0, 0, 255, 255);
  put(4, 0, 0, 64, 128);
  put(12, 9, 9, 9, 0);
  put(16, 255, 255, 255, 255);
  const gfx::extension::CpuPixels bgra = {
      .width = 2,
      .height = 2,
      .stride = 12,
      .format = gfx::extension::PixelFormat::bgra8_premul,
      .bytes = bytes};
  const gfx::extension::CpuPixels rgba = {
      .width = 2,
      .height = 2,
      .stride = 12,
      .format = gfx::extension::PixelFormat::rgba8_premul,
      .bytes = bytes};

  // When
  const Image from_bgra = Image::from_cpu_pixels(bgra);
  const Image from_rgba = Image::from_cpu_pixels(rgba);

  // Then
  EXPECT_EQ(from_bgra.at(0, 0), (Rgba8{255, 0, 0, 255}));
  EXPECT_EQ(from_bgra.at(1, 0), (Rgba8{128, 0, 0, 128}));
  EXPECT_EQ(from_bgra.at(0, 1), (Rgba8{0, 0, 0, 0}));
  EXPECT_EQ(from_bgra.at(1, 1), (Rgba8{255, 255, 255, 255}));
  EXPECT_EQ(from_rgba.at(0, 0), (Rgba8{0, 0, 255, 255}));
  EXPECT_EQ(from_rgba.at(1, 0), (Rgba8{0, 0, 128, 128}));
}

TEST(ImageTest, BitmapsAwayFromTheOriginKeepEveryPixel) {
  // What is tested: Image::from_bitmap() of an rgba32 bitmap with bounds
  // {4048.1877, 0, 4219.6436, 2}, 172 × 2 pixels, whose last pixel of the
  // first row is opaque red.
  // Success criteria: The image is 172 × 2 and has the red pixel at
  // (171, 0).
  // Why it matters: bounds().width() is 171.99976 in float; the width
  // truncated from it lost the last column of a snapshot.
  //
  // Given
  gfx::Bitmap bitmap({4048.1877F, 0, 4219.6436F, 2}, gfx::ColorSpace::rgba32);
  const std::span<std::uint8_t> last =
      bitmap.bits().subspan(std::size_t{171} * 4, 4);
  last[2] = 255;
  last[3] = 255;

  // When
  const Image image = Image::from_bitmap(bitmap);

  // Then
  EXPECT_EQ(image.width(), 172);
  EXPECT_EQ(image.height(), 2);
  ASSERT_EQ(image.width(), 172);
  EXPECT_EQ(image.at(171, 0), (Rgba8{255, 0, 0, 255}));
}

TEST(ImageTest, PixelsOutsideAndShortBuffersAreRefused) {
  // What is tested: Images of zero or negative size; at() and set() left
  // of, above, right of and below an image; pixels() of an image;
  // from_cpu_pixels() of zero width, of a stride shorter than a row and
  // of too few bytes; from_bitmap() of an invalid bitmap; write_png() of
  // an empty image and into a missing directory.
  // Success criteria: The sizes give empty images. Outside, at() is the
  // empty pixel and set() changes nothing. pixels() has the image's size,
  // a stride of four bytes per pixel and its bytes. The short buffers and
  // the invalid bitmap give empty images. The empty image cannot be
  // written (invalid_argument), the missing directory is io_error.
  // Why it matters: Images come from backends and files; wrong sizes
  // must give an empty image, not a read past a buffer.
  //
  // Given
  Image image(2, 2, {.r = 1, .g = 2, .b = 3, .a = 4});
  const std::vector<std::byte> bytes(8, std::byte{0xff});
  const auto cpu = [&bytes](std::int32_t width, std::size_t stride,
                            std::size_t size) {
    return gfx::extension::CpuPixels{
        .width = width,
        .height = 2,
        .stride = stride,
        .format = gfx::extension::PixelFormat::rgba8_premul,
        .bytes = std::span(bytes).first(size)};
  };
  const gfx::Bitmap invalid(gfx::Rect{0, 0, -1, -1}, gfx::ColorSpace::rgba32);

  // When
  for (const auto& [x, y] : std::vector<std::pair<std::int32_t, std::int32_t>>{
           {-1, 0}, {0, -1}, {2, 0}, {0, 2}}) {
    image.set(x, y, {.r = 9, .g = 9, .b = 9, .a = 9});
  }
  const gfx::extension::PixelData pixels = image.pixels();

  // Then
  EXPECT_TRUE(Image(0, 1).is_empty());
  EXPECT_TRUE(Image(1, 0).is_empty());
  EXPECT_TRUE(Image(-1, -1).is_empty());
  EXPECT_EQ(image.at(-1, 0), Rgba8{});
  EXPECT_EQ(image.at(0, -1), Rgba8{});
  EXPECT_EQ(image.at(2, 0), Rgba8{});
  EXPECT_EQ(image.at(0, 2), Rgba8{});
  for (std::int32_t y = 0; y < 2; y++) {
    for (std::int32_t x = 0; x < 2; x++) {
      EXPECT_EQ(image.at(x, y), (Rgba8{.r = 1, .g = 2, .b = 3, .a = 4}));
    }
  }
  EXPECT_EQ(pixels.width, 2);
  EXPECT_EQ(pixels.height, 2);
  EXPECT_EQ(pixels.stride, 8U);
  EXPECT_EQ(pixels.bytes.size(), 16U);
  EXPECT_TRUE(Image::from_cpu_pixels(cpu(0, 8, 8)).is_empty());
  EXPECT_TRUE(Image::from_cpu_pixels(cpu(2, 4, 8)).is_empty());
  EXPECT_TRUE(Image::from_cpu_pixels(cpu(2, 8, 8)).is_empty());
  EXPECT_FALSE(Image::from_cpu_pixels(cpu(1, 4, 8)).is_empty());
  EXPECT_TRUE(Image::from_bitmap(invalid).is_empty());
  EXPECT_EQ(write_png(Image(), "ngui-empty.png").error().code,
            ErrorCode::invalid_argument);
  EXPECT_EQ(write_png(image, std::filesystem::temp_directory_path() /
                                 "ngui-missing-directory" / "image.png")
                .error()
                .code,
            ErrorCode::io_error);
}

}  // namespace
