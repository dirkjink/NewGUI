// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include "support/address_space_limit.hpp"
#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/image_registry.hpp>
#include <libngui/gfx/picture.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <limits>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace {

using namespace ngui;

// The bytes of \a bitmap's first row, its first \a count bytes.
std::vector<std::uint8_t> first_bytes(const gfx::Bitmap& bitmap,
                                      std::size_t count) {
  const std::span<const std::uint8_t> bits = bitmap.bits();
  return {bits.begin(), bits.begin() + static_cast<std::ptrdiff_t>(count)};
}

// A one pixel B_RGBA32 bitmap holding \a b, \a g, \a r, \a a.
gfx::Bitmap one_pixel(std::uint8_t b, std::uint8_t g, std::uint8_t r,
                      std::uint8_t a) {
  gfx::Bitmap bitmap({0, 0, 1, 1}, gfx::ColorSpace::rgba32);
  const std::span<std::uint8_t> bits = bitmap.bits();
  bits[0] = b;
  bits[1] = g;
  bits[2] = r;
  bits[3] = a;
  return bitmap;
}

TEST(BitmapTest, RowsArePaddedToFourBytes) {
  // What is tested: Bitmaps of 5 × 3 in B_RGB32, B_RGB24, B_RGB16 and
  // B_GRAY8, of 9 × 3 in B_GRAY1; one of 10.2 × 3 at (5, 5); one with 100
  // bytes per row; bitmaps that cannot be made: empty bounds, no color
  // space, too few bytes per row, too large.
  // Success criteria: Haiku's rows: the bytes the pixels need (20, 15, 10,
  // 5, 2) padded to four (20, 16, 12, 8, 4), all pixels zero. Bounds are
  // rounded up to whole pixels (11 wide) and keep their origin. A larger
  // row length given is used. The others fail init_check() with
  // invalid_argument and have no bits.
  // Why it matters: Code that fills bitmaps row by row relies on Haiku's
  // row lengths.
  //
  // Given / When
  const gfx::Bitmap rgb32({0, 0, 5, 3}, gfx::ColorSpace::rgb32);
  const gfx::Bitmap rgb24({0, 0, 5, 3}, gfx::ColorSpace::rgb24);
  const gfx::Bitmap rgb16({0, 0, 5, 3}, gfx::ColorSpace::rgb16);
  const gfx::Bitmap gray8({0, 0, 5, 3}, gfx::ColorSpace::gray8);
  const gfx::Bitmap gray1({0, 0, 9, 3}, gfx::ColorSpace::gray1);
  const gfx::Bitmap rounded({5, 5, 15.2F, 8}, gfx::ColorSpace::rgba32);
  const gfx::Bitmap wide({0, 0, 5, 3}, gfx::ColorSpace::rgb32, 100);
  const gfx::Bitmap empty({0, 0, 0, 3}, gfx::ColorSpace::rgb32);
  const gfx::Bitmap none({0, 0, 5, 3}, gfx::ColorSpace::no_color_space);
  const gfx::Bitmap narrow({0, 0, 5, 3}, gfx::ColorSpace::rgb32, 19);
  const gfx::Bitmap huge({0, 0, 100000, 100000}, gfx::ColorSpace::rgb32);

  // Then
  EXPECT_TRUE(rgb32.is_valid());
  EXPECT_EQ(rgb32.bytes_per_row(), 20);
  EXPECT_EQ(rgb24.bytes_per_row(), 16);
  EXPECT_EQ(rgb16.bytes_per_row(), 12);
  EXPECT_EQ(gray8.bytes_per_row(), 8);
  EXPECT_EQ(gray1.bytes_per_row(), 4);
  EXPECT_EQ(rgb24.bits_length(), 48U);
  EXPECT_EQ(rgb24.color_space(), gfx::ColorSpace::rgb24);
  bool zeros = true;
  for (const std::uint8_t byte : rgb24.bits()) {
    zeros = zeros && byte == 0;
  }
  EXPECT_TRUE(zeros);
  EXPECT_EQ(rounded.bounds(), (gfx::Rect{5, 5, 16, 8}));
  EXPECT_EQ(rounded.bytes_per_row(), 44);
  EXPECT_EQ(wide.bytes_per_row(), 100);
  EXPECT_EQ(wide.bits_length(), 300U);
  for (const gfx::Bitmap* bad : {&empty, &none, &narrow, &huge}) {
    EXPECT_FALSE(bad->is_valid());
    ASSERT_FALSE(bad->init_check().has_value());
    EXPECT_EQ(bad->init_check().error().code, ErrorCode::invalid_argument);
    EXPECT_EQ(bad->bits_length(), 0U);
    EXPECT_EQ(bad->image(), 0U);
  }
}

