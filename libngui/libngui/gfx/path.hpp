/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include <libngui/export.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>

namespace ngui::gfx {

/*! A step of a Path. The values are part of the DisplayList format and never
    change. */
enum class PathVerb : std::uint8_t {
  move = 0,  /*!< Starts a contour at one point. */
  line = 1,  /*!< A straight line to one point. */
  cubic = 2, /*!< A cubic Bézier curve: two control points, then the end. */
  close = 3  /*!< Closes the contour with a line to its start; no point. */
};

/*! Which areas a filled path covers. The values are part of the DisplayList
    format and never change. */
enum class FillRule : std::uint8_t {
  non_zero = 0, /*!< Where the winding number is not zero (Haiku's default). */
  even_odd = 1  /*!< Where an odd number of edges is crossed. */
};

/*! A figure of straight lines and cubic Bézier curves, in contours
    (extended profile, specification 16): what Canvas::fill_path() and
    Canvas::stroke_path() draw, and what Shape and Polygon turn into.

    A line_to() or cubic_to() without a contour starts one where the last one
    started (at 0, 0 for the first), as in Skia; a move_to() after a move_to()
    replaces it. Not thread-safe.
*/
class LIBNGUI_EXPORT Path {
 public:
  /*! A contour as straight lines, from flatten(). */
  struct Polyline {
    std::vector<Point> points; /*!< The points; the first is the start. */
    bool closed;               /*!< close() ended it. */
  };

  void move_to(Point point);
  /*!< Starts a contour at \a point. */
  void line_to(Point point);
  /*!< A line to \a point. */
  void cubic_to(Point control1, Point control2, Point end);
  /*!< A cubic Bézier curve to \a end. */
  void close();
  /*!< Closes the contour; nothing without one or when
       it is closed already. */
  void clear();
  /*!< Removes everything, keeps the fill rule. */

  void set_fill_rule(FillRule rule);
  /*!< How it is filled; non_zero by default. */
  FillRule rule() const;
  /*!< How it is filled. */

  bool is_empty() const;
  /*!< Nothing was added. */
  bool is_finite() const;
  /*!< No point is NaN or infinite. */
  std::span<const PathVerb> verbs() const;
  /*!< The steps, in order. */
  std::span<const Point> points() const;
  /*!< The points of the steps: one for Move and Line,
       three for Cubic, none for Close. */
  Rect bounds() const;
  /*!< The smallest rectangle around all points, control
       points included; empty for an empty path. */

  void translate(float dx, float dy);
  /*!< Moves all points. */
  std::vector<Polyline> flatten(float tolerance) const;
  /*!< The contours as straight lines, the curves within
       \a tolerance of their exact shape (at most 1024
       lines per curve): the fallback for a backend without
       Caps::bezier_paths. A contour of a single point is
       dropped. */

  bool operator==(const Path& other) const = default;
  /*!< Same steps, points and fill rule. */

  static bool is_valid_sequence(std::span<const PathVerb> verbs,
                                std::size_t point_count);
  /*!< The verbs are known, start with Move (if any) and
       need exactly \a point_count points. */

 private:
  void ensure_contour();

  std::vector<PathVerb> verbs_;
  std::vector<Point> points_;
  FillRule rule_ = FillRule::non_zero;
  Point contour_start_ = {0, 0};
  bool open_ = false;
  // a contour is open (Move, not yet closed)
};

}  // namespace ngui::gfx
