/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cmath>
#include <cstdint>
#include <optional>

#include <libngui/export.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/linear_gradient.hpp>

namespace ngui::gfx {

/*! How a Canvas operation fills or strokes (specification 8). Replaces the
    drawing state of Haiku's BView (high color, pen size, line mode), which
    the Canvas has no equivalent for: every operation gets its Paint.

    An aggregate and trivially copyable, as the DisplayList requires:
    `Paint{.color = red, .strokeWidth = 2}`.
*/
struct LIBNGUI_EXPORT Paint {
  /*! The end of an open stroke. */
  enum class Cap : std::uint8_t {
    butt,  /*!< Ends exactly at the end point. */
    round, /*!< A half circle beyond the end point. */
    square /*!< Half the stroke width beyond the end point (rule A3). */
  };

  /*! The corner between two segments of a stroke. */
  enum class Join : std::uint8_t {
    miter, /*!< A sharp corner. */
    round, /*!< A rounded corner. */
    bevel  /*!< A cut-off corner. */
  };

  Color color = {0, 0, 0, 1};
  /*!< Solid color; ignored if #gradient is set. */
  std::optional<LinearGradient> gradient = std::nullopt;
  /*!< If set, used instead of #color; ignored by
       draw_lines, draw_image and draw_glyph_run. */
  float stroke_width = 1.0f;
  /*!< Width of strokes in logical pixels. */
  Cap cap = Cap::butt;
  /*!< Ends of open strokes. */
  Join join = Join::miter;
  /*!< Corners of strokes. */
  bool antialias = true;
  /*!< Antialiasing of non-axis-parallel geometry (rule A2);
       axis-parallel primitives are never antialiased (A1). */

  bool operator==(const Paint& other) const = default;
  /*!< All fields equal. */

  bool is_valid() const;
  /*!< The color and the gradient (if set) are valid, and the
       stroke width is finite and not negative
       (specification 6.2). */
};

inline bool Paint::is_valid() const {
  return color.is_valid() && (!gradient.has_value() || gradient->is_valid()) &&
         std::isfinite(stroke_width) && stroke_width >= 0.0f;
}

}  // namespace ngui::gfx
