/*
 * Copyright 2001-2015, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Ported from Haiku: src/kits/interface/Bitmap.cpp (commit b1d497bb69), the
// part of a bitmap without app_server link (B_BITMAP_NO_SERVER_LINK).
//
// Differences to Haiku: see the class block of gfx::Bitmap. Haiku's
// IntegerWidth() + 1 is the width rounded up of the half-open bounds;
// import_bits() with a size takes pixel counts (Haiku: BSize, one less).

#include <libngui/gfx/bitmap.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/image_registry.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/private/color_conversion.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>

#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::gfx {

namespace {

// Whether \a data and \a bits share bytes: a bitmap that imports its own
// pixels.
bool shares_bytes(std::span<const std::uint8_t> data,
                  std::span<const std::uint8_t> bits) {
  // std::less orders pointers into different arrays too
  const std::less<> before;
  return !data.empty() && !bits.empty() &&
         before(std::to_address(data.begin()), std::to_address(bits.end())) &&
         before(std::to_address(bits.begin()), std::to_address(data.end()));
}

}  // namespace

Bitmap::Bitmap(gfx::Rect bounds, ColorSpace color_space,
               std::int32_t bytes_per_row) {
  // check params
  const float width_f = std::ceil(bounds.x1 - bounds.x0);
  const float height_f = std::ceil(bounds.y1 - bounds.y0);
  if (!(width_f >= 1) || !(height_f >= 1) ||
      details::raw_bytes_per_row(color_space, 1) == 0) {
    return;
  }
  // bounds is in floats and might be valid but much larger than what we
  // can handle the size could not be expressed in int32
  if (static_cast<double>(width_f) * static_cast<double>(height_f) >
      static_cast<double>(INT_MAX / 4)) {
    return;
  }

  const auto width = static_cast<std::int32_t>(width_f);
  const auto height = static_cast<std::int32_t>(height_f);
  const std::int32_t bpr = details::bytes_per_row(color_space, width);
  // NewGUI: only any_bytes_per_row stands for padded rows, as in
  // import_bits(); another negative value is shorter than a row and invalid
  // (API consistency analysis 2026-12-16T15-02-14, finding 41)
  if (bytes_per_row == any_bytes_per_row) {
    bytes_per_row = bpr;
  } else if (bytes_per_row < details::raw_bytes_per_row(color_space, width)) {
    return;
  }
  // NewGUI: rows of any length a caller asks for, but no more than the
  // whole bitmap may hold
  if (static_cast<double>(bytes_per_row) * height >
      static_cast<double>(INT_MAX)) {
    return;
  }

  bits_.assign(static_cast<std::size_t>(bytes_per_row) *
                   static_cast<std::size_t>(height),
               0);
  bounds_ = {bounds.x0, bounds.y0, bounds.x0 + width_f, bounds.y0 + height_f};
  width_ = width;
  height_ = height;
  bytes_per_row_ = bytes_per_row;
  color_space_ = color_space;
}

Bitmap::Bitmap(const Bitmap& source)
    : bits_(source.bits_),
      bounds_(source.bounds_),
      width_(source.width_),
      height_(source.height_),
      bytes_per_row_(source.bytes_per_row_),
      color_space_(source.color_space_),
      logical_size_(source.logical_size_) {}

Bitmap& Bitmap::operator=(const Bitmap& source) {
  if (this == &source) {
    return *this;
  }
  changed();
  bits_ = source.bits_;
  bounds_ = source.bounds_;
  width_ = source.width_;
  height_ = source.height_;
  bytes_per_row_ = source.bytes_per_row_;
  color_space_ = source.color_space_;
  logical_size_ = source.logical_size_;
  return *this;
}

Bitmap::Bitmap(Bitmap&& source) noexcept
    : bits_(std::move(source.bits_)),
      bounds_(std::exchange(source.bounds_, {})),
      width_(std::exchange(source.width_, 0)),
      height_(std::exchange(source.height_, 0)),
      bytes_per_row_(std::exchange(source.bytes_per_row_, 0)),
      color_space_(
          std::exchange(source.color_space_, ColorSpace::no_color_space)),
      logical_size_(std::exchange(source.logical_size_, std::nullopt)),
      image_(std::exchange(source.image_, 0)) {
  source.bits_.clear();
}

Bitmap& Bitmap::operator=(Bitmap&& source) noexcept {
  if (this == &source) {
    return *this;
  }
  changed();
  bits_ = std::move(source.bits_);
  source.bits_.clear();
  bounds_ = std::exchange(source.bounds_, {});
  width_ = std::exchange(source.width_, 0);
  height_ = std::exchange(source.height_, 0);
  bytes_per_row_ = std::exchange(source.bytes_per_row_, 0);
  color_space_ = std::exchange(source.color_space_, ColorSpace::no_color_space);
  logical_size_ = std::exchange(source.logical_size_, std::nullopt);
  image_ = std::exchange(source.image_, 0);
  return *this;
}

Bitmap::~Bitmap() { changed(); }

std::expected<void, Error> Bitmap::init_check() const {
  if (color_space_ == ColorSpace::no_color_space) {
    return failure(ErrorCode::invalid_argument,
                   "bad bounds, color space or bytes per row");
  }
  return {};
}

bool Bitmap::is_valid() const { return init_check().has_value(); }

std::span<std::uint8_t> Bitmap::bits() {
  changed();
  return bits_;
}

std::span<const std::uint8_t> Bitmap::bits() const { return bits_; }

std::size_t Bitmap::bits_length() const { return bits_.size(); }

std::int32_t Bitmap::bytes_per_row() const { return bytes_per_row_; }

ColorSpace Bitmap::color_space() const { return color_space_; }

gfx::Rect Bitmap::bounds() const { return bounds_; }

std::int32_t Bitmap::pixel_width() const { return width_; }

std::int32_t Bitmap::pixel_height() const { return height_; }

std::expected<void, Error> Bitmap::import_bits(
    std::span<const std::uint8_t> data, std::int32_t bytes_per_row,
    std::int32_t offset, ColorSpace color_space) {
  if (!is_valid()) {
    return failure(ErrorCode::invalid_argument, "invalid bitmap");
  }
  // NewGUI: a bitmap may import its own pixels, to move its content. The
  // conversion goes row by row and would read rows it has written, and
  // memcpy() does not take a row onto itself: such a source is copied first.
  if (shares_bytes(data, bits_)) {
    const std::vector<std::uint8_t> copy(data.begin(), data.end());
    return import_bits(copy, bytes_per_row, offset, color_space);
  }
  if (offset < 0 || static_cast<std::size_t>(offset) > bits_.size()) {
    return failure(ErrorCode::invalid_argument, "bad offset");
  }

  if (bytes_per_row <= 0) {
    if (bytes_per_row == any_bytes_per_row) {
      bytes_per_row = details::bytes_per_row(color_space, width_);
    } else {
      return failure(ErrorCode::invalid_argument, "bad bytes per row");
    }
  }

  changed();
  return details::convert_bits(
      data,
      std::span<std::uint8_t>(bits_).subspan(static_cast<std::size_t>(offset)),
      bytes_per_row, bytes_per_row_, color_space, color_space_, 0, 0, 0, 0,
      width_, height_);
}

std::expected<void, Error> Bitmap::import_bits(
    std::span<const std::uint8_t> data, std::int32_t bytes_per_row,
    ColorSpace color_space, gfx::Point from, gfx::Point to, gfx::Size size) {
  if (!is_valid()) {
    return failure(ErrorCode::invalid_argument, "invalid bitmap");
  }
  // NewGUI: a bitmap may import its own pixels, to move its content. The
  // conversion goes row by row and would read rows it has written, and
  // memcpy() does not take a row onto itself: such a source is copied first.
  if (shares_bytes(data, bits_)) {
    const std::vector<std::uint8_t> copy(data.begin(), data.end());
    return import_bits(copy, bytes_per_row, color_space, from, to, size);
  }
  // float(INT_MAX) is 2^31, which does not fit an int32 any more
  if (!(size.w >= 0) || !(size.h >= 0) || !(size.w < 2147483648.0F) ||
      !(size.h < 2147483648.0F)) {
    return failure(ErrorCode::invalid_argument, "bad size");
  }

  if (bytes_per_row <= 0) {
    if (bytes_per_row == any_bytes_per_row) {
      bytes_per_row = details::bytes_per_row(color_space, width_);
    } else {
      return failure(ErrorCode::invalid_argument, "bad bytes per row");
    }
  }

  // NewGUI: the pixel a point lies in (floor, as Region::contains()), and
  // whole pixels covering a size (ceil, as the constructor); Haiku's
  // (int32) casts moved -0.5 to pixel 0 and cut a size of 1.9 to 1 (API
  // consistency analysis 2026-12-16T15-02-14, finding 40)
  const auto point = [](float value) {
    if (!(value > static_cast<float>(INT_MIN)) ||
        !(value < static_cast<float>(INT_MAX))) {
      return value > 0 ? INT_MAX : INT_MIN;
    }
    return static_cast<std::int32_t>(std::floor(value));
  };
  changed();
  return details::convert_bits(data, bits_, bytes_per_row, bytes_per_row_,
                               color_space, color_space_, point(from.x),
                               point(from.y), point(to.x), point(to.y),
                               static_cast<std::int32_t>(std::ceil(size.w)),
                               static_cast<std::int32_t>(std::ceil(size.h)));
}

std::expected<void, Error> Bitmap::import_bits(const Bitmap& bitmap) {
  if (!is_valid()) {
    return failure(ErrorCode::invalid_argument, "invalid bitmap");
  }
  if (!bitmap.is_valid() || bitmap.bounds() != bounds_) {
    return failure(ErrorCode::invalid_argument, "other bounds");
  }

  return import_bits(bitmap.bits(), bitmap.bytes_per_row(), 0,
                     bitmap.color_space());
}

std::expected<void, Error> Bitmap::import_bits(const Bitmap& bitmap,
                                               gfx::Point from, gfx::Point to,
                                               gfx::Size size) {
  if (!is_valid()) {
    return failure(ErrorCode::invalid_argument, "invalid bitmap");
  }
  if (!bitmap.is_valid()) {
    return failure(ErrorCode::invalid_argument, "invalid source");
  }

  return import_bits(bitmap.bits(), bitmap.bytes_per_row(),
                     bitmap.color_space(), from, to, size);
}

gfx::Size Bitmap::logical_size() const {
  return logical_size_.value_or(
      gfx::Size{static_cast<float>(width_), static_cast<float>(height_)});
}

void Bitmap::set_logical_size(gfx::Size size) {
  changed();
  logical_size_ = size;
}

gfx::ImageHandle Bitmap::image() const {
  if (image_ != 0 || !is_valid()) {
    return image_;
  }

  // The registry takes RGBA bytes, not premultiplied (B_RGBA32 with red and
  // blue swapped).
  const std::int32_t stride = width_ * 4;
  std::vector<std::uint8_t> rgba(
      static_cast<std::size_t>(stride) * static_cast<std::size_t>(height_), 0);
  if (!details::convert_bits(bits_, rgba, bytes_per_row_, stride, color_space_,
                             ColorSpace::rgba32, 0, 0, 0, 0, width_, height_)
           .has_value()) {
    return 0;
  }
  for (std::size_t i = 0; i + 3 < rgba.size(); i += 4) {
    std::swap(rgba[i], rgba[i + 2]);
  }
  const extension::PixelData pixels{.width = width_,
                                    .height = height_,
                                    .stride = static_cast<std::size_t>(stride),
                                    .bytes = rgba};
  if (auto image =
          gfx::ImageRegistry::get_default().add(pixels, logical_size_)) {
    image_ = *image;
  }
  return image_;
}

void Bitmap::changed() {
  if (image_ != 0) {
    (void)gfx::ImageRegistry::get_default().release(image_);
    image_ = 0;
  }
}

std::expected<std::vector<std::byte>, Error> encode_png(
    const Bitmap& bitmap, std::string_view backend_name) {
  if (!bitmap.is_valid()) {
    return failure(ErrorCode::invalid_argument, "an invalid bitmap");
  }
  // as B_RGBA32 (B, G, R, A in memory), then R and B swapped: the RGBA of
  // PixelData
  const std::int32_t width = bitmap.pixel_width();
  const std::int32_t height = bitmap.pixel_height();
  const std::size_t stride = static_cast<std::size_t>(width) * 4;
  std::vector<std::uint8_t> rgba(stride * static_cast<std::size_t>(height));
  if (auto converted = details::convert_bits(
          bitmap.bits(), rgba, bitmap.bytes_per_row(),
          static_cast<std::int32_t>(stride), bitmap.color_space(),
          ColorSpace::rgba32, 0, 0, 0, 0, width, height);
      !converted.has_value()) {
    return std::unexpected(converted.error());
  }
  for (std::size_t i = 0; i + 3 < rgba.size(); i += 4) {
    std::swap(rgba[i], rgba[i + 2]);
  }

  auto backend = backend_name.empty()
                     ? gfx::BackendRegistry::get_default().create_preferred({})
                     : gfx::BackendRegistry::get_default().create(backend_name);
  if (!backend.has_value()) {
    return std::unexpected(backend.error());
  }
  return (*backend)->encode_png(
      {.width = width, .height = height, .stride = stride, .bytes = rgba});
}

}  // namespace ngui::gfx
