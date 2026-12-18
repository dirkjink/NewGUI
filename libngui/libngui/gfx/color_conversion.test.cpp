/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// details::convert_bits(), Haiku's ConvertBits(), with every color space as
// source and destination, offsets outside the buffers and buffers too short.

#include <libngui/gfx/private/color_conversion.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace {

using ngui::gfx::ColorSpace;
using ngui::gfx::details::bytes_per_row;
using ngui::gfx::details::convert_bits;

constexpr std::array<ColorSpace, 14> every_space = {
    ColorSpace::rgb32,      ColorSpace::rgba32,    ColorSpace::rgb24,
    ColorSpace::rgb16,      ColorSpace::rgb15,     ColorSpace::rgba15,
    ColorSpace::gray8,      ColorSpace::gray1,     ColorSpace::rgb32_big,
    ColorSpace::rgba32_big, ColorSpace::rgb24_big, ColorSpace::rgb16_big,
    ColorSpace::rgb15_big,  ColorSpace::rgba15_big};

// B, G, R, A of one rgba32 pixel.
using Pixel = std::array<std::uint8_t, 4>;

// \a pixel converted from rgba32 into \a space and back, in a row of
// \a width equal pixels; the first pixel of the result.
Pixel round_trip(const Pixel& pixel, ColorSpace space, std::int32_t width) {
  std::vector<std::uint8_t> source;
  for (std::int32_t i = 0; i < width; i++) {
    source.insert(source.end(), pixel.begin(), pixel.end());
  }
  const std::int32_t rgba_bpr = width * 4;
  const std::int32_t middle_bpr = bytes_per_row(space, width);
  std::vector<std::uint8_t> middle(static_cast<std::size_t>(middle_bpr));
  std::vector<std::uint8_t> back(source.size());
  EXPECT_TRUE(convert_bits(source, middle, rgba_bpr, middle_bpr,
                           ColorSpace::rgba32, space, 0, 0, 0, 0, width, 1)
                  .has_value());
  EXPECT_TRUE(convert_bits(middle, back, middle_bpr, rgba_bpr, space,
                           ColorSpace::rgba32, 0, 0, 0, 0, width, 1)
                  .has_value());
  return {back[0], back[1], back[2], back[3]};
}