TEST(BitmapTest, ColorSpacesConvertAsHaikus) {
  // What is tested: The B_RGBA32 pixel R 0xff, G 0x80, B 0x10, A 0x40
  // imported into a one pixel bitmap of every color space; A 0x80 into
  // B_RGBA15; the results imported back into B_RGBA32.
  // Success criteria: Haiku's layouts, in memory: rgb32 10 80 ff ff (the
  // unused byte opaque), RGBA32_BIG 40 ff 80 10, RGB32_BIG ff ff 80 10,
  // rgb24 10 80 ff, RGB24_BIG ff 80 10, rgb16 0xfc02 (5, 6, 5 top bits),
  // RGB16_BIG swapped, rgb15 and rgba15 0x7e02 (alpha bit 0 for 0x40, set
  // for 0x80), GRAY8 (308 R + 600 G + 116 B) / 1024 = 153, GRAY1 a clear
  // bit (bright). Back: the components keep their top bits (rgb16 red
  // 0xf8, not 0xfc: NewGUI takes no bits of green), the brightness is
  // gray, GRAY1 white, one alpha bit 0 or 0xff, no alpha opaque.
  // Why it matters: Images come in all of Haiku's formats; import_bits()
  // must give the same pixels as Haiku.
  //
  // Given
  const gfx::Bitmap source = one_pixel(0x10, 0x80, 0xff, 0x40);
  const auto convert = [&](const gfx::Bitmap& from, gfx::ColorSpace space) {
    gfx::Bitmap to({0, 0, 1, 1}, space);
    EXPECT_TRUE(to.import_bits(from).has_value());
    return to;
  };
  const auto back = [&](const gfx::Bitmap& from) {
    return first_bytes(convert(from, gfx::ColorSpace::rgba32), 4);
  };
  using Bytes = std::vector<std::uint8_t>;

  // When
  const gfx::Bitmap rgb32 = convert(source, gfx::ColorSpace::rgb32);
  const gfx::Bitmap rgba32_big = convert(source, gfx::ColorSpace::rgba32_big);
  const gfx::Bitmap rgb32_big = convert(source, gfx::ColorSpace::rgb32_big);
  const gfx::Bitmap rgb24 = convert(source, gfx::ColorSpace::rgb24);
  const gfx::Bitmap rgb24_big = convert(source, gfx::ColorSpace::rgb24_big);
  const gfx::Bitmap rgb16 = convert(source, gfx::ColorSpace::rgb16);
  const gfx::Bitmap rgb16_big = convert(source, gfx::ColorSpace::rgb16_big);
  const gfx::Bitmap rgb15 = convert(source, gfx::ColorSpace::rgb15);
  const gfx::Bitmap rgba15 = convert(source, gfx::ColorSpace::rgba15);
  const gfx::Bitmap rgba15_opaque =
      convert(one_pixel(0x10, 0x80, 0xff, 0x80), gfx::ColorSpace::rgba15);
  const gfx::Bitmap gray8 = convert(source, gfx::ColorSpace::gray8);
  const gfx::Bitmap gray1 = convert(source, gfx::ColorSpace::gray1);
  const gfx::Bitmap black =
      convert(one_pixel(0, 0, 0, 0xff), gfx::ColorSpace::gray1);

  // Then
  EXPECT_EQ(first_bytes(rgb32, 4), (Bytes{0x10, 0x80, 0xff, 0xff}));
  EXPECT_EQ(first_bytes(rgba32_big, 4), (Bytes{0x40, 0xff, 0x80, 0x10}));
  EXPECT_EQ(first_bytes(rgb32_big, 4), (Bytes{0xff, 0xff, 0x80, 0x10}));
  EXPECT_EQ(first_bytes(rgb24, 3), (Bytes{0x10, 0x80, 0xff}));
  EXPECT_EQ(first_bytes(rgb24_big, 3), (Bytes{0xff, 0x80, 0x10}));
  EXPECT_EQ(first_bytes(rgb16, 2), (Bytes{0x02, 0xfc}));
  EXPECT_EQ(first_bytes(rgb16_big, 2), (Bytes{0xfc, 0x02}));
  EXPECT_EQ(first_bytes(rgb15, 2), (Bytes{0x02, 0x7e}));
  EXPECT_EQ(first_bytes(rgba15, 2), (Bytes{0x02, 0x7e}));
  EXPECT_EQ(first_bytes(rgba15_opaque, 2), (Bytes{0x02, 0xfe}));
  EXPECT_EQ(first_bytes(gray8, 1), (Bytes{153}));
  EXPECT_EQ(first_bytes(gray1, 1), (Bytes{0x00}));
  EXPECT_EQ(first_bytes(black, 1), (Bytes{0x80}));

  EXPECT_EQ(back(rgb32), (Bytes{0x10, 0x80, 0xff, 0xff}));
  EXPECT_EQ(back(rgba32_big), (Bytes{0x10, 0x80, 0xff, 0x40}));
  EXPECT_EQ(back(rgb24_big), (Bytes{0x10, 0x80, 0xff, 0xff}));
  EXPECT_EQ(back(rgb16), (Bytes{0x10, 0x80, 0xf8, 0xff}));
  EXPECT_EQ(back(rgb16_big), (Bytes{0x10, 0x80, 0xf8, 0xff}));
  EXPECT_EQ(back(rgba15), (Bytes{0x10, 0x80, 0xf8, 0x00}));
  EXPECT_EQ(back(rgba15_opaque), (Bytes{0x10, 0x80, 0xf8, 0xff}));
  EXPECT_EQ(back(gray8), (Bytes{153, 153, 153, 0xff}));
  EXPECT_EQ(back(gray1), (Bytes{0xff, 0xff, 0xff, 0xff}));
  EXPECT_EQ(back(black), (Bytes{0x00, 0x00, 0x00, 0xff}));
}

