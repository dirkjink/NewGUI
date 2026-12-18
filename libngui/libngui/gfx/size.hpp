/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Size: a width and a height in logical pixels.

#include <libngui/export.hpp>

#include <cmath>

namespace ngui::gfx {

/// A width and a height in logical pixels.
///
/// Unlike Haiku's BSize, which stores the inclusive width (a one pixel wide
/// BRect has the width 0), Size is the extent of a half-open rectangle: one
/// pixel is `Size{1, 1}` (specification 4.1).
struct LIBNGUI_EXPORT Size {
  float w;  ///< Width.
  float h;  ///< Height.

  /// Uninitialized, as a float is; `Size{}` is `0 × 0`.
  constexpr Size() = default;
  /// The extent `w × h`.
  /// \param w The width, in logical pixels.
  /// \param h The height, in logical pixels.
  constexpr Size(float w, float h) : w(w), h(h) {}

  /// Exact comparison of both extents.
  /// \param other The size to compare with.
  /// \return true if both widths and both heights are equal; false if any
  /// differ or one is NaN.
  constexpr bool operator==(const Size& other) const = default;

  /// Not both extents are positive (NaN counts as empty).
  /// \return true unless both the width and the height are greater than 0.
  [[nodiscard]] constexpr bool is_empty() const;
  /// Neither extent is NaN or infinite.
  /// \return true if both the width and the height are finite numbers.
  [[nodiscard]] bool is_finite() const;
};

constexpr bool Size::is_empty() const { return !(w > 0 && h > 0); }

inline bool Size::is_finite() const {
  return std::isfinite(w) && std::isfinite(h);
}

}  // namespace ngui::gfx
