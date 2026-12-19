/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief RRect: a rectangle with rounded corners, and its Radii.

#include <libngui/export.hpp>
#include <libngui/gfx/rect.hpp>

namespace ngui::gfx {

/// The corner radii of a rounded rectangle, one per corner, in logical pixels.
/// A corner is a quarter circle with this radius (specification 6.1).
struct LIBNGUI_EXPORT Radii {
  float tl;  ///< Top left.
  float tr;  ///< Top right.
  float br;  ///< Bottom right.
  float bl;  ///< Bottom left.

  /// The same \a radius at all four corners.
  /// \param radius The radius of every corner, in logical pixels.
  /// \return Radii with \a radius at all four corners.
  [[nodiscard]] static constexpr Radii uniform(float radius);

  /// Exact comparison of all four radii.
  /// \param other The radii to compare with.
  /// \return Whether all four radii are exactly equal.
  constexpr bool operator==(const Radii& other) const = default;
};

/// A rectangle with rounded corners (specification 5).
///
/// The radii as given may not fit the rectangle; normalized() returns the radii
/// that are actually drawn. Every drawing operation normalizes.
///
/// An aggregate and trivially copyable, as the DisplayList requires:
/// `RRect{rect, radii}`.
struct LIBNGUI_EXPORT RRect {
  Rect rect;    ///< The rectangle, half-open.
  Radii radii;  ///< The requested corner radii.

  /// Exact comparison of rectangle and radii.
  /// \param other The rounded rectangle to compare with.
  /// \return Whether the rectangles and all four radii are exactly equal.
  constexpr bool operator==(const RRect& other) const = default;

  /// The radii made to fit, in this order: a negative, NaN or infinite radius
  /// becomes 0 (as in Skia), an empty rectangle has no radii; if two adjacent
  /// radii add up to more than their edge, all radii shrink by the same factor
  /// (as in CSS and Skia); finally every radius is limited to `min(width,
  /// height) / 2`.
  /// \return The same rectangle with the radii that are drawn.
  [[nodiscard]] RRect normalized() const;
};

constexpr Radii Radii::uniform(float radius) {
  return {.tl = radius, .tr = radius, .br = radius, .bl = radius};
}

}  // namespace ngui::gfx