TEST(BitmapTest, PartsAreImportedAndClipped) {
  // What is tested: Into a 4 × 3 B_GRAY8 bitmap: a 2 × 2 part of a 3 × 3
  // source from (1, 1) to (2, 0); the source at (-1, 0) to (3, 2), partly
  // outside both; raw rows with any_bytes_per_row and an offset of 4; data
  // shorter than the bitmap; a bitmap of other bounds; bad arguments.
  // Success criteria: The part lands at (2, 0) .. (3, 1), the rest stays.
  // The parts outside either are clipped, so (−1, 0) starts the source
  // one pixel further in. Raw rows go to the second row; short data fills
  // what it has. Other bounds, a negative size or row length and an
  // offset beyond the bits fail with invalid_argument.
  // Why it matters: Images are composed of parts; clipping must keep
  // every write inside the bitmap.
  //
  // Given
  gfx::Bitmap source({0, 0, 3, 3}, gfx::ColorSpace::gray8);
  for (std::int32_t y = 0; y < 3; y++) {
    for (std::int32_t x = 0; x < 3; x++) {
      // The index fits in int32.
      // NOLINTNEXTLINE(bugprone-misplaced-widening-cast)
      source.bits()[static_cast<std::size_t>((y * 4) + x)] =
          static_cast<std::uint8_t>((10 * (y + 1)) + x);
    }
  }
  gfx::Bitmap target({0, 0, 4, 3}, gfx::ColorSpace::gray8);
  const auto row = [&](std::int32_t y) {
    const std::span<const std::uint8_t> bits = target.bits();
    // Offsets fit in int32.
    // NOLINTBEGIN(bugprone-implicit-widening-of-multiplication-result)
    return std::vector<std::uint8_t>(bits.begin() + y * 4,
                                     bits.begin() + y * 4 + 4);
    // NOLINTEND(bugprone-implicit-widening-of-multiplication-result)
  };
  using Bytes = std::vector<std::uint8_t>;

  // When / Then
  ASSERT_TRUE(target.import_bits(source, {1, 1}, {2, 0}, {2, 2}).has_value());
  EXPECT_EQ(row(0), (Bytes{0, 0, 21, 22}));
  EXPECT_EQ(row(1), (Bytes{0, 0, 31, 32}));
  EXPECT_EQ(row(2), (Bytes{0, 0, 0, 0}));
  ASSERT_TRUE(target.import_bits(source, {-1, 0}, {3, 2}, {3, 3}).has_value());
  EXPECT_EQ(row(2), (Bytes{0, 0, 0, 0}));
  ASSERT_TRUE(target.import_bits(source, {0, 0}, {-1, 2}, {3, 1}).has_value());
  EXPECT_EQ(row(2), (Bytes{11, 12, 0, 0}));
  const std::vector<std::uint8_t> raw = {1, 2, 3, 4, 5, 6, 7, 8};
  ASSERT_TRUE(
      target.import_bits(raw, gfx::any_bytes_per_row, 4, gfx::ColorSpace::gray8)
          .has_value());
  EXPECT_EQ(row(0), (Bytes{0, 0, 21, 22}));
  EXPECT_EQ(row(1), (Bytes{1, 2, 3, 4}));
  EXPECT_EQ(row(2), (Bytes{5, 6, 7, 8}));
  const std::vector<std::uint8_t> short_data = {9, 9};
  ASSERT_TRUE(
      target.import_bits(short_data, 4, 0, gfx::ColorSpace::gray8).has_value());
  EXPECT_EQ(row(0), (Bytes{9, 9, 21, 22}));

  const gfx::Bitmap other({0, 0, 3, 3}, gfx::ColorSpace::gray8);
  EXPECT_FALSE(target.import_bits(other).has_value());
  EXPECT_FALSE(
      target.import_bits(raw, -2, 0, gfx::ColorSpace::gray8).has_value());
  EXPECT_FALSE(
      target.import_bits(raw, 4, 13, gfx::ColorSpace::gray8).has_value());
  EXPECT_FALSE(
      target
          .import_bits(raw, 4, gfx::ColorSpace::gray8, {0, 0}, {0, 0}, {-1, 1})
          .has_value());
  EXPECT_FALSE(target.import_bits(raw, 4, 0, gfx::ColorSpace::no_color_space)
                   .has_value());
}

