/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The rectangle of rule A3 that the backends fill for a horizontal or
// vertical line (specification, rule A3).

#include <libngui/gfx/line.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/rect.hpp>

#include <algorithm>
#include <optional>

namespace ngui::gfx::details {

// The rectangle that \a line of \a width covers with \a cap if it is
// horizontal or vertical and its cap is not round: the line widened by
// width/2 to both sides, a square cap extends it by width/2 along its length.
// std::nullopt for any other line, which is stroked.
inline std::optional<Rect> axis_line_rect(const Line& line, Paint::Cap cap,
                                          float width) {
  const bool horizontal = line.p0.y == line.p1.y;
  const bool vertical = line.p0.x == line.p1.x;
  if (!(horizontal || vertical) || cap == Paint::Cap::round) {
    return std::nullopt;
  }
  const float half = width / 2;
  const float extend = cap == Paint::Cap::square ? half : 0;
  const float x_min = std::min(line.p0.x, line.p1.x);
  const float x_max = std::max(line.p0.x, line.p1.x);
  const float y_min = std::min(line.p0.y, line.p1.y);
  const float y_max = std::max(line.p0.y, line.p1.y);
  // a point with a butt cap stands upright, as a vertical line
  return horizontal && !(vertical && cap == Paint::Cap::butt)
             ? Rect{x_min - extend, y_min - half, x_max + extend, y_max + half}
             : Rect{x_min - half, y_min - extend, x_max + half, y_max + extend};
}

}  // namespace ngui::gfx::details
