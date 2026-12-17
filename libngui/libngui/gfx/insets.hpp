/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Insets: distances from the four sides of a rectangle.

namespace ngui::gfx {

/// Distances from the four sides of a rectangle, in logical pixels: what the
/// looks measure (look::Insets) and what the layouts and TextView give back
/// (NewGUI: gfx, so that layouts need no look; API consistency finding 71).
struct Insets {
  float left;    ///< From the left side.
  float top;     ///< From the top side.
  float right;   ///< From the right side.
  float bottom;  ///< From the bottom side.

  /// All four equal.
  /// \param other The insets to compare with.
  /// \return true if all four distances are equal.
  constexpr bool operator==(const Insets& other) const = default;
  /// Side-wise sum.
  /// \param other The insets to add.
  /// \return The insets whose distances are the sums of those of both, side by
  /// side.
  constexpr Insets operator+(const Insets& other) const {
    return {.left = left + other.left,
            .top = top + other.top,
            .right = right + other.right,
            .bottom = bottom + other.bottom};
  }
};

}  // namespace ngui::gfx