TEST(BitmapTest, ABitmapImportsFromItsOwnPixels) {
  // What is tested: A 4 × 4 B_GRAY8 bitmap whose pixels number their
  // place (10 * row + column) importing itself three times: its rows 0 to
  // 2 into rows 1 to 3, then its columns 0 to 2 into columns 1 to 3 (both
  // through the overload for a bitmap), then its own bytes from the
  // second row on to its start (the overload for raw data).
  // Success criteria: After the first import each row holds what the row
  // above held, the first row as before. After the second each pixel
  // holds what its left neighbor held, the first column as before. After
  // the third each row holds what the row below held, the last as before.
  // Why it matters: Scrolling the content of a bitmap in place. The rows
  // were copied one by one from pixels just written (every row became
  // the first), and a row copied onto itself overlapped, which memcpy()
  // does not allow.
  //
  // Given
  gfx::Bitmap bitmap({0, 0, 4, 4}, gfx::ColorSpace::gray8);
  for (std::size_t y = 0; y < 4; y++) {
    for (std::size_t x = 0; x < 4; x++) {
      bitmap.bits()[(y * 4) + x] = static_cast<std::uint8_t>((10 * y) + x);
    }
  }
  const auto pixels = [&] {
    const std::span<const std::uint8_t> bits = bitmap.bits();
    return std::vector<std::uint8_t>(bits.begin(), bits.end());
  };
  using Pixels = std::vector<std::uint8_t>;

  // When
  const auto down = bitmap.import_bits(bitmap, {0, 0}, {0, 1}, {4, 3});
  const Pixels moved_down = pixels();
  const auto right = bitmap.import_bits(bitmap, {0, 0}, {1, 0}, {3, 4});
  const Pixels moved_right = pixels();
  const auto up = bitmap.import_bits(
      std::span<const std::uint8_t>(bitmap.bits()).subspan(4), 4, 0,
      gfx::ColorSpace::gray8);
  const Pixels moved_up = pixels();

  // Then
  EXPECT_TRUE(down.has_value() && right.has_value() && up.has_value());
  EXPECT_EQ(moved_down,
            (Pixels{0, 1, 2, 3, 0, 1, 2, 3, 10, 11, 12, 13, 20, 21, 22, 23}));
  EXPECT_EQ(moved_right,
            (Pixels{0, 0, 1, 2, 0, 0, 1, 2, 10, 10, 11, 12, 20, 20, 21, 22}));
  EXPECT_EQ(moved_up, (Pixels{0, 0, 1, 2, 10, 10, 11, 12, 20, 20, 21, 22, 20,
                              20, 21, 22}));
}

TEST(BitmapTest, FractionalPartsRoundAsTheConstructor) {
  // What is tested: Into 4 × 3 B_GRAY8 bitmaps, parts of the 3 × 3 source
  // (values 10 * row + column): from (-0.5, 0.5) to (1.5, 0) of 1.9 × 0.2;
  // then the whole-pixel parts floor and ceil make of it, (-1, 0) to
  // (1, 0) of 2 × 1, and those truncation made, (0, 0) to (1, 0) of 1 × 0.
  // A bitmap made with bytes per row -2.
  // Success criteria: The fractional part gives the same pixels as the
  // floor-and-ceil one, not those of truncation. The bitmap with -2 is not
  // made.
  // Why it matters: Haiku's casts truncated towards zero: -0.5 was pixel 0
  // and a size of 1.9 one pixel, unlike the constructor (ceil) and
  // Region::contains() (floor); any negative row length but -1 is refused
  // by import_bits() and now by the constructor (API consistency analysis
  // 2026-12-16T15-02-14, findings 40 and 41).
  //
  // Given
  gfx::Bitmap source({0, 0, 3, 3}, gfx::ColorSpace::gray8);
  for (std::int32_t y = 0; y < 3; y++) {
    for (std::int32_t x = 0; x < 3; x++) {
      // The index fits in int32.
      // NOLINTNEXTLINE(bugprone-misplaced-widening-cast)
      source.bits()[static_cast<std::size_t>((y * 4) + x)] =
          static_cast<std::uint8_t>((10 * (y + 1)) + x);
    }
  }
  const auto imported = [&source](gfx::Point from, gfx::Point to,
                                  gfx::Size size) {
    gfx::Bitmap target({0, 0, 4, 3}, gfx::ColorSpace::gray8);
    EXPECT_TRUE(target.import_bits(source, from, to, size).has_value());
    const std::span<const std::uint8_t> bits = target.bits();
    return std::vector<std::uint8_t>(bits.begin(), bits.end());
  };

  // When
  const auto fractional = imported({-0.5F, 0.5F}, {1.5F, 0}, {1.9F, 0.2F});
  const auto rounded = imported({-1, 0}, {1, 0}, {2, 1});
  const auto truncated = imported({0, 0}, {1, 0}, {1, 0});
  const gfx::Bitmap negative_rows({0, 0, 4, 3}, gfx::ColorSpace::gray8, -2);

  // Then
  EXPECT_EQ(fractional, rounded);
  EXPECT_NE(fractional, truncated);
  EXPECT_FALSE(negative_rows.is_valid());
}

