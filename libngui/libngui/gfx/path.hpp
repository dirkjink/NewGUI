/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Path: lines and curves that a Canvas fills or strokes.

#include <libngui/export.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace ngui::gfx {

/// A step of a Path. The values are part of the DisplayList format and never
/// change.
enum class PathVerb : std::uint8_t {
  move = 0,   ///< Starts a contour at one point.
  line = 1,   ///< A straight line to one point.
  cubic = 2,  ///< A cubic Bézier curve: two control points, then the end.
  close = 3   ///< Closes the contour with a line to its start; no point.
};

/// Which areas a filled path covers. The values are part of the DisplayList
/// format and never change.
enum class FillRule : std::uint8_t {
  non_zero = 0,  ///< Where the winding number is not zero (Haiku's default).
  even_odd = 1   ///< Where an odd number of edges is crossed.
};

/// A figure of straight lines and cubic Bézier curves, in contours (extended
/// profile, specification 16): what Canvas::fill_path() and
/// Canvas::stroke_path() draw, and what Shape and Polygon turn into.
///
/// A line_to() or cubic_to() without a contour starts one where the last one
/// started (at 0, 0 for the first), as in Skia; a move_to() after a move_to()
/// replaces it. Not thread-safe.
class LIBNGUI_EXPORT Path {
 public:
  /// A contour as straight lines, from flatten().
  struct Polyline {
    std::vector<Point> points;  ///< The points; the first is the start.
    bool closed;                ///< close() ended it.
  };

  /// Starts a contour at \a point.
  /// \param point The start of the new contour; a move_to() right after another
  /// replaces that one's point.
  void move_to(Point point);
  /// A line to \a point.
  /// \param point The end of the line; it starts at the current point, or at
  /// the start of the last contour if none is open.
  void line_to(Point point);
  /// A cubic Bézier curve to \a end.
  /// \param control1 The first control point, which the curve leaves toward.
  /// \param control2 The second control point, which the curve arrives from.
  /// \param end The end of the curve.
  void cubic_to(Point control1, Point control2, Point end);
  /// Closes the contour; nothing without one or when it is closed already.
  void close();
  /// Removes everything, keeps the fill rule.
  void clear();

  /// How it is filled; non_zero by default.
  /// \param rule Which areas fill_path() covers; kept by clear().
  void set_fill_rule(FillRule rule);
  /// How it is filled (NewGUI: rule() before, the pair of set_fill_rule();
  /// API consistency finding 80).
  /// \return The fill rule; FillRule::non_zero unless set_fill_rule() changed
  /// it.
  [[nodiscard]] FillRule fill_rule() const;

  /// Nothing was added.
  /// \return true if the path has no steps, as after construction or clear().
  [[nodiscard]] bool is_empty() const;
  /// No point is NaN or infinite.
  /// \return true if every point is finite; true for an empty path.
  [[nodiscard]] bool is_finite() const;
  /// The steps, in order.
  /// \return The steps in the order they were added; valid until the path
  /// changes or is destroyed.
  [[nodiscard]] std::span<const PathVerb> verbs() const;
  /// The points of the steps: one for Move and Line, three for Cubic, none for
  /// Close.
  /// \return The points of all steps in order; valid until the path changes or
  /// is destroyed.
  [[nodiscard]] std::span<const Point> points() const;
  /// The smallest rectangle around all points, control points included; empty
  /// for an empty path.
  /// \return The rectangle from the smallest to the largest coordinates of all
  /// points; {0, 0, 0, 0} for an empty path.
  /// These are geometric bounds, the extremes of the points: a line or a single
  /// point has an empty Rect (is_empty()), which Rect::operator| leaves out,
  /// and the largest point lies on the edge, not inside (contains() is false).
  /// Outset them by the stroke before joining them with other areas.
  [[nodiscard]] Rect bounds() const;

  /// Moves all points (NewGUI: translate() before, named as Rect's and
  /// Region's; API consistency finding 80).
  /// \param dx Added to the x of every point.
  /// \param dy Added to the y of every point.
  void offset_by(float dx, float dy);
  /// The contours as straight lines, the curves within \a tolerance of their
  /// exact shape (at most 1024 lines per curve): the fallback for a backend
  /// without Caps::bezier_paths. A contour of a single point is dropped.
  /// \param tolerance How far the lines may deviate from the curves, in the
  /// path's units; not positive (or NaN) means 0.25.
  /// \return One Polyline per contour of at least two points, in order; empty
  /// for an empty path.
  [[nodiscard]] std::vector<Polyline> flatten(float tolerance) const;

  /// Same steps, points and fill rule.
  /// \param other The path to compare with.
  /// \return true if both have the same steps, the same points and the same
  /// fill rule.
  bool operator==(const Path& other) const = default;

  /// The verbs are known, start with Move (if any) and need exactly
  /// \a point_count points.
  /// \param verbs The steps to check, e.g. read from a DisplayList.
  /// \param point_count The number of points that come with \a verbs.
  /// \return true if every verb is known, the first (if any) is PathVerb::move
  /// and the verbs need exactly \a point_count points; false otherwise.
  [[nodiscard]] static bool is_valid_sequence(std::span<const PathVerb> verbs,
                                              std::size_t point_count);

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
