/*
 * Copyright 2001-2015, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include <libngui/export.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>

namespace ngui::gfx {

/*! A polygon (Haiku's BPolygon): points in order, drawn closed as to_path().

    Differences to Haiku: no PrintToStream(); frame() is the half-open
    rectangle around the points ({0, 0, 0, 0} for none); map_to() scales by
    half-open widths and leaves an axis of zero source size where it maps
    to (Haiku divided by zero); points() gives the points (Haiku: only
    BView could).
*/
class LIBNGUI_EXPORT Polygon {
 public:
  Polygon() = default;
  /*!< No points. */
  explicit Polygon(std::span<const gfx::Point> points);
  /*!< A polygon of \a points. */

  gfx::Rect frame() const;
  /*!< The smallest rectangle around the points. */
  void add_points(std::span<const gfx::Point> points);
  /*!< Appends \a points; nothing beyond 10 000 000
       points in all. */
  int32_t count_points() const;
  /*!< The number of points. */
  std::span<const gfx::Point> points() const;
  /*!< The points. */
  void map_to(gfx::Rect source, gfx::Rect destination);
  /*!< Scales and moves the points so that \a source
       becomes \a destination. */

  gfx::Path to_path(bool closed = true) const;
  /*!< NewGUI: the polygon as a gfx::Path, closed unless
       \a closed is false; empty with fewer than two
       points. */

  bool operator==(const Polygon& other) const = default;
  /*!< The same points. */

 private:
  std::vector<gfx::Point> points_;
};

}  // namespace ngui::gfx
