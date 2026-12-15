/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Point: a point in logical pixels.

#include <cmath>

#include <libngui/export.hpp>

namespace ngui::gfx {

/// A point in logical pixels. The origin is the top left corner, the y axis
/// points down (specification 4.1). Replaces Haiku's BPoint.
///
/// Trivial and trivially copyable, as the DisplayList requires
/// (specification 5): `Point{x, y}`.
struct LIBNGUI_EXPORT Point {
  float x;  ///< Horizontal coordinate.
  float y;  ///< Vertical coordinate.

  /// Uninitialized, as a float is; `Point{}` is `(0, 0)`.
  constexpr Point() = default;
  /// The point `(x, y)`.
  constexpr Point(float x, float y) : x(x), y(y) {}

  /// Exact comparison of both coordinates.
  constexpr bool operator==(const Point& other) const = default;

  /// Component-wise sum.
  constexpr Point operator+(const Point& other) const;
  /// Component-wise difference.
  constexpr Point operator-(const Point& other) const;
  /// Both coordinates negated.
  constexpr Point operator-() const;
  /// Adds \a other component-wise.
  constexpr Point& operator+=(const Point& other);
  /// Subtracts \a other component-wise.
  constexpr Point& operator-=(const Point& other);

  /// Neither coordinate is NaN or infinite.
  [[nodiscard]] bool is_finite() const;
};

constexpr Point Point::operator+(const Point& other) const {
  return {x + other.x, y + other.y};
}

constexpr Point Point::operator-(const Point& other) const {
  return {x - other.x, y - other.y};
}

constexpr Point Point::operator-() const { return {-x, -y}; }

constexpr Point& Point::operator+=(const Point& other) {
  x += other.x;
  y += other.y;
  return *this;
}

constexpr Point& Point::operator-=(const Point& other) {
  x -= other.x;
  y -= other.y;
  return *this;
}

inline bool Point::is_finite() const {
  return std::isfinite(x) && std::isfinite(y);
}

}  // namespace ngui::gfx
