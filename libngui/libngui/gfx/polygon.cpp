/*
 * Copyright 2001-2015, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Ported from Haiku: src/kits/interface/Polygon.cpp (commit b1d497bb69).
// Differences: see the class gfx::Polygon. bounds() is computed from the points
// after map_to() (Haiku mapped its corners, which flipped it for a mirroring
// destination).

#include <libngui/gfx/polygon.hpp>

#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace ngui::gfx {

namespace {

// Limit to avoid integer overflow when calculating the size to allocate
constexpr std::size_t max_point_count = 10000000;

float map_coordinate(float value, float source_start, float source_size,
                     float destination_start, float destination_size) {
  // NewGUI: an axis of no size maps to the destination's start
  if (source_size == 0) {
    return destination_start;
  }
  return ((value - source_start) * destination_size / source_size) +
         destination_start;
}

}  // namespace

Polygon::Polygon(std::span<const gfx::Point> points) { add_points(points); }

gfx::Rect Polygon::bounds() const {
  if (points_.empty()) {
    return {0, 0, 0, 0};
  }
  gfx::Rect bounds{points_[0].x, points_[0].y, points_[0].x, points_[0].y};
  for (const gfx::Point& point : points_) {
    bounds.x0 = std::min(bounds.x0, point.x);
    bounds.y0 = std::min(bounds.y0, point.y);
    bounds.x1 = std::max(bounds.x1, point.x);
    bounds.y1 = std::max(bounds.y1, point.y);
  }
  return bounds;
}

void Polygon::add_points(std::span<const gfx::Point> points) {
  if (points.empty() || points.size() > max_point_count ||
      points_.size() + points.size() > max_point_count) {
    return;
  }
  // NewGUI: \a points may be points of this polygon (points() hands out a
  // span of them), and a vector must not be given a range of itself to
  // insert: they are copied first then. std::less orders pointers into
  // different arrays too, which < does not.
  const std::less<> before;
  const gfx::Point* const first = points.data();
  const bool own = !points_.empty() && !before(first, &points_.front()) &&
                   !before(&points_.back(), first);
  if (own) {
    const std::vector<gfx::Point> copy(points.begin(), points.end());
    points_.insert(points_.end(), copy.begin(), copy.end());
    return;
  }
  points_.insert(points_.end(), points.begin(), points.end());
}

std::int32_t Polygon::count_points() const {
  return static_cast<std::int32_t>(points_.size());
}

std::span<const gfx::Point> Polygon::points() const { return points_; }

void Polygon::map_to(gfx::Rect source, gfx::Rect destination) {
  for (gfx::Point& point : points_) {
    point.x = map_coordinate(point.x, source.x0, source.width(), destination.x0,
                             destination.width());
    point.y = map_coordinate(point.y, source.y0, source.height(),
                             destination.y0, destination.height());
  }
}

gfx::Path Polygon::to_path(bool closed) const {
  gfx::Path path;
  if (points_.size() < 2) {
    return path;
  }
  path.move_to(points_[0]);
  for (std::size_t i = 1; i < points_.size(); i++) {
    path.line_to(points_[i]);
  }
  if (closed) {
    path.close();
  }
  return path;
}

}  // namespace ngui::gfx
