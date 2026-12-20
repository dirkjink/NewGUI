/*
 * Copyright 2003-2014 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/Region.cpp (commit b1d497bb69)
 *
 *  Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      Stefano Ceccherini, burton666@libero.it
 */

#include <libngui/gfx/region.hpp>

#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/private/region_support.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <span>

namespace ngui::gfx {

namespace {

// From Haiku's headers/private/interface/clipping.h, for the internal format.
inline void offset_rect(details::ClippingRect& rect, std::int32_t x,
                        std::int32_t y) {
  rect.left += x;
  rect.top += y;
  rect.right += x;
  rect.bottom += y;
}

// The \a count rectangles of a region's buffer \a data.
std::span<details::ClippingRect> rectangles(details::ClippingRect* data,
                                            std::int32_t count) {
  return {data, static_cast<std::size_t>(count)};
}

}  // namespace

const static std::int32_t data_block_size = 8;

Region::Region()
    : count_(0),
      data_size_(0),
      bounds_(
          details::ClippingRect{.left = 0, .top = 0, .right = 0, .bottom = 0}),
      data_(nullptr) {
  set_size(data_block_size);
}

Region::Region(const Region& other)
    : count_(0),
      data_size_(0),
      bounds_(
          details::ClippingRect{.left = 0, .top = 0, .right = 0, .bottom = 0}),
      data_(nullptr) {
  *this = other;
}

Region::Region(const IntRect& rect)
    : count_(0),
      data_size_(1),
      bounds_(
          details::ClippingRect{.left = 0, .top = 0, .right = 0, .bottom = 0}),
      data_(&bounds_) {
  if (rect.is_empty()) {
    return;
  }

  bounds_ = convert_to_internal(rect);
  count_ = 1;
}

Region::Region(Region&& other) noexcept
    : count_(0),
      data_size_(0),
      bounds_(
          details::ClippingRect{.left = 0, .top = 0, .right = 0, .bottom = 0}),
      data_(nullptr) {
  move_from(other);
}

// NOTE: private constructor
Region::Region(const details::ClippingRect& clipping)
    : count_(1), data_size_(1), bounds_(clipping), data_(&bounds_) {}

Region::~Region() {
  if (data_ != &bounds_) {
    // Haiku's region keeps its rectangles in a buffer that realloc() grows
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory,cppcoreguidelines-no-malloc)
    free(data_);
  }
}

Region& Region::operator=(const Region& other) {
  if (&other == this) {
    return *this;
  }

  // handle reallocation if we're too small to contain the other's data
  if (set_size(other.data_size_)) {
    // As in operator==: no memcpy() from the null buffer of a moved-from
    // region.
    if (other.count_ > 0 && data_ != nullptr) {
      memcpy(data_, other.data_,
             static_cast<std::size_t>(other.count_) *
                 sizeof(details::ClippingRect));
    }

    bounds_ = other.bounds_;
    count_ = other.count_;
  }

  return *this;
}

Region& Region::operator=(Region&& other) noexcept {
  move_from(other);

  return *this;
}

bool Region::operator==(const Region& other) const {
  if (&other == this) {
    return true;
  }

  if (count_ != other.count_) {
    return false;
  }

  // A moved-from region has no buffer, and memcmp() with a null pointer is
  // undefined even for zero bytes (found by the fuzz target Region).
  if (count_ == 0) {
    return true;
  }

  return memcmp(data_, other.data_,
                static_cast<std::size_t>(count_) *
                    sizeof(details::ClippingRect)) == 0;
}

void Region::set(const IntRect& rect) {
  set_size(1);

  if (!rect.is_empty() && data_ != nullptr) {
    count_ = 1;
    *data_ = bounds_ = convert_to_internal(rect);
  } else {
    make_empty();
  }
}

void Region::move_from(Region& other) {
  if (&other == this) {
    return;
  }

  if (other.count_rects() <= 0) {
    make_empty();
    return;
  }
  if (other.count_rects() == 1) {
    set(other.bounds());
    other.make_empty();
    return;
  }
  // Haiku overwrites data_ here without freeing it, which leaks the
  // buffer of every region that is moved into (still so in Haiku's
  // commit 80fcf2df19; found by the fuzz target Region).
  if (data_ != &bounds_) {
    // Haiku's region keeps its rectangles in a buffer that realloc() grows
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory,cppcoreguidelines-no-malloc)
    free(data_);
  }

  count_ = other.count_;
  data_size_ = other.data_size_;
  bounds_ = other.bounds_;
  data_ = other.data_;

  other.count_ = 0;
  other.data_size_ = 0;
  other.bounds_ =
      details::ClippingRect{.left = 0, .top = 0, .right = 0, .bottom = 0};
  other.data_ = nullptr;
}

IntRect Region::bounds() const { return convert_from_internal(bounds_); }

IntRect Region::rect_at(std::int32_t index) const {
  if (index >= 0 && index < count_) {
    return convert_from_internal(
        rectangles(data_, count_)[static_cast<std::size_t>(index)]);
  }

  return IntRect{.x0 = 0, .y0 = 0, .x1 = 0, .y1 = 0};
  // an empty IntRect
}

std::int32_t Region::count_rects() const { return count_; }

bool Region::is_empty() const { return count_ == 0; }

bool Region::intersects(const IntRect& rect) const {
  if (rect.is_empty()) {
    return false;
  }

  return Support::x_rect_in_region(this, convert_to_internal(rect)) !=
         Support::RectInRegion::out;
}

