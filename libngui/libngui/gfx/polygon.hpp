/*
 * Copyright 2001-2015, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Polygon: points in order, drawn closed.

#include <cstdint>
#include <span>
#include <vector>

#include <libngui/export.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>

namespace ngui::gfx {

/// A polygon (Haiku's BPolygon): points in order, drawn closed as to_path().
///
/// Differences to Haiku: no PrintToStream(); frame() is the half-open rectangle
/// around the points ({0, 0, 0, 0} for none); map_to() scales by half-open
/// widths and leaves an axis of zero source size where it maps to (Haiku
/// divided by zero); points() gives the points (Haiku: only BView could).
class LIBNGUI_EXPORT Polygon {
 public:
  /// No points.
  Polygon() = default;
  /// A polygon of \a points.
  /// \param points The corners in order; copied. More than 10 000 000 points
  /// give an empty polygon.
  explicit Polygon(std::span<const gfx::Point> points);

  /// The smallest rectangle around the points (NewGUI: frame() before, named
  /// as Path's and Shape's; API consistency finding 80).
  /// \return The half-open rectangle from the smallest to the largest
  /// coordinates of the points; {0, 0, 0, 0} without points.
  /// These are geometric bounds, the extremes of the points: a line or a single
  /// point has an empty Rect (is_empty()), which Rect::operator| leaves out,
  /// and the largest point lies on the edge, not inside (contains() is false).
  /// Outset them by the stroke before joining them with other areas.
  [[nodiscard]] gfx::Rect bounds() const;
  /// Appends \a points; none of them if the polygon would then have more than
  /// 10 000 000 points.
  /// \param points The points to append, in order; copied. If the polygon would
  /// then have more than 10 000 000 points, none of them is added.
  void add_points(std::span<const gfx::Point> points);
  /// The number of points.
  /// \return The number of points; 0 for none.
  [[nodiscard]] int32_t count_points() const;
  /// The points.
  /// \return The points in order; valid until the polygon changes or is
  /// destroyed.
  [[nodiscard]] std::span<const gfx::Point> points() const;
  /// Scales and moves the points so that \a source becomes \a destination.
  /// \param source The rectangle that the points are mapped from; an axis of
  /// zero size maps every coordinate to the start of \a destination on that
  /// axis.
  /// \param destination The rectangle that \a source maps onto.
  void map_to(gfx::Rect source, gfx::Rect destination);

  /// NewGUI: the polygon as a gfx::Path, closed unless \a closed is false;
  /// empty with fewer than two points.
  /// \param closed Whether to close the path from the last point back to the
  /// first.
  /// \return A path that moves to the first point and draws lines through the
  /// others; an empty path with fewer than two points.
  [[nodiscard]] gfx::Path to_path(bool closed = true) const;

  /// The same points.
  /// \param other The polygon to compare with.
  /// \return true if both have the same points in the same order.
  bool operator==(const Polygon& other) const = default;

 private:
  std::vector<gfx::Point> points_;
};

}  // namespace ngui::gfx
