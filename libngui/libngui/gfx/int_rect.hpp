/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief IntRect: a half-open rectangle in whole logical pixels.

#include <algorithm>
#include <cmath>
#include <cstdint>

#include <libngui/export.hpp>
#include <libngui/gfx/rect.hpp>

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
  /// clamped to ±2^30 so that widths do not overflow; a rectangle with a NaN
  /// edge gives the empty `IntRect{0, 0, 0, 0}`.
  /// \param rect The rectangle to round, in logical pixels.
  /// \return The rounded rectangle; `IntRect{0, 0, 0, 0}` if an edge of \a rect
  /// is NaN.
  static IntRect rounded_from(const Rect& rect);

  /// Exact comparison of all four edges.
  /// \param other The rectangle to compare with.
  /// \return Whether all four edges are equal.
  constexpr bool operator==(const IntRect& other) const = default;

  /// `x1 - x0`; zero or negative if empty.
  /// \return The width in logical pixels; zero or negative if empty.
  [[nodiscard]] constexpr std::int32_t width() const;
  /// `y1 - y0`; zero or negative if empty.
  /// \return The height in logical pixels; zero or negative if empty.
  [[nodiscard]] constexpr std::int32_t height() const;
  /// Covers no pixel: `!(x0 < x1 && y0 < y1)`.
  /// \return Whether it covers no pixel.
  [[nodiscard]] constexpr bool is_empty() const;
  /// The same rectangle in float coordinates.
  /// \return The same edges as a Rect.
  [[nodiscard]] constexpr Rect to_rect() const;
};

inline IntRect IntRect::rounded_from(const Rect& rect) {
  if (std::isnan(rect.x0) || std::isnan(rect.y0) || std::isnan(rect.x1) ||
      std::isnan(rect.y1)) {
    return {.x0 = 0, .y0 = 0, .x1 = 0, .y1 = 0};
  }

  static constexpr auto limit = static_cast<float>(1 << 30);
  const auto round = [](float value) {
    return static_cast<std::int32_t>(
        std::clamp(std::floor(value + 0.5F), -limit, limit));
  };
  return {.x0 = round(rect.x0),
          .y0 = round(rect.y0),
          .x1 = round(rect.x1),
          .y1 = round(rect.y1)};
}

constexpr std::int32_t IntRect::width() const { return x1 - x0; }

constexpr std::int32_t IntRect::height() const { return y1 - y0; }

constexpr bool IntRect::is_empty() const { return !(x0 < x1 && y0 < y1); }

constexpr Rect IntRect::to_rect() const {
  return {static_cast<float>(x0), static_cast<float>(y0),
          static_cast<float>(x1), static_cast<float>(y1)};
}

}  // namespace ngui::gfx