bool Region::contains(Point point) const {
  if (!point.is_finite()) {
    return false;
  }

  // floor() instead of Haiku's cast, which rounds towards zero and would
  // put (-0.5, 0) into the pixel (0, 0).
  const float x = floorf(point.x);
  const float y = floorf(point.y);
  // NewGUI: a point beyond int32 lies outside every region; the cast
  // would be undefined.
  if (!(x >= -2147483648.0F && x < 2147483648.0F && y >= -2147483648.0F &&
        y < 2147483648.0F)) {
    return false;
  }
  return contains(static_cast<std::int32_t>(x), static_cast<std::int32_t>(y));
}

bool Region::contains(std::int32_t x, std::int32_t y) const {
  return Support::x_point_in_region(this, x, y);
}

void Region::offset_by(std::int32_t x, std::int32_t y) {
  if (x == 0 && y == 0) {
    return;
  }

  if (count_ > 0) {
    if (data_ != &bounds_) {
      for (details::ClippingRect& rect : rectangles(data_, count_)) {
        offset_rect(rect, x, y);
      }
    }

    offset_rect(bounds_, x, y);
  }
}

void Region::make_empty() {
  bounds_ = details::ClippingRect{.left = 0, .top = 0, .right = 0, .bottom = 0};
  count_ = 0;
}

void Region::include(const IntRect& rect) {
  if (rect.is_empty()) {
    return;
  }

  // use private clipping_rect constructor which avoids malloc()
  const Region temp(convert_to_internal(rect));

  Region result;
  Support::x_union_region(this, &temp, &result);

  adopt_region_data(result);
}

void Region::include(const Region& region) {
  Region result;
  Support::x_union_region(this, &region, &result);

  adopt_region_data(result);
}

void Region::exclude(const IntRect& rect) {
  if (rect.is_empty()) {
    return;
  }

  // use private clipping_rect constructor which avoids malloc()
  const Region temp(convert_to_internal(rect));

  Region result;
  Support::x_subtract_region(this, &temp, &result);

  adopt_region_data(result);
}

void Region::exclude(const Region& region) {
  Region result;
  Support::x_subtract_region(this, &region, &result);

  adopt_region_data(result);
}

void Region::intersect_with(const IntRect& rect) {
  if (rect.is_empty()) {
    make_empty();
    return;
  }

  // use private clipping_rect constructor which avoids malloc()
  const Region temp(convert_to_internal(rect));
  intersect_with(temp);
}

void Region::intersect_with(const Region& region) {
  Region result;
  Support::x_intersect_region(this, &region, &result);

  adopt_region_data(result);
}

void Region::exclusive_include(const Region& region) {
  Region result;
  Support::x_xor_region(this, &region, &result);

  adopt_region_data(result);
}

// \fn void Region::adopt_region_data(Region& region)
// \brief Takes over the data of \a region and empties it.
//
// \param region The \a region to adopt data from.
void Region::adopt_region_data(Region& region) {
  count_ = region.count_;
  data_size_ = region.data_size_;
  bounds_ = region.bounds_;
  if (data_ != &bounds_) {
    // Haiku's region keeps its rectangles in a buffer that realloc() grows
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory,cppcoreguidelines-no-malloc)
    free(data_);
  }
  if (region.data_ != &region.bounds_) {
    data_ = region.data_;
  } else {
    data_ = &bounds_;
  }

  // NOTE: make_empty() is not called since adopt_region_data is only
  // called with internally allocated regions, so they don't need to
  // be left in a valid state.
  region.data_ = nullptr;
}

// \fn bool Region::set_size(int32 new_size)
// \brief Reallocate the memory in the region.
//
// \param new_size The amount of rectangles that the region should be
//     able to hold.
bool Region::set_size(std::int32_t new_size) {
  // we never shrink the size
  new_size = data_size_ > new_size ? data_size_ : new_size;
  if (new_size == data_size_) {
    return true;
  }

  // align new_size to multiple of data_block_size
  new_size =
      ((new_size + data_block_size - 1) / data_block_size) * data_block_size;

  // new_size is at least 1 here: it is at least data_size_, which is never
  // negative, and differs from it.
  // Haiku's region keeps its rectangles in a buffer that realloc() grows
  // NOLINTBEGIN(cppcoreguidelines-owning-memory,cppcoreguidelines-no-malloc)
  if (data_ == &bounds_) {
    data_ = static_cast<details::ClippingRect*>(malloc(
        static_cast<std::size_t>(new_size) * sizeof(details::ClippingRect)));
    if (data_ != nullptr) {
      *data_ = bounds_;
    }
  } else if (data_ != nullptr) {
    auto* resized_data = static_cast<details::ClippingRect*>(realloc(
        data_,
        static_cast<std::size_t>(new_size) * sizeof(details::ClippingRect)));
    if (resized_data == nullptr) {
      // failed to resize, but we cannot keep the
      // previous state of the object
      free(data_);
      data_ = nullptr;
    } else {
      data_ = resized_data;
    }
  } else {
    data_ = static_cast<details::ClippingRect*>(malloc(
        static_cast<std::size_t>(new_size) * sizeof(details::ClippingRect)));
  }
  // NOLINTEND(cppcoreguidelines-owning-memory,cppcoreguidelines-no-malloc)

  if (data_ == nullptr) {
    // allocation actually failed
    data_size_ = 0;
    make_empty();
    return false;
  }

  data_size_ = new_size;
  return true;
}

details::ClippingRect Region::convert_to_internal(const IntRect& rect) {
  // The internal format is half-open as well: right and bottom exclusive.
  return details::ClippingRect{
      .left = rect.x0, .top = rect.y0, .right = rect.x1, .bottom = rect.y1};
}

IntRect Region::convert_from_internal(const details::ClippingRect& rect) {
  return IntRect{
      .x0 = rect.left, .y0 = rect.top, .x1 = rect.right, .y1 = rect.bottom};
}

}  // namespace ngui::gfx
