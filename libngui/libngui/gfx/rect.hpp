/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Rect: a half-open rectangle in logical pixels.

#include <algorithm>
#include <cmath>

#include <libngui/export.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/size.hpp>

namespace ngui::gfx {

/// An axis-parallel rectangle in logical pixels, **half-open**: it covers
/// `[x0, x1) × [y0, y1)` (specification 4.1). A rectangle with `x1 <= x0` or
/// `y1 <= y0` is empty, and so is one with a NaN edge.
///
/// Replaces Haiku's BRect, which is inclusive: `BRect(0, 0, 9, 9)` covers 10 ×
/// 10 pixels and corresponds to `Rect{0, 0, 10, 10}`. The conversion happens in
/// the internal compatibility layer only (specification 17.1).
///
/// The set operations treat a rectangle as the set of points it covers:
/// rectangles that only touch do not intersect, an empty rectangle is contained
/// in every rectangle, and the union ignores empty operands.
///
/// Trivial and trivially copyable, as the DisplayList requires
/// (specification 5): `Rect{x0, y0, x1, y1}`.
struct LIBNGUI_EXPORT Rect {
  float x0;  ///< Left edge, inclusive.
  float y0;  ///< Top edge, inclusive.
  float x1;  ///< Right edge, exclusive.
  float y1;  ///< Bottom edge, exclusive.

  /// Uninitialized, as a float is; `Rect{}` is the empty rectangle at
  /// `(0, 0)`.
  constexpr Rect() = default;
  /// The rectangle with the edges \a x0, \a y0 (inclusive) and \a x1,
  /// \a y1 (exclusive).
  constexpr Rect(float x0, float y0, float x1, float y1)
      : x0(x0), y0(y0), x1(x1), y1(y1) {}

  /// The rectangle at \a origin with the extent \a size.
  static constexpr Rect from_size(Point origin, gfx::Size size);

  /// Exact comparison of all four edges.
  constexpr bool operator==(const Rect& other) const = default;

  /// `x1 - x0`; zero or negative if empty.
  [[nodiscard]] constexpr float width() const;
  /// `y1 - y0`; zero or negative if empty.
  [[nodiscard]] constexpr float height() const;
  /// Width and height.
  [[nodiscard]] constexpr gfx::Size size() const;
  /// The inclusive corner `(x0, y0)`.
  [[nodiscard]] constexpr Point left_top() const;
  /// Covers no point: `!(x0 < x1 && y0 < y1)`.
  [[nodiscard]] constexpr bool is_empty() const;
  /// No edge is NaN or infinite.
  [[nodiscard]] bool is_finite() const;

  /// `x0 <= x < x1` and `y0 <= y < y1`.
  [[nodiscard]] constexpr bool contains(Point point) const;
  /// \a other is empty or lies completely inside.
  [[nodiscard]] constexpr bool contains(const Rect& other) const;
  /// Both share at least one point; touching edges do not.
  [[nodiscard]] constexpr bool intersects(const Rect& other) const;

  /// The intersection; empty if the two do not intersect.
  constexpr Rect operator&(const Rect& other) const;
  /// The smallest rectangle containing both; an empty operand is ignored.
  constexpr Rect operator|(const Rect& other) const;

  /// Moves the rectangle by `(dx, dy)`.
  constexpr void offset_by(float dx, float dy);
  /// Moves the rectangle by \a delta.
  constexpr void offset_by(Point delta);
  /// Moves the rectangle so that left_top() is \a origin.
  constexpr void offset_to(Point origin);
  /// Moves the left and right edges inwards by \a dx, top and bottom by \a dy.
  constexpr void inset_by(float dx, float dy);

  /// A copy moved by `(dx, dy)`.
  [[nodiscard]] constexpr Rect offset_by_copy(float dx, float dy) const;
  /// A copy moved by \a delta.
  [[nodiscard]] constexpr Rect offset_by_copy(Point delta) const;
  /// A copy moved so that left_top() is \a origin.
  [[nodiscard]] constexpr Rect offset_to_copy(Point origin) const;
  /// A copy inset by `(dx, dy)`, see inset_by().
  [[nodiscard]] constexpr Rect inset_by_copy(float dx, float dy) const;

  /// Every edge rounded to the nearest whole number,
  /// `floor(v + 0.5)` (specification 4.4 and 7).
  [[nodiscard]] Rect rounded() const;
};

constexpr Rect Rect::from_size(Point origin, gfx::Size size) {
  return {origin.x, origin.y, origin.x + size.w, origin.y + size.h};
}

constexpr float Rect::width() const { return x1 - x0; }

constexpr float Rect::height() const { return y1 - y0; }

constexpr gfx::Size Rect::size() const { return {width(), height()}; }

constexpr Point Rect::left_top() const { return {x0, y0}; }

constexpr bool Rect::is_empty() const { return !(x0 < x1 && y0 < y1); }

inline bool Rect::is_finite() const {
  return std::isfinite(x0) && std::isfinite(y0) && std::isfinite(x1) &&
         std::isfinite(y1);
}

constexpr bool Rect::contains(Point point) const {
  return point.x >= x0 && point.x < x1 && point.y >= y0 && point.y < y1;
}

constexpr bool Rect::contains(const Rect& other) const {
  if (other.is_empty()) {
    return true;
  }

  return other.x0 >= x0 && other.x1 <= x1 && other.y0 >= y0 && other.y1 <= y1;
}

constexpr bool Rect::intersects(const Rect& other) const {
  return !(*this & other).is_empty();
}

constexpr Rect Rect::operator&(const Rect& other) const {
  return {(std::max)(x0, other.x0), (std::max)(y0, other.y0),
          (std::min)(x1, other.x1), (std::min)(y1, other.y1)};
}

constexpr Rect Rect::operator|(const Rect& other) const {
  if (other.is_empty()) {
    return *this;
  }
  if (is_empty()) {
    return other;
  }

  return {(std::min)(x0, other.x0), (std::min)(y0, other.y0),
          (std::max)(x1, other.x1), (std::max)(y1, other.y1)};
}

constexpr void Rect::offset_by(float dx, float dy) {
  x0 += dx;
  y0 += dy;
  x1 += dx;
  y1 += dy;
}

constexpr void Rect::offset_by(Point delta) { offset_by(delta.x, delta.y); }

constexpr void Rect::offset_to(Point origin) {
  offset_by(origin.x - x0, origin.y - y0);
}

constexpr void Rect::inset_by(float dx, float dy) {
  x0 += dx;
  y0 += dy;
  x1 -= dx;
  y1 -= dy;
}

constexpr Rect Rect::offset_by_copy(float dx, float dy) const {
  Rect copy = *this;
  copy.offset_by(dx, dy);
  return copy;
}

constexpr Rect Rect::offset_by_copy(Point delta) const {
  return offset_by_copy(delta.x, delta.y);
}

constexpr Rect Rect::offset_to_copy(Point origin) const {
  Rect copy = *this;
  copy.offset_to(origin);
  return copy;
}

constexpr Rect Rect::inset_by_copy(float dx, float dy) const {
  Rect copy = *this;
  copy.inset_by(dx, dy);
  return copy;
}

inline Rect Rect::rounded() const {
  return {std::floor(x0 + 0.5F), std::floor(y0 + 0.5F), std::floor(x1 + 0.5F),
          std::floor(y1 + 0.5F)};
}

}  // namespace ngui::gfx
