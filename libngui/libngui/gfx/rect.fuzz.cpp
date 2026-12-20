/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/rect.hpp>

#include "fuzz_target.hpp"
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rrect.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <span>

namespace {

using ngui::gfx::Point;
using ngui::gfx::Radii;
using ngui::gfx::Rect;
using ngui::gfx::RRect;

// Reads the next float from the input; missing bytes count as zero.
class FloatReader {
 public:
  explicit FloatReader(std::span<const std::uint8_t> data);

  float next();

 private:
  std::span<const std::uint8_t> data_;
};

FloatReader::FloatReader(std::span<const std::uint8_t> data) : data_(data) {}

float FloatReader::next() {
  std::array<std::uint8_t, sizeof(float)> bytes{};
  const std::size_t count = std::min(data_.size(), sizeof(float));
  std::copy_n(data_.begin(), count, bytes.begin());
  data_ = data_.subspan(count);

  float value = 0.0F;
  std::memcpy(&value, bytes.data(), sizeof(value));
  return value;
}

}  // namespace

LIBNGUI_FUZZ_TARGET(Rect) {
  // What is tested: The set operations of Rect (&, |, Contains, Intersects)
  // against each other for arbitrary rectangles and points, and the bounds of
  // RRect::normalized() for arbitrary radii.
  // Success criteria: A point is in a & b exactly if it is in both; a | b
  // contains both operands; Intersects agrees with a non-empty intersection
  // and is symmetric; normalized radii are >= 0, at most half the shorter
  // side, and two adjacent radii never exceed their edge; normalizing
  // again changes nothing (DisplayList::deserialize() requires that).
  // Why it matters: The clip region (M2) and every drawing operation build on
  // these operations; the half-open edges and the empty cases are where hand
  // written tests miss combinations.
  //
  // Given
  FloatReader reader(data);
  const Rect a = {reader.next(), reader.next(), reader.next(), reader.next()};
  const Rect b = {reader.next(), reader.next(), reader.next(), reader.next()};
  const Point point = {reader.next(), reader.next()};
  const Radii radii = {.tl = reader.next(),
                       .tr = reader.next(),
                       .br = reader.next(),
                       .bl = reader.next()};

  // The invariants hold for finite input; NaN and infinity only must not
  // crash (checked by running at all, with the sanitizers).
  if (!a.is_finite() || !b.is_finite() || !point.is_finite()) {
    return;
  }

  // When
  const Rect intersection = a & b;
  const Rect bounds = a | b;

  // Then
  LIBNGUI_FUZZ_CHECK(intersection.contains(point) ==
                     (a.contains(point) && b.contains(point)));
  LIBNGUI_FUZZ_CHECK(a.intersects(b) == !intersection.is_empty());
  LIBNGUI_FUZZ_CHECK(a.intersects(b) == b.intersects(a));
  LIBNGUI_FUZZ_CHECK(a.contains(intersection) && b.contains(intersection));
  LIBNGUI_FUZZ_CHECK(bounds.contains(a) && bounds.contains(b));
  LIBNGUI_FUZZ_CHECK(!a.contains(point) || bounds.contains(point));

  if (a.is_empty() || !std::isfinite(a.width()) || !std::isfinite(a.height())) {
    return;
  }

  const RRect normalized = RRect{.rect = a, .radii = radii}.normalized();
  LIBNGUI_FUZZ_CHECK(normalized.normalized() == normalized);
  const Radii fitted = normalized.radii;
  const float limit = std::min(a.width(), a.height()) / 2.0F;
  for (const float radius : {fitted.tl, fitted.tr, fitted.br, fitted.bl}) {
    LIBNGUI_FUZZ_CHECK(radius >= 0.0F && radius <= limit);
  }
  LIBNGUI_FUZZ_CHECK(fitted.tl + fitted.tr <= a.width());
  LIBNGUI_FUZZ_CHECK(fitted.br + fitted.bl <= a.width());
  LIBNGUI_FUZZ_CHECK(fitted.tr + fitted.br <= a.height());
  LIBNGUI_FUZZ_CHECK(fitted.bl + fitted.tl <= a.height());
}
