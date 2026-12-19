/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Rect: a half-open rectangle in logical pixels.

#include <libngui/export.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/size.hpp>

#include <algorithm>
#include <cmath>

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
  /// \param x0 The left edge, inclusive, in logical pixels.
  /// \param y0 The top edge, inclusive, in logical pixels.
  /// \param x1 The right edge, exclusive; at most \a x0 makes it empty.
  /// \param y1 The bottom edge, exclusive; at most \a y0 makes it empty.
  constexpr Rect(float x0, float y0, float x1, float y1)
      : x0(x0), y0(y0), x1(x1), y1(y1) {}

  /// The rectangle at \a origin with the extent \a size.
  /// \param origin The left top corner, inclusive.
  /// \param size The width and height; zero or negative gives an empty
  /// rectangle.
  /// \return `{origin.x, origin.y, origin.x + size.w, origin.y + size.h}`.
  [[nodiscard]] static constexpr Rect from_size(Point origin, gfx::Size size);

  /// Exact comparison of all four edges.
  /// \param other The rectangle to compare with.
  /// \return Whether all four edges are equal; two empty rectangles with
  /// different edges are not.
  constexpr bool operator==(const Rect& other) const = default;

  /// `x1 - x0`; zero or negative if empty.
  /// \return The width in logical pixels.
  [[nodiscard]] constexpr float width() const;
  /// `y1 - y0`; zero or negative if empty.
  /// \return The height in logical pixels.
  [[nodiscard]] constexpr float height() const;
  /// Width and height.
  /// \return width() and height(); negative if the rectangle is inverted.
  [[nodiscard]] constexpr gfx::Size size() const;
  /// The inclusive corner `(x0, y0)`.
  /// \return `(x0, y0)`.
  [[nodiscard]] constexpr Point left_top() const;
  /// Covers no point: `!(x0 < x1 && y0 < y1)`.
  /// \return true if it covers no point, also with a NaN edge.
  [[nodiscard]] constexpr bool is_empty() const;
  /// No edge is NaN or infinite.
  /// \return true if all four edges are finite, false otherwise.
  [[nodiscard]] bool is_finite() const;

  /// `x0 <= x < x1` and `y0 <= y < y1`.
  /// \param point The point to test, in the rectangle's coordinates.
  /// \return Whether the point lies inside; points on the right or bottom edge
  /// do not.
  [[nodiscard]] constexpr bool contains(Point point) const;
  /// \a other is empty or lies completely inside.
  /// \param other The rectangle to test.
  /// \return true if \a other is empty or lies completely inside, false
  /// otherwise.
  [[nodiscard]] constexpr bool contains(const Rect& other) const;
  /// Both share at least one point; touching edges do not.
  /// \param other The rectangle to test.
  /// \return Whether both share at least one point; false if either is empty.
  [[nodiscard]] constexpr bool intersects(const Rect& other) const;

  /// The intersection; empty if the two do not intersect.
  /// \param other The rectangle to intersect with.
  /// \return The intersection; an empty rectangle if they do not intersect.
  constexpr Rect operator&(const Rect& other) const;
  /// The smallest rectangle containing both; an empty operand is ignored.
  /// \param other The rectangle to unite with.
  /// \return The bounding rectangle of both; the other operand if one is empty.
  constexpr Rect operator|(const Rect& other) const;

  /// Moves the rectangle by `(dx, dy)`.
  /// \param dx The horizontal distance, positive to the right.
  /// \param dy The vertical distance, positive downwards.
  constexpr void offset_by(float dx, float dy);
  /// Moves the rectangle by \a delta.
  /// \param delta The distance, positive to the right and downwards.
  constexpr void offset_by(Point delta);
  /// Moves the rectangle so that left_top() is \a origin.
  /// \param origin The new left top corner; the size stays.
  constexpr void offset_to(Point origin);
  /// Moves the left and right edges inwards by \a dx, top and bottom by \a dy.
  /// \param dx The distance for the left and right edges; negative moves them
  /// outwards.
  /// \param dy The distance for the top and bottom edges; negative moves them
  /// outwards.
  constexpr void inset_by(float dx, float dy);

  /// A copy moved by `(dx, dy)`.
  /// \param dx The horizontal distance, positive to the right.
  /// \param dy The vertical distance, positive downwards.
  /// \return The moved copy; this rectangle stays.
  [[nodiscard]] constexpr Rect offset_by_copy(float dx, float dy) const;
  /// A copy moved by \a delta.
  /// \param delta The distance, positive to the right and downwards.
  /// \return The moved copy; this rectangle stays.
  [[nodiscard]] constexpr Rect offset_by_copy(Point delta) const;
  /// A copy moved so that left_top() is \a origin.
  /// \param origin The left top corner of the copy; the size stays.
  /// \return The moved copy; this rectangle stays.
  [[nodiscard]] constexpr Rect offset_to_copy(Point origin) const;
  /// A copy inset by `(dx, dy)`, see inset_by().
  /// \param dx The distance for the left and right edges; negative moves them
  /// outwards.
  /// \param dy The distance for the top and bottom edges; negative moves them
  /// outwards.
  /// \return The inset copy; this rectangle stays.
  [[nodiscard]] constexpr Rect inset_by_copy(float dx, float dy) const;

  /// Every edge rounded to the nearest whole number,
  /// `floor(v + 0.5)` (specification 4.4 and 7).
  /// \return The rounded copy; this rectangle stays.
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