TEST(BitmapTest, SizesBeyondInt32AreRefused) {
  // What is tested: import_bits() with a part of 2^31 × 1 and of 1 × 2^31
  // pixels, and of 2^31 − 128 × 1 (the float below 2^31).
  // Success criteria: 2^31 is invalid_argument as "bad size"; the size just
  // below is clipped to the bitmap and succeeds.
  // Why it matters: float(INT_MAX) is 2^31, so a check against it let
  // 2^31 through to a cast to int32, which is undefined.
  //
  // Given
  gfx::Bitmap target({0, 0, 4, 3}, gfx::ColorSpace::gray8);
  const std::vector<std::uint8_t> raw(12, 7);

  // When
  const auto wide = target.import_bits(raw, 4, gfx::ColorSpace::gray8, {0, 0},
                                       {0, 0}, {2147483648.0F, 1});
  const auto tall = target.import_bits(raw, 4, gfx::ColorSpace::gray8, {0, 0},
                                       {0, 0}, {1, 2147483648.0F});
  const auto below = target.import_bits(raw, 4, gfx::ColorSpace::gray8, {0, 0},
                                        {0, 0}, {2147483520.0F, 1});

  // Then
  ASSERT_FALSE(wide.has_value());
  EXPECT_EQ(wide.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(wide.error().message, "bad size");
  ASSERT_FALSE(tall.has_value());
  EXPECT_EQ(tall.error().message, "bad size");
  EXPECT_TRUE(below.has_value());
}

TEST(BitmapTest, RowsFarPastTheDataImportNothing) {
  // What is tested: import_bits() of 16 bytes as B_RGBA32 rows of
  // 2^31 − 1 bytes, from (2^28 − 32, 2^30) to (−28, 0), into a 4 × 1
  // bitmap. The start of that row, 2^30 rows on, is 2^64 − 128 bits: it
  // overflows 64 bits to 16 bytes before the data.
  // Success criteria: The import succeeds and leaves the bitmap as it was:
  // no byte from before the data reaches it (valgrind or ASan see no read
  // outside the data).
  // Why it matters: The bytes per row and the points come from the
  // caller; an overflowing start read memory below the data into the
  // bitmap.
  //
  // Given
  gfx::Bitmap target({0, 0, 4, 1}, gfx::ColorSpace::rgba32);
  const std::vector<std::uint8_t> data(16, 7);

  // When
  const auto imported =
      target.import_bits(data, 2147483647, gfx::ColorSpace::rgba32,
                         {268435424.0F, 1073741824.0F}, {-28, 0}, {4, 1});

  // Then
  EXPECT_TRUE(imported.has_value());
  EXPECT_EQ(first_bytes(target, 16), std::vector<std::uint8_t>(16, 0));
}

TEST(BitmapTest, PixelCountsAreExactAwayFromTheOrigin) {
  // What is tested: pixel_width() and pixel_height() of a bitmap with
  // bounds {4048.1877, 0.5, 4219.6436, 10}, of one at 0, 0 and of an
  // invalid one.
  // Success criteria: 172 × 10 pixels (the size rounded up), although
  // bounds().width() is 171.99976 in float; 3 × 2 at 0, 0; 0 × 0 for the
  // invalid bitmap.
  // Why it matters: Code that took the width from bounds().width() lost
  // the last column of such a bitmap (PNGs, icons, cursors); the pixel
  // counts the bitmap was made with are exact.
  //
  // Given
  const gfx::Bitmap away({4048.1877F, 0.5F, 4219.6436F, 10},
                         gfx::ColorSpace::rgba32);
  const gfx::Bitmap plain({0, 0, 3, 2}, gfx::ColorSpace::gray8);
  const gfx::Bitmap invalid({0, 0, -1, -1}, gfx::ColorSpace::rgba32);

  // When / Then
  EXPECT_LT(away.bounds().width(), 172.0F);
  EXPECT_EQ(away.pixel_width(), 172);
  EXPECT_EQ(away.pixel_height(), 10);
  EXPECT_EQ(away.bits_length(),
            static_cast<std::size_t>(away.bytes_per_row()) * 10);
  EXPECT_EQ(plain.pixel_width(), 3);
  EXPECT_EQ(plain.pixel_height(), 2);
  EXPECT_EQ(invalid.pixel_width(), 0);
  EXPECT_EQ(invalid.pixel_height(), 0);
}

TEST(BitmapTest, TheImageFollowsThePixels) {
  // What is tested: A 3 × 2 B_RGB32 bitmap: Image() twice; the pixels
  // changed through Bits(); a copy; the bitmap destroyed.
  // Success criteria: Image() registers the pixels once (the same handle,
  // one reference, 3 × 2 pixels). Changed pixels give a new handle, and the
  // old one is released. A copy has the same pixels and an image of its
  // own. A destroyed bitmap releases its image.
  // Why it matters: Views draw bitmaps through the image registry; images
  // must neither leak nor show old pixels.
  //
  // Given
  gfx::ImageRegistry const& registry = gfx::ImageRegistry::get_default();
  gfx::ImageHandle last = 0;
  gfx::ImageHandle copied = 0;

  // When / Then
  {
    gfx::Bitmap bitmap({0, 0, 3, 2}, gfx::ColorSpace::rgb32);
    const gfx::ImageHandle first = bitmap.image();
    ASSERT_NE(first, 0U);
    EXPECT_EQ(bitmap.image(), first);
    EXPECT_EQ(registry.reference_count(first), 1U);
    EXPECT_EQ(registry.pixel_size(first), (gfx::Size{3, 2}));
    bitmap.bits()[0] = 0xff;
    EXPECT_EQ(registry.reference_count(first), std::nullopt);
    last = bitmap.image();
    EXPECT_NE(last, first);
    const gfx::Bitmap copy(bitmap);
    EXPECT_EQ(copy.bits()[0], 0xff);
    copied = copy.image();
    EXPECT_NE(copied, last);
    EXPECT_EQ(registry.reference_count(copied), 1U);
  }
  EXPECT_EQ(registry.reference_count(last), std::nullopt);
  EXPECT_EQ(registry.reference_count(copied), std::nullopt);
}

TEST(BitmapTest, MovingTakesThePixelsAndTheImage) {
  // What is tested: A 3 × 2 B_RGB32 bitmap with its image registered, moved
  // into a new bitmap and then by assignment into a third one, which has an
  // image of its own.
  // Success criteria: The target has the bounds, the pixels and the image
  // of the source, still registered once; the source is invalid and has
  // no pixels. The image the third bitmap had is released.
  // Why it matters: Bitmaps are returned by value; a move must neither copy
  // the pixels nor leave two bitmaps that release the same image.
  //
  // Given
  gfx::ImageRegistry const& registry = gfx::ImageRegistry::get_default();
  gfx::Bitmap source({0, 0, 3, 2}, gfx::ColorSpace::rgb32);
  source.bits()[0] = 0xff;
  const gfx::ImageHandle image = source.image();
  gfx::Bitmap third({0, 0, 1, 1}, gfx::ColorSpace::rgb32);
  const gfx::ImageHandle third_image = third.image();

  // When
  gfx::Bitmap moved(std::move(source));

  // Then
  EXPECT_EQ(moved.bounds(), (gfx::Rect{0, 0, 3, 2}));
  EXPECT_EQ(std::as_const(moved).bits()[0], 0xff);
  EXPECT_EQ(moved.image(), image);
  EXPECT_EQ(registry.reference_count(image), 1U);
  // the moved-from state is tested
  // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
  EXPECT_FALSE(source.is_valid());
  EXPECT_EQ(source.bits_length(), 0U);

  // When
  third = std::move(moved);

  // Then
  EXPECT_EQ(registry.reference_count(third_image), std::nullopt);
  EXPECT_EQ(third.image(), image);
  EXPECT_EQ(registry.reference_count(image), 1U);
  // the moved-from state is tested
  // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
  EXPECT_FALSE(moved.is_valid());
}

TEST(BitmapTest, CopyAssignmentCopiesThePixelsButNotTheImage) {
  // What is tested: A 3 × 2 B_RGB32 bitmap with its image registered,
  // assigned by copy to a 1 × 1 B_GRAY8 bitmap that has an image of its
  // own; both assigned to themselves by copy and by move.
  // Success criteria: The target gets the source's bounds, color space,
  // row length and pixels; its old image is released, its new image is
  // registered anew and is not the source's, which stays registered once.
  // Assigning a bitmap to itself changes nothing and keeps its image.
  // Why it matters: Bitmaps are values; a copy that shared the image
  // handle would release it twice, one that kept the old image would show
  // old pixels.
  //
  // Given
  gfx::ImageRegistry const& registry = gfx::ImageRegistry::get_default();
  gfx::Bitmap source({0, 0, 3, 2}, gfx::ColorSpace::rgb32);
  source.bits()[0] = 0xff;
  const gfx::ImageHandle source_image = source.image();
  gfx::Bitmap target({0, 0, 1, 1}, gfx::ColorSpace::gray8);
  const gfx::ImageHandle old_image = target.image();

  // When
  target = source;
  gfx::Bitmap& alias = source;
  source = alias;
  source = std::move(alias);

  // Then
  EXPECT_EQ(target.bounds(), (gfx::Rect{0, 0, 3, 2}));
  EXPECT_EQ(target.color_space(), gfx::ColorSpace::rgb32);
  EXPECT_EQ(target.bytes_per_row(), 12);
  EXPECT_EQ(std::as_const(target).bits()[0], 0xff);
  EXPECT_EQ(registry.reference_count(old_image), std::nullopt);
  const gfx::ImageHandle copied_image = target.image();
  EXPECT_NE(copied_image, 0U);
  EXPECT_NE(copied_image, source_image);
  EXPECT_EQ(source.image(), source_image);
  EXPECT_EQ(registry.reference_count(source_image), 1U);
  EXPECT_TRUE(source.is_valid());
  EXPECT_EQ(std::as_const(source).bits()[0], 0xff);
}

TEST(BitmapTest, InvalidBitmapsImportNothing) {
  // What is tested: Every import_bits() into an invalid bitmap; the
  // bitmap overloads from an invalid bitmap into a valid one; a part with
  // any_bytes_per_row, with a negative row length, and with points far
  // outside the int32 range and not a number; a bitmap whose rows would
  // add up to more than 2^31 bytes; one without height; encode_png() of an
  // invalid bitmap and by a backend that is not registered.
  // Success criteria: The invalid cases fail with invalid_argument and
  // leave the target as it was; any_bytes_per_row reads rows of the
  // bitmap's own length; points beyond int32 land outside the bitmap and
  // copy nothing; the oversized and the flat bitmap are invalid;
  // encode_png() fails with invalid_argument and not_found.
  // Why it matters: Sizes and offsets come from files and callers; none
  // may write outside a bitmap or turn into undefined casts.
  //
  // Given
  gfx::Bitmap invalid({0, 0, 0, 0}, gfx::ColorSpace::gray8);
  gfx::Bitmap target({0, 0, 4, 2}, gfx::ColorSpace::gray8);
  const gfx::Bitmap source({0, 0, 4, 2}, gfx::ColorSpace::gray8);
  const std::vector<std::uint8_t> raw = {1, 2, 3, 4, 5, 6, 7, 8};
  constexpr float far = 1e10F;
  constexpr float nan = std::numeric_limits<float>::quiet_NaN();
  using Bytes = std::vector<std::uint8_t>;

  // When
  const std::vector<std::expected<void, Error>> refused = {
      invalid.import_bits(raw, 4, 0, gfx::ColorSpace::gray8),
      invalid.import_bits(raw, 4, gfx::ColorSpace::gray8, {0, 0}, {0, 0},
                          {1, 1}),
      invalid.import_bits(source),
      invalid.import_bits(source, {0, 0}, {0, 0}, {1, 1}),
      target.import_bits(invalid),
      target.import_bits(invalid, {0, 0}, {0, 0}, {1, 1}),
      target.import_bits(raw, -2, gfx::ColorSpace::gray8, {0, 0}, {0, 0},
                         {1, 1}),
      target.import_bits(raw, 4, gfx::ColorSpace::gray8, {0, 0}, {0, 0},
                         {1, nan})};
  const Bytes untouched = first_bytes(target, 8);
  const auto rows =
      target.import_bits(raw, gfx::any_bytes_per_row, gfx::ColorSpace::gray8,
                         {1, 0}, {0, 0}, {2, 2});
  const Bytes from_rows = first_bytes(target, 8);
  const auto far_right = target.import_bits(raw, 4, gfx::ColorSpace::gray8,
                                            {0, 0}, {far, 0}, {4, 2});
  const auto far_left = target.import_bits(raw, 4, gfx::ColorSpace::gray8,
                                           {0, 0}, {-far, nan}, {4, 2});
  const Bytes after_far = first_bytes(target, 8);
  const gfx::Bitmap oversized({0, 0, 1, 3}, gfx::ColorSpace::gray8, 1073741824);
  const gfx::Bitmap flat({0, 0, 5, 0}, gfx::ColorSpace::gray8);
  const auto no_png = gfx::encode_png(invalid);
  const auto no_backend = gfx::encode_png(target, "no-such-backend");

  // Then
  for (const auto& result : refused) {
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, ErrorCode::invalid_argument);
  }
  EXPECT_EQ(untouched, Bytes(8, 0));
  ASSERT_TRUE(rows.has_value());
  EXPECT_EQ(from_rows, (Bytes{2, 3, 0, 0, 6, 7, 0, 0}));
  EXPECT_TRUE(far_right.has_value());
  EXPECT_TRUE(far_left.has_value());
  EXPECT_EQ(after_far, from_rows);
  EXPECT_FALSE(oversized.is_valid());
  EXPECT_FALSE(flat.is_valid());
  ASSERT_FALSE(no_png.has_value());
  EXPECT_EQ(no_png.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(no_backend.has_value());
  EXPECT_EQ(no_backend.error().code, ErrorCode::not_found);
}

// Makes, copies and converts bitmaps of 64 MiB with room for less than one
// more; 0 if each fails with out_of_memory and leaves what it should, else the
// number of the step.
int use_bitmaps_without_memory() {
  constexpr gfx::Rect large = {0, 0, 4096, 4096};
  const auto lacks_memory = [](const gfx::Bitmap& bitmap) {
    const auto made = bitmap.init_check();
    return !made.has_value() && made.error().code == ErrorCode::out_of_memory &&
           bitmap.bits_length() == 0 && bitmap.pixel_width() == 0;
  };
  gfx::Bitmap source(large, gfx::ColorSpace::rgba32);
  gfx::Bitmap target({0, 0, 2, 2}, gfx::ColorSpace::rgba32);
  if (!source.is_valid() ||
      !test::limit_address_space(static_cast<std::size_t>(16 * 1024 * 1024))) {
    return 1;
  }
  if (!lacks_memory(gfx::Bitmap(large, gfx::ColorSpace::rgba32))) {
    return 2;
  }
  // NOLINTNEXTLINE(performance-unnecessary-copy-initialization): the subject
  gfx::Bitmap copy(source);
  if (!lacks_memory(copy)) {
    return 3;
  }
  target = source;
  if (!lacks_memory(target)) {
    return 4;
  }
  const auto moved = source.import_bits(source, {0, 0}, {1, 1}, {4095, 4095});
  if (moved.has_value() || moved.error().code != ErrorCode::out_of_memory) {
    return 5;
  }
  if (!source.is_valid() || source.image() != 0) {
    return 6;
  }
  const auto png = gfx::encode_png(source);
  if (png.has_value() || png.error().code != ErrorCode::out_of_memory) {
    return 7;
  }
  const auto registered = gfx::ImageRegistry::get_default().add(
      {.width = 4096,
       .height = 4096,
       .stride = std::size_t{4096} * 4,
       .bytes = std::as_const(source).bits()});
  if (registered.has_value() ||
      registered.error().code != ErrorCode::out_of_memory) {
    return 8;
  }
  // a bitmap that got no memory takes a smaller one
  copy = gfx::Bitmap({0, 0, 2, 2}, gfx::ColorSpace::rgba32);
  target = copy;
  return copy.is_valid() && target.is_valid() ? 0 : 9;
}

TEST(BitmapTest, WithoutMemoryForThePixelsThereIsAnError) {
  // What is tested: A bitmap of 4096 x 4096 pixels (64 MiB) made, copied,
  // assigned, moved within itself, drawn as an image, encoded as PNG and
  // registered, in a death test's child whose address space has 16 MiB to
  // spare.
  // Success criteria: Nothing throws. The new bitmap, the copy and the
  // assigned one are invalid, init_check() says out_of_memory and they have
  // no pixels; import_bits(), encode_png() and add() return out_of_memory,
  // image() 0; the source stays valid, and the invalid ones can be assigned a
  // small bitmap.
  // Why it matters: The size of a bitmap often comes from a file or a user.
  // init_check() tells whether the bitmap could be made, but std::bad_alloc
  // ended the program before anyone could ask.
  //
  // Given
  if (!test::can_limit_address_space()) {
    GTEST_SKIP() << "the address space cannot be limited here";
  }
  GTEST_FLAG_SET(death_test_style, "threadsafe");

  // When / Then
  EXPECT_EXIT(std::_Exit(use_bitmaps_without_memory()),
              ::testing::ExitedWithCode(0), "");
}

TEST(BitmapTest, APictureOfABitmapDrawsItsImage) {
  // What is tested: gfx::Picture made from a 3 × 2 B_RGB32 bitmap and
  // from an invalid bitmap.
  // Success criteria: The first is valid: a list of 3 × 2 with one
  // operation, which holds a reference to the bitmap's image. The second
  // is invalid and has no list.
  // Why it matters: Picture buttons are made from bitmaps; one made from a
  // bitmap that failed must say so instead of drawing garbage.
  //
  // Given
  gfx::ImageRegistry const& registry = gfx::ImageRegistry::get_default();
  const gfx::Bitmap bitmap({0, 0, 3, 2}, gfx::ColorSpace::rgb32);
  const gfx::Bitmap invalid({0, 0, 0, 0}, gfx::ColorSpace::rgb32);

  // When
  const gfx::Picture picture(bitmap);
  const gfx::Picture nothing(invalid);

  // Then
  ASSERT_TRUE(picture.is_valid());
  EXPECT_EQ(picture.display_list()->bounds(), (gfx::Rect{0, 0, 3, 2}));
  EXPECT_EQ(picture.display_list()->op_count(), 1U);
  EXPECT_EQ(registry.reference_count(bitmap.image()), 2U);
  EXPECT_FALSE(nothing.is_valid());
  EXPECT_EQ(nothing.display_list(), nullptr);
}

}  // namespace
