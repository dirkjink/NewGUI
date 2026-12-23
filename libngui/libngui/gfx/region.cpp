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
#include <span>
#include <utility>
#include <vector>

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

}  // namespace

Region::Region() = default;

Region::Region(const Region& other) = default;

Region::Region(const IntRect& rect) { set(rect); }

Region::Region(Region&& other) noexcept
    : bounds_(std::exchange(other.bounds_, details::ClippingRect{})),
      rects_(std::exchange(other.rects_, {})) {}

// NOTE: private constructor
Region::Region(const details::ClippingRect& clipping) : bounds_(clipping) {}

// NOTE: private constructor
Region::Region(const details::ClippingRect& bounds,
               std::vector<details::ClippingRect> rects)
    : bounds_(bounds), rects_(std::move(rects)) {
  if (rects_.size() < 2) {
    rects_.clear();
  }
}

Region::~Region() = default;

Region& Region::operator=(const Region& other) = default;

Region& Region::operator=(Region&& other) noexcept {
  move_from(other);

  return *this;
}

bool Region::operator==(const Region& other) const {
  return bounds_ == other.bounds_ && rects_ == other.rects_;
}

void Region::set(const IntRect& rect) {
  bounds_ =
      rect.is_empty() ? details::ClippingRect{} : convert_to_internal(rect);
  rects_.clear();
}

void Region::move_from(Region& other) {
  if (&other == this) {
    return;
  }
  bounds_ = std::exchange(other.bounds_, details::ClippingRect{});
  rects_ = std::exchange(other.rects_, {});
}

IntRect Region::bounds() const { return convert_from_internal(bounds_); }

IntRect Region::rect_at(std::int32_t index) const {
  if (index >= 0 && index < count_rects()) {
    return convert_from_internal(rects()[static_cast<std::size_t>(index)]);
  }

  return IntRect{.x0 = 0, .y0 = 0, .x1 = 0, .y1 = 0};
  // an empty IntRect
}

std::int32_t Region::count_rects() const {
  return static_cast<std::int32_t>(rects().size());
}

bool Region::is_empty() const { return bounds_ == details::ClippingRect{}; }

bool Region::intersects(const IntRect& rect) const {
  if (rect.is_empty()) {
    return false;
  }

  return Support::x_rect_in_region(*this, convert_to_internal(rect)) !=
         Support::RectInRegion::out;
}

bool Region::contains(Point point) const {
  if (!point.is_finite()) {
    return false;
  }

  // floor() instead of Haiku's cast, which rounds towards zero and would
  // put (-0.5, 0) into the pixel (0, 0).
  const float x = std::floor(point.x);
  const float y = std::floor(point.y);
  // NewGUI: a point beyond int32 lies outside every region; the cast
  // would be undefined.
  if (!(x >= -2147483648.0F && x < 2147483648.0F && y >= -2147483648.0F &&
        y < 2147483648.0F)) {
    return false;
  }
  return contains(static_cast<std::int32_t>(x), static_cast<std::int32_t>(y));
}

bool Region::contains(std::int32_t x, std::int32_t y) const {
  return Support::x_point_in_region(*this, x, y);
}

void Region::offset_by(std::int32_t x, std::int32_t y) {
  if (x == 0 && y == 0) {
    return;
  }

  if (is_empty()) {
    return;
  }
  for (details::ClippingRect& rect : rects_) {
    offset_rect(rect, x, y);
  }
  offset_rect(bounds_, x, y);
}

void Region::make_empty() {
  bounds_ = {};
  rects_.clear();
}

void Region::include(const IntRect& rect) {
  if (rect.is_empty()) {
    return;
  }

  const Region temp(convert_to_internal(rect));

  *this = Support::x_union_region(*this, temp);
}

void Region::include(const Region& region) {
  *this = Support::x_union_region(*this, region);
}

void Region::exclude(const IntRect& rect) {
  if (rect.is_empty()) {
    return;
  }

  const Region temp(convert_to_internal(rect));

  *this = Support::x_subtract_region(*this, temp);
}

void Region::exclude(const Region& region) {
  *this = Support::x_subtract_region(*this, region);
}

void Region::intersect_with(const IntRect& rect) {
  if (rect.is_empty()) {
    make_empty();
    return;
  }

  const Region temp(convert_to_internal(rect));
  intersect_with(temp);
}

void Region::intersect_with(const Region& region) {
  *this = Support::x_intersect_region(*this, region);
}

void Region::exclusive_include(const Region& region) {
  *this = Support::x_xor_region(*this, region);
}

// The rectangles, sorted in bands; valid until the region changes.
std::span<const details::ClippingRect> Region::rects() const {
  if (!rects_.empty()) {
    return rects_;
  }
  return {&bounds_, is_empty() ? 0U : 1U};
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
