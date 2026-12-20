/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief IntRect: a half-open rectangle in whole logical pixels.

#include <libngui/export.hpp>
#include <libngui/gfx/rect.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace ngui::gfx {

/// An axis-parallel rectangle in whole logical pixels, **half-open** like Rect:
/// it covers `[x0, x1) × [y0, y1)`. The clip region (Region, specification 7)
/// is a list of these.
///
/// Replaces Haiku's clipping_rect, which is inclusive in its public use (`{0,
/// 0, 9, 9}` covers 10 × 10 pixels) and exclusive inside BRegion.
///
/// An aggregate and trivially copyable: `IntRect{x0, y0, x1, y1}`.
struct LIBNGUI_EXPORT IntRect {
  std::int32_t x0;  ///< Left edge, inclusive.
  std::int32_t y0;  ///< Top edge, inclusive.
  std::int32_t x1;  ///< Right edge, exclusive.
  std::int32_t y1;  ///< Bottom edge, exclusive.

  /// Every edge of \a rect rounded with `floor(v + 0.5)` (specification 7),
  /// clamped to ±2^30, which every edge fits in (the width and height of such
  /// a rectangle are limited by width() and height()); a rectangle with a NaN
  /// edge gives the empty `IntRect{0, 0, 0, 0}`.
  /// \param rect The rectangle to round, in logical pixels.
  /// \return The rounded rectangle; `IntRect{0, 0, 0, 0}` if an edge of \a rect
  /// is NaN.
  [[nodiscard]] static IntRect rounded_from(const Rect& rect);

  /// Exact comparison of all four edges.
  /// \param other The rectangle to compare with.
  /// \return Whether all four edges are equal.
  constexpr bool operator==(const IntRect& other) const = default;

  /// `x1 - x0`, limited to what std::int32_t holds (the difference of two
  /// edges may need 33 bits); zero or negative if empty.
  /// \return The width in logical pixels; zero or negative if empty.
  [[nodiscard]] constexpr std::int32_t width() const;
  /// `y1 - y0`, limited as width(); zero or negative if empty.
  /// \return The height in logical pixels; zero or negative if empty.
  [[nodiscard]] constexpr std::int32_t height() const;
  /// Covers no pixel: `!(x0 < x1 && y0 < y1)`.
  /// \return Whether it covers no pixel.
  [[nodiscard]] constexpr bool is_empty() const;
  /// The same rectangle in float coordinates.
  /// \return The same edges as a Rect.
  [[nodiscard]] constexpr Rect to_rect() const;

  /// `x0 <= x < x1` and `y0 <= y < y1` (NewGUI: as Rect's and Region's; API
  /// consistency finding 81).
  /// \param x The pixel's column.
  /// \param y The pixel's row.
  /// \return Whether the pixel lies inside; those on the right or bottom edge
  /// do not.
  [[nodiscard]] constexpr bool contains(std::int32_t x, std::int32_t y) const;
  /// \a other is empty or lies completely inside.
  /// \param other The rectangle to test.
  /// \return true if \a other is empty or lies completely inside, false
  /// otherwise.
  [[nodiscard]] constexpr bool contains(const IntRect& other) const;
  /// Both share at least one pixel; touching edges do not.
  /// \param other The rectangle to test.
  /// \return Whether both share at least one pixel; false if either is empty.
  [[nodiscard]] constexpr bool intersects(const IntRect& other) const;
  /// The intersection; empty if the two do not intersect.
  /// \param other The rectangle to intersect with.
  /// \return The intersection; an empty rectangle if they do not intersect.
  constexpr IntRect operator&(const IntRect& other) const;
  /// The smallest rectangle containing both; an empty operand is ignored.
  /// \param other The rectangle to unite with.
  /// \return The bounding rectangle of both; the other operand if one is empty.
  constexpr IntRect operator|(const IntRect& other) const;
};

inline IntRect IntRect::rounded_from(const Rect& rect) {
  if (std::isnan(rect.x0) || std::isnan(rect.y0) || std::isnan(rect.x1) ||
      std::isnan(rect.y1)) {
    return {.x0 = 0, .y0 = 0, .x1 = 0, .y1 = 0};
  }

  // In double: from 2^23 on a float has no halves, so the sum v + 0.5 would
  // be rounded to an even float before floor() sees it and move an odd
  // whole edge by one. A double holds the sum of every float within the
  // limit exactly.
  static constexpr auto limit = static_cast<double>(1 << 30);
  const auto round = [](float value) {
    return static_cast<std::int32_t>(std::clamp(
        std::floor(static_cast<double>(value) + 0.5), -limit, limit));
  };
  return {.x0 = round(rect.x0),
          .y0 = round(rect.y0),
          .x1 = round(rect.x1),
          .y1 = round(rect.y1)};
}

namespace details {

// \a last - \a first, limited to what std::int32_t holds.
constexpr std::int32_t limited_difference(std::int32_t last,
                                          std::int32_t first) {
  const std::int64_t difference = std::int64_t{last} - first;
  // (min)() and (max)(): <windows.h> defines macros of these names (ADR-129)
  return static_cast<std::int32_t>(std::clamp<std::int64_t>(
      difference, (std::numeric_limits<std::int32_t>::min)(),
      (std::numeric_limits<std::int32_t>::max)()));
}

}  // namespace details

constexpr std::int32_t IntRect::width() const {
  return details::limited_difference(x1, x0);
}

constexpr std::int32_t IntRect::height() const {
  return details::limited_difference(y1, y0);
}

constexpr bool IntRect::is_empty() const { return !(x0 < x1 && y0 < y1); }

constexpr Rect IntRect::to_rect() const {
  return {static_cast<float>(x0), static_cast<float>(y0),
          static_cast<float>(x1), static_cast<float>(y1)};
}

constexpr bool IntRect::contains(std::int32_t x, std::int32_t y) const {
  return x >= x0 && x < x1 && y >= y0 && y < y1;
}

constexpr bool IntRect::contains(const IntRect& other) const {
  if (other.is_empty()) {
    return true;
  }

  return other.x0 >= x0 && other.x1 <= x1 && other.y0 >= y0 && other.y1 <= y1;
}

constexpr bool IntRect::intersects(const IntRect& other) const {
  return !(*this & other).is_empty();
}

constexpr IntRect IntRect::operator&(const IntRect& other) const {
  return {.x0 = (std::max)(x0, other.x0),
          .y0 = (std::max)(y0, other.y0),
          .x1 = (std::min)(x1, other.x1),
          .y1 = (std::min)(y1, other.y1)};
}

constexpr IntRect IntRect::operator|(const IntRect& other) const {
  if (other.is_empty()) {
    return *this;
  }
  if (is_empty()) {
    return other;
  }

  return {.x0 = (std::min)(x0, other.x0),
          .y0 = (std::min)(y0, other.y0),
          .x1 = (std::max)(x1, other.x1),
          .y1 = (std::max)(y1, other.y1)};
}

}  // namespace ngui::gfx
