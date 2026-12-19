/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Paint: how a Canvas operation fills or strokes.

#include <libngui/export.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/linear_gradient.hpp>

#include <cmath>
#include <cstdint>
#include <optional>

namespace ngui::gfx {

/// How a Canvas operation fills or strokes (specification 8). Replaces the
/// drawing state of Haiku's BView (high color, pen size, line mode), which the
/// Canvas has no equivalent for: every operation gets its Paint.
///
/// An aggregate and trivially copyable, as the DisplayList requires:
/// `Paint{.color = red, .stroke_width = 2}`.
struct LIBNGUI_EXPORT Paint {
  /// The end of an open stroke.
  enum class Cap : std::uint8_t {
    butt,   ///< Ends exactly at the end point.
    round,  ///< A half circle beyond the end point.
    square  ///< Half the stroke width beyond the end point (rule A3).
  };

  /// The corner between two segments of a stroke.
  enum class Join : std::uint8_t {
    miter,  ///< A sharp corner.
    round,  ///< A rounded corner.
    bevel   ///< A cut-off corner.
  };

  /// Solid color; ignored if #gradient is set.
  Color color = {0, 0, 0, 1};
  /// If set, used instead of #color; ignored by Canvas::draw_glyph_run().
  /// (Canvas::draw_lines() and draw_image() take no Paint: lines carry their
  /// colors, an image its pixels.)
  std::optional<LinearGradient> gradient = std::nullopt;
  /// Width of strokes in logical pixels.
  float stroke_width = 1.0F;
  /// Ends of open strokes.
  Cap cap = Cap::butt;
  /// Corners of strokes.
  Join join = Join::miter;
  /// Antialiasing of non-axis-parallel geometry (rule A2); axis-parallel
  /// primitives are never antialiased (A1).
  bool antialias = true;

  /// All fields equal.
  /// \param other The paint to compare with.
  /// \return true if every field of \a other equals this paint's.
  bool operator==(const Paint& other) const = default;

  /// The color and the gradient (if set) are valid, the stroke width is
  /// finite and not negative (specification 6.2), and #cap and #join are
  /// enumerators (a cast can make other values).
  /// \return Whether the paint can be drawn with.
  [[nodiscard]] bool is_valid() const;
};

inline bool Paint::is_valid() const {
  return color.is_valid() && (!gradient.has_value() || gradient->is_valid()) &&
         std::isfinite(stroke_width) && stroke_width >= 0.0F &&
         cap <= Cap::square && join <= Join::bevel;
}

}  // namespace ngui::gfx