TEST(ColorConversionTest, EveryColorSpaceKeepsAPrimaryColor) {
  // What is tested: convert_bits() of an opaque red and an opaque blue
  // pixel from rgba32 into every color space and back, and of an opaque
  // red pixel from each color space into every other one and back to
  // rgba32.
  // Success criteria: The color spaces with color give red and blue back
  // with their full component above 0xf0 and the others 0, opaque; gray8
  // gives the brightness of red (0x4c) in all three components; gray1 gives
  // black for both (below half brightness); every pair of spaces with color
  // keeps red red.
  // Why it matters: BBitmap::ImportBits() and the image import of the test
  // kit convert through these routines (specification 12.1); each source
  // and destination layout has its own shifts and masks.
  //
  // Given
  const Pixel red = {0, 0, 0xff, 0xff};
  const Pixel blue = {0xff, 0, 0, 0xff};
  const auto is_gray = [](ColorSpace space) {
    return space == ColorSpace::gray8 || space == ColorSpace::gray1;
  };

  for (const ColorSpace space : every_space) {
    // When
    const Pixel red_back = round_trip(red, space, 9);
    const Pixel blue_back = round_trip(blue, space, 9);

    // Then
    const int name = static_cast<int>(space);
    EXPECT_EQ(red_back[3], 0xff) << name;
    if (space == ColorSpace::gray8) {
      EXPECT_EQ(red_back, (Pixel{0x4c, 0x4c, 0x4c, 0xff})) << name;
    } else if (space == ColorSpace::gray1) {
      EXPECT_EQ(red_back, (Pixel{0, 0, 0, 0xff})) << name;
      EXPECT_EQ(blue_back, (Pixel{0, 0, 0, 0xff})) << name;
    } else {
      EXPECT_GE(red_back[2], 0xf0) << name;
      EXPECT_EQ(red_back[1], 0) << name;
      EXPECT_EQ(red_back[0], 0) << name;
      EXPECT_GE(blue_back[0], 0xf0) << name;
      EXPECT_EQ(blue_back[2], 0) << name;
    }
  }
  for (const ColorSpace from : every_space) {
    for (const ColorSpace to : every_space) {
      if (is_gray(from) || is_gray(to)) {
        continue;
      }
      std::vector<std::uint8_t> source(
          static_cast<std::size_t>(bytes_per_row(from, 1)));
      std::vector<std::uint8_t> middle(
          static_cast<std::size_t>(bytes_per_row(to, 1)));
      std::array<std::uint8_t, 4> back{};
      const std::array<std::uint8_t, 4> red_pixel = {0, 0, 0xff, 0xff};
      ASSERT_TRUE(convert_bits(red_pixel, source, 4,
                               static_cast<std::int32_t>(source.size()),
                               ColorSpace::rgba32, from, 0, 0, 0, 0, 1, 1)
                      .has_value());
      ASSERT_TRUE(convert_bits(source, middle,
                               static_cast<std::int32_t>(source.size()),
                               static_cast<std::int32_t>(middle.size()), from,
                               to, 0, 0, 0, 0, 1, 1)
                      .has_value());
      ASSERT_TRUE(convert_bits(middle, back,
                               static_cast<std::int32_t>(middle.size()), 4, to,
                               ColorSpace::rgba32, 0, 0, 0, 0, 1, 1)
                      .has_value());
      EXPECT_GE(back[2], 0xf0)
          << static_cast<int>(from) << " -> " << static_cast<int>(to);
      EXPECT_EQ(back[0], 0)
          << static_cast<int>(from) << " -> " << static_cast<int>(to);
    }
  }
}

TEST(ColorConversionTest, BadArgumentsAreRejected) {
  // What is tested: convert_bits() with a negative width, height or row
  // length and with no_color_space as source or destination.
  // Success criteria: Each fails with ErrorCode::invalid_argument; the
  // destination is not touched.
  // Why it matters: The sizes come from the caller of ImportBits(); a bad
  // one must be an error, not a read outside the buffers.
  //
  // Given
  const std::array<std::uint8_t, 16> source{};
  std::array<std::uint8_t, 16> dest{};
  dest.fill(7);
  const auto fails = [&](std::int32_t source_bpr, std::int32_t dest_bpr,
                         ColorSpace from, ColorSpace to, std::int32_t width,
                         std::int32_t height) {
    const auto result = convert_bits(source, dest, source_bpr, dest_bpr, from,
                                     to, 0, 0, 0, 0, width, height);
    return !result.has_value() &&
           result.error().code == ngui::ErrorCode::invalid_argument;
  };

  // When / Then
  EXPECT_TRUE(fails(8, 8, ColorSpace::rgba32, ColorSpace::rgba32, -1, 1));
  EXPECT_TRUE(fails(8, 8, ColorSpace::rgba32, ColorSpace::rgba32, 1, -1));
  EXPECT_TRUE(fails(-8, 8, ColorSpace::rgba32, ColorSpace::rgba32, 1, 1));
  EXPECT_TRUE(fails(8, -8, ColorSpace::rgba32, ColorSpace::rgba32, 1, 1));
  EXPECT_TRUE(
      fails(8, 8, ColorSpace::no_color_space, ColorSpace::rgba32, 1, 1));
  EXPECT_TRUE(
      fails(8, 8, ColorSpace::rgba32, ColorSpace::no_color_space, 1, 1));
  EXPECT_EQ(dest[0], 7);
}

