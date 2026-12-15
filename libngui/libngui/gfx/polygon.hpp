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
  explicit Polygon(std::span<const gfx::Point> points);

  /// The smallest rectangle around the points.
  [[nodiscard]] gfx::Rect frame() const;
  /// Appends \a points; nothing beyond 10 000 000 points in all.
  void add_points(std::span<const gfx::Point> points);
  /// The number of points.
  [[nodiscard]] int32_t count_points() const;
  /// The points.
  [[nodiscard]] std::span<const gfx::Point> points() const;
  /// Scales and moves the points so that \a source becomes \a destination.
  void map_to(gfx::Rect source, gfx::Rect destination);

  /// NewGUI: the polygon as a gfx::Path, closed unless \a closed is false;
  /// empty with fewer than two points.
  [[nodiscard]] gfx::Path to_path(bool closed = true) const;

  /// The same points.
  bool operator==(const Polygon& other) const = default;

 private:
  std::vector<gfx::Point> points_;
};

}  // namespace ngui::gfx
