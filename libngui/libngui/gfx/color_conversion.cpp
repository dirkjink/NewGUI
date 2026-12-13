/*
 * Copyright 2001-2015, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Ported from Haiku: src/kits/interface/ColorConversion.cpp and the row
// sizes of src/kits/interface/Bitmap.cpp (commit b1d497bb69).
//
// Differences to Haiku:
// - Only the color spaces of ColorSpace: no CMAP8 (it needs the system
//   palette), no 48 and 64 bit, no YUV.
// - Buffers are spans; every read and write is checked against the end of
//   its buffer by index. Haiku's copy of equal color spaces measured the
//   lengths from the start of the buffers, not from the offsets, and could
//   read and write past their ends.
// - Each component of a source pixel is converted alone. Haiku's masks let
//   the top bits of the neighboring component into the low bits of a
//   widened one (B_RGB16 to B_RGB32: red 0xfc for 0xf8 with green set),
//   and red into the one bit of B_RGBA15's alpha.
// - Rows start at their offsets; Haiku advanced B_GRAY1 rows by a padding
//   rounded to bytes, which drifted for offsets inside a byte.
// - B_GRAY1 is written as it is read: a set bit is black, below half
//   brightness. Haiku set the bit for bright pixels and ORed the brightness
//   into the neighboring bits of the byte.
// - The pixels are read and written in the byte order of the machine, as
//   in Haiku; NewGUI's platforms are little endian.

#include <libngui/gfx/private/color_conversion.hpp>

#include <algorithm>
#include <cstring>
#include <utility>

namespace ngui::gfx::details {

namespace {

// How a color space lies in a pixel, as Haiku's ConvertBits() tables give
// it: as a source, the shifts of the top of each component; as a
// destination, the offsets subtracted from them and the masks.
struct SourceLayout {
  std::int32_t red_shift;
  std::int32_t green_shift;
  std::int32_t blue_shift;
  std::int32_t alpha_shift;
  std::int32_t alpha_bits;
  std::int32_t bits_per_pixel;
  bool swap;
  // NewGUI: the bits of red, green and blue below their shifts
  std::int32_t red_bits = 8;
  std::int32_t green_bits = 8;
  std::int32_t blue_bits = 8;
};

struct DestLayout {
  std::int32_t red_offset;
  std::int32_t green_offset;
  std::int32_t blue_offset;
  std::int32_t alpha_offset;
  std::uint32_t red_mask;
  std::uint32_t green_mask;
  std::uint32_t blue_mask;
  std::uint32_t alpha_mask;
  std::int32_t bits_per_pixel;
  bool swap;
  bool keeps_alpha;
  // the source's alpha is taken (else opaque)
};

bool source_layout_of(gfx::ColorSpace space, SourceLayout* layout) {
  switch (space) {
    case gfx::ColorSpace::rgba32:
      *layout = {.red_shift = 24,
                 .green_shift = 16,
                 .blue_shift = 8,
                 .alpha_shift = 32,
                 .alpha_bits = 8,
                 .bits_per_pixel = 32,
                 .swap = false};
      return true;
    case gfx::ColorSpace::rgba32_big:
      *layout = {.red_shift = 16,
                 .green_shift = 24,
                 .blue_shift = 32,
                 .alpha_shift = 8,
                 .alpha_bits = 8,
                 .bits_per_pixel = 32,
                 .swap = false};
      return true;
    case gfx::ColorSpace::rgb32:
      *layout = {.red_shift = 24,
                 .green_shift = 16,
                 .blue_shift = 8,
                 .alpha_shift = 0,
                 .alpha_bits = 0,
                 .bits_per_pixel = 32,
                 .swap = false};
      return true;
    case gfx::ColorSpace::rgb32_big:
      *layout = {.red_shift = 16,
                 .green_shift = 24,
                 .blue_shift = 32,
                 .alpha_shift = 0,
                 .alpha_bits = 0,
                 .bits_per_pixel = 32,
                 .swap = false};
      return true;
    case gfx::ColorSpace::rgb24:
      *layout = {.red_shift = 24,
                 .green_shift = 16,
                 .blue_shift = 8,
                 .alpha_shift = 0,
                 .alpha_bits = 0,
                 .bits_per_pixel = 24,
                 .swap = false};
      return true;
    case gfx::ColorSpace::rgb24_big:
      *layout = {.red_shift = 8,
                 .green_shift = 16,
                 .blue_shift = 24,
                 .alpha_shift = 0,
                 .alpha_bits = 0,
                 .bits_per_pixel = 24,
                 .swap = false};
      return true;
    case gfx::ColorSpace::rgb16:
    case gfx::ColorSpace::rgb16_big:
      *layout = {.red_shift = 16,
                 .green_shift = 11,
                 .blue_shift = 5,
                 .alpha_shift = 0,
                 .alpha_bits = 0,
                 .bits_per_pixel = 16,
                 .swap = space == gfx::ColorSpace::rgb16_big,
                 .red_bits = 5,
                 .green_bits = 6,
                 .blue_bits = 5};
      return true;
    case gfx::ColorSpace::rgba15:
    case gfx::ColorSpace::rgba15_big:
      *layout = {.red_shift = 15,
                 .green_shift = 10,
                 .blue_shift = 5,
                 .alpha_shift = 16,
                 .alpha_bits = 1,
                 .bits_per_pixel = 16,
                 .swap = space == gfx::ColorSpace::rgba15_big,
                 .red_bits = 5,
                 .green_bits = 5,
                 .blue_bits = 5};
      return true;
    case gfx::ColorSpace::rgb15:
    case gfx::ColorSpace::rgb15_big:
      *layout = {.red_shift = 15,
                 .green_shift = 10,
                 .blue_shift = 5,
                 .alpha_shift = 0,
                 .alpha_bits = 0,
                 .bits_per_pixel = 16,
                 .swap = space == gfx::ColorSpace::rgb15_big,
                 .red_bits = 5,
                 .green_bits = 5,
                 .blue_bits = 5};
      return true;
    case gfx::ColorSpace::gray8:
      *layout = {.red_shift = 8,
                 .green_shift = 8,
                 .blue_shift = 8,
                 .alpha_shift = 0,
                 .alpha_bits = 0,
                 .bits_per_pixel = 8,
                 .swap = false};
      return true;
    case gfx::ColorSpace::gray1:
      *layout = {.red_shift = 8,
                 .green_shift = 8,
                 .blue_shift = 8,
                 .alpha_shift = 0,
                 .alpha_bits = 0,
                 .bits_per_pixel = 1,
                 .swap = false};
      return true;
    case gfx::ColorSpace::no_color_space:
      break;
  }
  return false;
}

bool dest_layout_of(gfx::ColorSpace space, DestLayout* layout) {
  switch (space) {
    case gfx::ColorSpace::rgba32:
      *layout = {.red_offset = 24,
                 .green_offset = 16,
                 .blue_offset = 8,
                 .alpha_offset = 32,
                 .red_mask = 0x00ff0000,
                 .green_mask = 0x0000ff00,
                 .blue_mask = 0x000000ff,
                 .alpha_mask = 0xff000000,
                 .bits_per_pixel = 32,
                 .swap = false,
                 .keeps_alpha = true};
      return true;
    case gfx::ColorSpace::rgba32_big:
      *layout = {.red_offset = 16,
                 .green_offset = 24,
                 .blue_offset = 32,
                 .alpha_offset = 8,
                 .red_mask = 0x0000ff00,
                 .green_mask = 0x00ff0000,
                 .blue_mask = 0xff000000,
                 .alpha_mask = 0x000000ff,
                 .bits_per_pixel = 32,
                 .swap = false,
                 .keeps_alpha = true};
      return true;
    // Haiku: "we set the unused alpha to 255 here. This is because BeOS
    // uses the unused alpha for B_OP_ALPHA even though it should not
    // care about it."
    case gfx::ColorSpace::rgb32:
      *layout = {.red_offset = 24,
                 .green_offset = 16,
                 .blue_offset = 8,
                 .alpha_offset = 0,
                 .red_mask = 0x00ff0000,
                 .green_mask = 0x0000ff00,
                 .blue_mask = 0x000000ff,
                 .alpha_mask = 0xff000000,
                 .bits_per_pixel = 32,
                 .swap = false,
                 .keeps_alpha = false};
      return true;
    case gfx::ColorSpace::rgb32_big:
      *layout = {.red_offset = 16,
                 .green_offset = 24,
                 .blue_offset = 32,
                 .alpha_offset = 0,
                 .red_mask = 0x0000ff00,
                 .green_mask = 0x00ff0000,
                 .blue_mask = 0xff000000,
                 .alpha_mask = 0x000000ff,
                 .bits_per_pixel = 32,
                 .swap = false,
                 .keeps_alpha = false};
      return true;
    case gfx::ColorSpace::rgb24:
      *layout = {.red_offset = 24,
                 .green_offset = 16,
                 .blue_offset = 8,
                 .alpha_offset = 0,
                 .red_mask = 0xff0000,
                 .green_mask = 0x00ff00,
                 .blue_mask = 0x0000ff,
                 .alpha_mask = 0x000000,
                 .bits_per_pixel = 24,
                 .swap = false,
                 .keeps_alpha = false};
      return true;
    case gfx::ColorSpace::rgb24_big:
      *layout = {.red_offset = 8,
                 .green_offset = 16,
                 .blue_offset = 24,
                 .alpha_offset = 0,
                 .red_mask = 0x0000ff,
                 .green_mask = 0x00ff00,
                 .blue_mask = 0xff0000,
                 .alpha_mask = 0x000000,
                 .bits_per_pixel = 24,
                 .swap = false,
                 .keeps_alpha = false};
      return true;
    case gfx::ColorSpace::rgb16:
    case gfx::ColorSpace::rgb16_big:
      *layout = {.red_offset = 16,
                 .green_offset = 11,
                 .blue_offset = 5,
                 .alpha_offset = 0,
                 .red_mask = 0xf800,
                 .green_mask = 0x07e0,
                 .blue_mask = 0x001f,
                 .alpha_mask = 0x0000,
                 .bits_per_pixel = 16,
                 .swap = space == gfx::ColorSpace::rgb16_big,
                 .keeps_alpha = false};
      return true;
    case gfx::ColorSpace::rgba15:
    case gfx::ColorSpace::rgba15_big:
      *layout = {.red_offset = 15,
                 .green_offset = 10,
                 .blue_offset = 5,
                 .alpha_offset = 16,
                 .red_mask = 0x7c00,
                 .green_mask = 0x03e0,
                 .blue_mask = 0x001f,
                 .alpha_mask = 0x8000,
                 .bits_per_pixel = 16,
                 .swap = space == gfx::ColorSpace::rgba15_big,
                 .keeps_alpha = true};
      return true;
    case gfx::ColorSpace::rgb15:
    case gfx::ColorSpace::rgb15_big:
      *layout = {.red_offset = 15,
                 .green_offset = 10,
                 .blue_offset = 5,
                 .alpha_offset = 0,
                 .red_mask = 0x7c00,
                 .green_mask = 0x03e0,
                 .blue_mask = 0x001f,
                 .alpha_mask = 0x0000,
                 .bits_per_pixel = 16,
                 .swap = space == gfx::ColorSpace::rgb15_big,
                 .keeps_alpha = false};
      return true;
    case gfx::ColorSpace::gray8:
      *layout = {.red_offset = 24,
                 .green_offset = 16,
                 .blue_offset = 8,
                 .alpha_offset = 0,
                 .red_mask = 0x00ff0000,
                 .green_mask = 0x0000ff00,
                 .blue_mask = 0x000000ff,
                 .alpha_mask = 0x00000000,
                 .bits_per_pixel = 8,
                 .swap = false,
                 .keeps_alpha = false};
      return true;
    case gfx::ColorSpace::gray1:
      *layout = {.red_offset = 24,
                 .green_offset = 16,
                 .blue_offset = 8,
                 .alpha_offset = 0,
                 .red_mask = 0x00ff0000,
                 .green_mask = 0x0000ff00,
                 .blue_mask = 0x000000ff,
                 .alpha_mask = 0x00000000,
                 .bits_per_pixel = 1,
                 .swap = false,
                 .keeps_alpha = false};
      return true;
    case gfx::ColorSpace::no_color_space:
      break;
  }
  return false;
}

// \a value shifted right by \a shift, left for a negative one (Haiku's
// "if (shift > 0) ... >> shift; else if (shift < 0) ... << -shift").
std::uint32_t shift_bits(std::uint32_t value, std::int32_t shift) {
  if (shift >= 32 || shift <= -32) {
    return 0;
  }
  if (shift > 0) {
    return value >> shift;
  }
  if (shift < 0) {
    return value << -shift;
  }
  return value;
}

// The bits of a component of \a bits below \a shift.
std::uint32_t component_mask(std::int32_t shift, std::int32_t bits) {
  return ((std::uint32_t(1) << bits) - 1) << (shift - bits);
}

// The brightness of the red, green and blue bytes of \a rgb (Haiku's
// brightness_for(): 0.301 R + 0.586 G + 0.113 B).
std::uint32_t brightness(std::uint32_t rgb) {
  const std::uint32_t red = (rgb >> 16) & 0xff;
  const std::uint32_t green = (rgb >> 8) & 0xff;
  const std::uint32_t blue = rgb & 0xff;
  return (red * 308 + green * 600 + blue * 116) >> 10;
}

// A buffer with a position in bytes and, for one bit pixels, the pixel's
// index in its row.
struct Cursor {
  std::size_t byte;
};

// Reads the pixel at \a cursor of \a layout (the source functions of Haiku's
// ConvertBits()); false at the end of the buffer.
bool read_pixel(std::span<const std::uint8_t> buffer, Cursor& cursor,
                gfx::ColorSpace space, std::int32_t index,
                std::uint32_t* pixel) {
  switch (space) {
    case gfx::ColorSpace::rgb24:
    case gfx::ColorSpace::rgb24_big:
      // ReadRGB24()
      if (cursor.byte + 3 > buffer.size()) {
        return false;
      }
      *pixel = buffer[cursor.byte] |
               (std::uint32_t(buffer[cursor.byte + 1]) << 8) |
               (std::uint32_t(buffer[cursor.byte + 2]) << 16);
      cursor.byte += 3;
      return true;
    case gfx::ColorSpace::gray8:
      // ReadGray8()
      if (cursor.byte + 1 > buffer.size()) {
        return false;
      }
      *pixel = buffer[cursor.byte];
      cursor.byte++;
      return true;
    case gfx::ColorSpace::gray1: {
      // ReadGray1(): a set bit is black, a clear one white
      if (cursor.byte + 1 > buffer.size()) {
        return false;
      }
      const std::int32_t shift = 7 - (index % 8);
      *pixel = ((buffer[cursor.byte] >> shift) & 0x01) != 0 ? 0x00 : 0xff;
      if (shift == 0) {
        cursor.byte++;
      }
      return true;
    }
    case gfx::ColorSpace::rgb16:
    case gfx::ColorSpace::rgb16_big:
    case gfx::ColorSpace::rgb15:
    case gfx::ColorSpace::rgb15_big:
    case gfx::ColorSpace::rgba15:
    case gfx::ColorSpace::rgba15_big: {
      if (cursor.byte + 2 > buffer.size()) {
        return false;
      }
      std::uint16_t value = 0;
      std::memcpy(&value, buffer.data() + cursor.byte, 2);
      *pixel = value;
      cursor.byte += 2;
      return true;
    }
    default: {
      if (cursor.byte + 4 > buffer.size()) {
        return false;
      }
      std::uint32_t value = 0;
      std::memcpy(&value, buffer.data() + cursor.byte, 4);
      *pixel = value;
      cursor.byte += 4;
      return true;
    }
  }
}

// Writes \a pixel at \a cursor (the destination functions of Haiku's
// ConvertBits()); false at the end of the buffer.
bool write_pixel(std::span<std::uint8_t> buffer, Cursor& cursor,
                 gfx::ColorSpace space, std::int32_t index,
                 std::uint32_t pixel) {
  switch (space) {
    case gfx::ColorSpace::rgb24:
    case gfx::ColorSpace::rgb24_big:
      // WriteRGB24(): the low three bytes, in memory order
      if (cursor.byte + 3 > buffer.size()) {
        return false;
      }
      buffer[cursor.byte] = static_cast<std::uint8_t>(pixel);
      buffer[cursor.byte + 1] = static_cast<std::uint8_t>(pixel >> 8);
      buffer[cursor.byte + 2] = static_cast<std::uint8_t>(pixel >> 16);
      cursor.byte += 3;
      return true;
    case gfx::ColorSpace::gray8:
      // WriteGray8()
      if (cursor.byte + 1 > buffer.size()) {
        return false;
      }
      buffer[cursor.byte] = static_cast<std::uint8_t>(brightness(pixel));
      cursor.byte++;
      return true;
    case gfx::ColorSpace::gray1: {
      // WriteGray1(); NewGUI: a set bit for black, as ReadGray1() reads it
      if (cursor.byte + 1 > buffer.size()) {
        return false;
      }
      const std::int32_t shift = 7 - (index % 8);
      const auto bit = static_cast<std::uint8_t>(0x01 << shift);
      if (brightness(pixel) < 128) {
        buffer[cursor.byte] =
            static_cast<std::uint8_t>(buffer[cursor.byte] | bit);
      } else {
        buffer[cursor.byte] =
            static_cast<std::uint8_t>(buffer[cursor.byte] & ~bit);
      }
      if (shift == 0) {
        cursor.byte++;
      }
      return true;
    }
    case gfx::ColorSpace::rgb16:
    case gfx::ColorSpace::rgb16_big:
    case gfx::ColorSpace::rgb15:
    case gfx::ColorSpace::rgb15_big:
    case gfx::ColorSpace::rgba15:
    case gfx::ColorSpace::rgba15_big: {
      if (cursor.byte + 2 > buffer.size()) {
        return false;
      }
      const auto value = static_cast<std::uint16_t>(pixel);
      std::memcpy(buffer.data() + cursor.byte, &value, 2);
      cursor.byte += 2;
      return true;
    }
    default: {
      if (cursor.byte + 4 > buffer.size()) {
        return false;
      }
      std::memcpy(buffer.data() + cursor.byte, &pixel, 4);
      cursor.byte += 4;
      return true;
    }
  }
}

}  // namespace

std::int32_t raw_bytes_per_row(gfx::ColorSpace color_space,
                               std::int32_t width) {
  switch (color_space) {
    case gfx::ColorSpace::rgb32:
    case gfx::ColorSpace::rgba32:
    case gfx::ColorSpace::rgb32_big:
    case gfx::ColorSpace::rgba32_big:
      return 4 * width;
    case gfx::ColorSpace::rgb24:
    case gfx::ColorSpace::rgb24_big:
      return 3 * width;
    case gfx::ColorSpace::rgb16:
    case gfx::ColorSpace::rgb15:
    case gfx::ColorSpace::rgba15:
    case gfx::ColorSpace::rgb16_big:
    case gfx::ColorSpace::rgb15_big:
    case gfx::ColorSpace::rgba15_big:
      return 2 * width;
    case gfx::ColorSpace::gray8:
      return width;
    case gfx::ColorSpace::gray1:
      return (width + 7) / 8;
    case gfx::ColorSpace::no_color_space:
      break;
  }
  return 0;
}

std::int32_t bytes_per_row(gfx::ColorSpace color_space, std::int32_t width) {
  const std::int32_t bpr = raw_bytes_per_row(color_space, width);
  // align to int32
  return (bpr + 3) & 0x7ffffffc;
}

std::expected<void, Error> convert_bits(
    std::span<const std::uint8_t> source, std::span<std::uint8_t> dest,
    std::int32_t source_bpr, std::int32_t dest_bpr,
    gfx::ColorSpace source_space, gfx::ColorSpace dest_space,
    std::int32_t from_x, std::int32_t from_y, std::int32_t to_x,
    std::int32_t to_y, std::int32_t width, std::int32_t height) {
  SourceLayout from{};
  DestLayout to{};
  if (width < 0 || height < 0 || source_bpr < 0 || dest_bpr < 0 ||
      !source_layout_of(source_space, &from) ||
      !dest_layout_of(dest_space, &to)) {
    return failure(ErrorCode::invalid_argument,
                   "bad size or unsupported color space");
  }

  // Advance the buffers to reach their offsets
  std::int64_t src_offset_x = from_x;
  std::int64_t src_offset_y = from_y;
  std::int64_t dst_offset_x = to_x;
  std::int64_t dst_offset_y = to_y;
  std::int64_t rows = height;
  std::int64_t columns = width;
  if (src_offset_x < 0) {
    dst_offset_x -= src_offset_x;
    src_offset_x = 0;
  }
  if (src_offset_y < 0) {
    dst_offset_y -= src_offset_y;
    rows += src_offset_y;
    src_offset_y = 0;
  }
  if (dst_offset_x < 0) {
    src_offset_x -= dst_offset_x;
    dst_offset_x = 0;
  }
  if (dst_offset_y < 0) {
    src_offset_y -= dst_offset_y;
    rows += dst_offset_y;
    dst_offset_y = 0;
  }

  const std::int64_t src_bits_per_row = std::int64_t(source_bpr) * 8;
  const std::int64_t dst_bits_per_row = std::int64_t(dest_bpr) * 8;

  // Ensure that the width fits
  columns = std::min(columns,
                     (src_bits_per_row - src_offset_x * from.bits_per_pixel) /
                         from.bits_per_pixel);
  columns =
      std::min(columns, (dst_bits_per_row - dst_offset_x * to.bits_per_pixel) /
                            to.bits_per_pixel);
  if (columns <= 0 || rows <= 0) {
    return {};
  }

  // NewGUI: a first row past either buffer leaves nothing to convert, and
  // the start below could overflow for it (both row lengths are positive
  // here, as columns is)
  if (src_offset_y > static_cast<std::int64_t>(source.size()) / source_bpr ||
      dst_offset_y > static_cast<std::int64_t>(dest.size()) / dest_bpr) {
    return {};
  }

  const std::int64_t src_start =
      (src_offset_y * src_bits_per_row + src_offset_x * from.bits_per_pixel) >>
      3;
  const std::int64_t dst_start =
      (dst_offset_y * dst_bits_per_row + dst_offset_x * to.bits_per_pixel) >> 3;
  if (std::cmp_greater_equal(src_start, source.size()) ||
      std::cmp_greater_equal(dst_start, dest.size())) {
    return {};
  }

  // Catch the copy case (NewGUI: within both buffers from the offsets)
  if (source_space == dest_space && from.bits_per_pixel % 8 == 0) {
    const std::int64_t copy_count = (columns * from.bits_per_pixel) >> 3;
    for (std::int64_t row = 0; row < rows; row++) {
      const std::int64_t src = src_start + (row * source_bpr);
      const std::int64_t dst = dst_start + (row * dest_bpr);
      const std::int64_t count =
          std::min({copy_count, static_cast<std::int64_t>(source.size()) - src,
                    static_cast<std::int64_t>(dest.size()) - dst});
      if (count <= 0) {
        break;
      }
      std::memcpy(dest.data() + dst, source.data() + src,
                  static_cast<std::size_t>(count));
    }
    return {};
  }

  const std::int32_t red_shift = from.red_shift - to.red_offset;
  const std::int32_t green_shift = from.green_shift - to.green_offset;
  const std::int32_t blue_shift = from.blue_shift - to.blue_offset;
  const std::int32_t alpha_shift = from.alpha_shift - to.alpha_offset;
  const std::int32_t alpha_bits = to.keeps_alpha ? from.alpha_bits : 0;
  const std::uint32_t red_mask = component_mask(from.red_shift, from.red_bits);
  const std::uint32_t green_mask =
      component_mask(from.green_shift, from.green_bits);
  const std::uint32_t blue_mask =
      component_mask(from.blue_shift, from.blue_bits);
  const std::uint32_t alpha_mask =
      alpha_bits > 0 ? component_mask(from.alpha_shift, from.alpha_bits) : 0;

  for (std::int64_t row = 0; row < rows; row++) {
    Cursor src{static_cast<std::size_t>(src_start + (row * source_bpr))};
    Cursor dst{static_cast<std::size_t>(dst_start + (row * dest_bpr))};
    auto src_index = static_cast<std::int32_t>(src_offset_x);
    auto dst_index = static_cast<std::int32_t>(dst_offset_x);
    for (std::int64_t column = 0; column < columns; column++) {
      std::uint32_t pixel = 0;
      if (!read_pixel(source, src, source_space, src_index++, &pixel)) {
        return {};
      }

      // This is valid, as only 16 bit modes will need to swap
      if (from.swap) {
        pixel = ((pixel << 8) | (pixel >> 8)) & 0xffff;
      }

      // NewGUI: each component alone; Haiku's masks let the top bits of
      // the neighboring one into the low bits of a widened component
      std::uint32_t result =
          (shift_bits(pixel & red_mask, red_shift) & to.red_mask) |
          (shift_bits(pixel & green_mask, green_shift) & to.green_mask) |
          (shift_bits(pixel & blue_mask, blue_shift) & to.blue_mask);
      if (alpha_bits > 0) {
        result |= shift_bits(pixel & alpha_mask, alpha_shift) & to.alpha_mask;
        // if we only had one alpha bit we want it to be 0/255
        if (alpha_bits == 1 && (result & to.alpha_mask) != 0) {
          result |= to.alpha_mask;
        }
      } else {
        result |= to.alpha_mask;
      }

      if (to.swap) {
        result = ((result << 8) | (result >> 8)) & 0xffff;
      }

      if (!write_pixel(dest, dst, dest_space, dst_index++, result)) {
        return {};
      }
    }
  }
  return {};
}

}  // namespace ngui::gfx::details