TEST(ColorConversionTest, OffsetsAndShortBuffersAreClipped) {
  // What is tested: convert_bits() of 2 × 2 gray8 pixels with the source
  // and the destination offset above and left of the other buffer, with a
  // first row below either buffer, with a start past the end of a buffer,
  // and, for every color space as source and as destination, with a
  // buffer that ends inside the converted pixels; gray1 copied to gray1.
  // Success criteria: A negative source offset moves the destination and
  // a negative destination offset the source, so the pixels that overlap
  // land where they belong; rows and starts outside a buffer convert
  // nothing; a short buffer stops the conversion at its end without
  // writing past it; gray1 to gray1 keeps the bits.
  // Why it matters: Haiku's ConvertBits() read and wrote past the ends of
  // its buffers in these cases; NewGUI clips every access (see the notes in
  // color_conversion.cpp).
  //
  // Given
  const std::array<std::uint8_t, 4> gray = {10, 20, 30, 40};
  const auto convert = [&gray](std::int32_t from_x, std::int32_t from_y,
                               std::int32_t to_x, std::int32_t to_y) {
    std::array<std::uint8_t, 4> dest{};
    EXPECT_TRUE(convert_bits(gray, dest, 2, 2, ColorSpace::gray8,
                             ColorSpace::gray8, from_x, from_y, to_x, to_y, 2,
                             2)
                    .has_value());
    return dest;
  };
  // a buffer of one pixel and one byte of \a space, or one byte (8
  // pixels) of gray1
  const auto short_size = [](ColorSpace space) {
    return space == ColorSpace::gray1
               ? std::size_t{1}
               : static_cast<std::size_t>(
                     ngui::gfx::details::raw_bytes_per_row(space, 1)) +
                     1;
  };

  // When / Then
  EXPECT_EQ(convert(0, -1, 0, 0), (std::array<std::uint8_t, 4>{0, 0, 10, 20}));
  EXPECT_EQ(convert(0, 0, 0, -1), (std::array<std::uint8_t, 4>{30, 40, 0, 0}));
  EXPECT_EQ(convert(-1, 0, 0, 0), (std::array<std::uint8_t, 4>{0, 10, 0, 30}));
  EXPECT_EQ(convert(0, 0, -1, 0), (std::array<std::uint8_t, 4>{20, 0, 40, 0}));
  EXPECT_EQ(convert(0, 3, 0, 0), (std::array<std::uint8_t, 4>{}));
  EXPECT_EQ(convert(0, 0, 0, 3), (std::array<std::uint8_t, 4>{}));
  EXPECT_EQ(convert(0, 2, 0, 0), (std::array<std::uint8_t, 4>{}));
  EXPECT_EQ(convert(0, 0, 0, 2), (std::array<std::uint8_t, 4>{}));

  for (const ColorSpace space : every_space) {
    // rows of 10 pixels, the buffer of the other side too short
    const std::int32_t bpr = bytes_per_row(space, 10);
    const std::vector<std::uint8_t> pixels(std::size_t{40}, 0xff);
    std::vector<std::uint8_t> guarded(short_size(space) + 1, 0);
    guarded.back() = 0x5a;
    EXPECT_TRUE(convert_bits(pixels,
                             std::span(guarded).first(guarded.size() - 1), 40,
                             bpr, ColorSpace::rgba32, space, 0, 0, 0, 0, 10, 1)
                    .has_value());
    EXPECT_EQ(guarded.back(), 0x5a) << static_cast<int>(space);

    const std::vector<std::uint8_t> short_source(short_size(space), 0);
    std::vector<std::uint8_t> dest(40, 0x77);
    EXPECT_TRUE(convert_bits(short_source, dest, bpr, 40, space,
                             ColorSpace::rgba32, 0, 0, 0, 0, 10, 1)
                    .has_value());
    EXPECT_EQ(dest[39], 0x77) << static_cast<int>(space);
  }

  const std::array<std::uint8_t, 1> bits = {0xa5};
  std::array<std::uint8_t, 1> copied{};
  EXPECT_TRUE(convert_bits(bits, copied, 1, 1, ColorSpace::gray1,
                           ColorSpace::gray1, 0, 0, 0, 0, 8, 1)
                  .has_value());
  EXPECT_EQ(copied[0], 0xa5);
}

}  // namespace
