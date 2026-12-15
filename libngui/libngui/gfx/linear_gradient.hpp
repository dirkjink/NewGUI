/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief LinearGradient: a color gradient along a line, and its stops.

#include <array>
#include <cstdint>
#include <expected>
#include <span>

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>

namespace ngui::gfx {

/// One stop of a LinearGradient (specification 8).
struct GradientStop {
  float offset;  ///< Position in `[0, 1]` along the gradient.
  Color color;   ///< Color at this position.

  /// Same offset and color.
  constexpr bool operator==(const GradientStop& other) const = default;
};

/// The offset of a Haiku gradient stop, given in `[0, 255]`, as an offset in
/// `[0, 1]` (specification 8). The stops seen in Haiku's looks are 0 and
/// 255, and 0, 132, 136, 255 for the glossy look.
constexpr float haiku_gradient_offset(std::uint8_t offset) {
  return static_cast<float>(offset) / 255.0F;
}

/// A linear gradient with 2 to 4 stops, the only gradient of the core profile
/// (specification 8). Replaces Haiku's BGradientLinear.
///
/// The color at a point `q` follows from `t = clamp(dot(q - p0, p1 - p0) /
/// |p1 - p0|², 0, 1)` and piecewise linear interpolation between the stops,
/// **not** premultiplied, in sRGB-encoded space. Before the first stop the
/// color is the first stop's, after the last stop the last stop's; two stops
/// at the same offset make a hard edge, and exactly at the edge the later
/// stop's color applies (as in CSS). If `p0 == p1`, the color is the last
/// stop's.
///
/// create() checks the stops. The aggregate itself accepts anything, so that
/// the DisplayList can hold it as plain data; is_valid() tells.
struct LIBNGUI_EXPORT LinearGradient {
  Point p0;  ///< Start, in Canvas coordinates before translation.
  Point p1;  ///< End, in Canvas coordinates before translation.
  /// The stops; only the first #count are used.
  std::array<GradientStop, 4> stops;
  std::uint8_t count;  ///< Number of stops, 2 to 4.

  /// The gradient from \a p0 to \a p1 with \a stops;
  /// ErrorCode::invalid_argument unless is_valid() would hold.
  static std::expected<LinearGradient, Error> create(
      Point p0, Point p1, std::span<const GradientStop> stops);

  /// Same points and the same used stops.
  bool operator==(const LinearGradient& other) const;

  /// The used stops.
  [[nodiscard]] std::span<const GradientStop> used_stops() const;
  /// 2 to 4 stops with finite, ascending offsets in
  /// `[0, 1]` and valid colors, and finite points.
  [[nodiscard]] bool is_valid() const;
  /// The color at \a point, see above. Requires is_valid().
  [[nodiscard]] Color color_at(Point point) const;
};

}  // namespace ngui::gfx
