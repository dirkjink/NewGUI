/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include <libngui/gfx/bitmap.hpp>

namespace {

using namespace ngui;

// The bytes of a fuzz input, taken one after the other; zeros at the end.
class Bytes {
 public:
  explicit Bytes(std::span<const std::uint8_t> data) : data_(data) {}

  [[nodiscard]] bool at_end() const { return next_ >= data_.size(); }

  std::uint8_t next() { return next_ < data_.size() ? data_[next_++] : 0; }

  // A signed small value, -32 .. 95.
  float coordinate() {
    return static_cast<float>(static_cast<int>(next() % 128) - 32);
  }

 private:
  std::span<const std::uint8_t> data_;
  std::size_t next_ = 0;
};

gfx::ColorSpace space_from(std::uint8_t byte) {
  // all of them, no_color_space included
  return static_cast<gfx::ColorSpace>(byte % 15);
}

// Imports raw data of a length, row length, offset and color space the
// bytes give and checks that it succeeds exactly when they are valid.
void import_raw(gfx::Bitmap& bitmap, Bytes& bytes, std::uint8_t& pattern) {
  // raw data
  std::vector<std::uint8_t> raw(static_cast<std::size_t>(bytes.next()) * 4);
  for (std::uint8_t& byte : raw) {
    byte = pattern++;
  }
  const std::uint8_t raw_row = bytes.next();
  const std::int32_t raw_bpr =
      raw_row == 0 ? gfx::any_bytes_per_row : raw_row - 64;
  const auto offset = (static_cast<std::int32_t>(bytes.next()) * 4) - 8;
  const gfx::ColorSpace raw_space = space_from(bytes.next());
  const auto result = bitmap.import_bits(raw, raw_bpr, offset, raw_space);
  const bool valid = raw_space != gfx::ColorSpace::no_color_space &&
                     (raw_bpr > 0 || raw_bpr == gfx::any_bytes_per_row) &&
                     offset >= 0 &&
                     static_cast<std::size_t>(offset) <= bitmap.bits_length();
  LIBNGUI_FUZZ_CHECK(result.has_value() == valid);
}

// Imports a part of a second bitmap at a place and of a size the bytes give
// and checks that the rows of the bitmap, which is height pixels high, the
// part cannot reach keep their bytes.
void import_part(gfx::Bitmap& bitmap, Bytes& bytes, std::uint8_t& pattern,
                 float height) {
  // a part of another bitmap
  const gfx::ColorSpace other_space = space_from(bytes.next());
  gfx::Bitmap other({0, 0, static_cast<float>(1 + (bytes.next() % 48)),
                     static_cast<float>(1 + (bytes.next() % 24))},
                    other_space);
  for (std::uint8_t& byte : other.bits()) {
    byte = pattern++;
  }
  const float from_x = bytes.coordinate();
  const float from_y = bytes.coordinate();
  const float to_x = bytes.coordinate();
  const float to_y = bytes.coordinate();
  const auto size_w = static_cast<float>(bytes.next() % 80);
  const auto size_h = static_cast<float>(bytes.next() % 40);
  const std::vector<std::uint8_t> before(bitmap.bits().begin(),
                                         bitmap.bits().end());
  const auto result = bitmap.import_bits(other, {from_x, from_y}, {to_x, to_y},
                                         {size_w, size_h});
  LIBNGUI_FUZZ_CHECK(result.has_value() == other.is_valid());
  // the rows the target rectangle (moved by a source outside) cannot
  // reach keep their bytes
  const float top = to_y - std::min(from_y, 0.0F);
  const float bottom = to_y + size_h;
  const std::span<const std::uint8_t> after = bitmap.bits();
  for (std::int32_t row = 0; row < static_cast<std::int32_t>(height); row++) {
    if (static_cast<float>(row) >= top && static_cast<float>(row) < bottom) {
      continue;
    }
    const std::int32_t offset = row * bitmap.bytes_per_row();
    const auto start = static_cast<std::size_t>(offset);
    LIBNGUI_FUZZ_CHECK(std::equal(
        after.begin() + static_cast<std::ptrdiff_t>(start),
        after.begin() +
            static_cast<std::ptrdiff_t>(
                start + static_cast<std::size_t>(bitmap.bytes_per_row())),
        before.begin() + static_cast<std::ptrdiff_t>(start)));
  }
}

}  // namespace

LIBNGUI_FUZZ_TARGET(Bitmap) {
  // What is tested: A bitmap of 1 to 64 × 1 to 32 pixels in any color
  // space, with rows of any length the bytes give, filled with a pattern;
  // then imports: from raw data of any length, row length, offset and color
  // space, and parts of a second bitmap at any place, of any size, also
  // outside both.
  // Success criteria: No crash or sanitizer report (nothing is read or
  // written outside the buffers). An import with a valid color space and
  // row length succeeds; one with an invalid one fails. A part import
  // changes only the rows it reaches: rows above and below the target
  // rectangle keep their bytes. image() gives a handle for every valid
  // bitmap.
  // Why it matters: import_bits() takes sizes, offsets and lengths from
  // applications and files; Haiku's version could write past its buffer.
  //
  Bytes bytes(data);
  const auto width = static_cast<float>(1 + (bytes.next() % 64));
  const auto height = static_cast<float>(1 + (bytes.next() % 32));
  const gfx::ColorSpace space = space_from(bytes.next());
  const std::uint8_t row_byte = bytes.next();
  const std::int32_t bytes_per_row =
      row_byte < 128 ? gfx::any_bytes_per_row : row_byte % 200;
  gfx::Bitmap bitmap({0, 0, width, height}, space, bytes_per_row);
  if (!bitmap.is_valid()) {
    return;
  }
  std::uint8_t pattern = 0;
  for (std::uint8_t& byte : bitmap.bits()) {
    byte = pattern++;
  }

  while (!bytes.at_end()) {
    const std::uint8_t operation = bytes.next();
    if (operation % 2 == 0) {
      import_raw(bitmap, bytes, pattern);
    } else {
      import_part(bitmap, bytes, pattern, height);
    }
  }
  LIBNGUI_FUZZ_CHECK(bitmap.image() != 0);
}
