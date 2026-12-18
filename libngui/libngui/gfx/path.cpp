/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/path.hpp>

#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace ngui::gfx {

namespace {

constexpr int max_segments_per_curve = 1024;

// Points needed after \a verb.
std::size_t points_of(PathVerb verb) {
  switch (verb) {
    case PathVerb::move:
    case PathVerb::line:
      return 1;
    case PathVerb::cubic:
      return 3;
    case PathVerb::close:
      return 0;
  }
  return 0;
}

float length(Point point) { return std::hypot(point.x, point.y); }

}  // namespace

void Path::move_to(Point point) {
  // a Move after a Move replaces it
  if (!verbs_.empty() && verbs_.back() == PathVerb::move) {
    points_.back() = point;
  } else {
    verbs_.push_back(PathVerb::move);
    points_.push_back(point);
  }
  contour_start_ = point;
  open_ = true;
}

void Path::line_to(Point point) {
  ensure_contour();
  verbs_.push_back(PathVerb::line);
  points_.push_back(point);
}

void Path::cubic_to(Point control1, Point control2, Point end) {
  ensure_contour();
  verbs_.push_back(PathVerb::cubic);
  points_.push_back(control1);
  points_.push_back(control2);
  points_.push_back(end);
}

void Path::close() {
  if (!open_) {
    return;
  }
  verbs_.push_back(PathVerb::close);
  open_ = false;
}

void Path::clear() {
  verbs_.clear();
  points_.clear();
  contour_start_ = {0, 0};
  open_ = false;
}

void Path::set_fill_rule(FillRule rule) { rule_ = rule; }

FillRule Path::fill_rule() const { return rule_; }

bool Path::is_empty() const { return verbs_.empty(); }

bool Path::is_finite() const {
  return std::ranges::all_of(
      points_, [](const Point& point) { return point.is_finite(); });
}

std::span<const PathVerb> Path::verbs() const { return verbs_; }

std::span<const Point> Path::points() const { return points_; }

Rect Path::bounds() const {
  if (points_.empty()) {
    return {0, 0, 0, 0};
  }
  Rect bounds{points_[0].x, points_[0].y, points_[0].x, points_[0].y};
  for (const Point& point : points_) {
    bounds.x0 = std::min(bounds.x0, point.x);
    bounds.y0 = std::min(bounds.y0, point.y);
    bounds.x1 = std::max(bounds.x1, point.x);
    bounds.y1 = std::max(bounds.y1, point.y);
  }
  return bounds;
}

void Path::offset_by(float dx, float dy) {
  for (Point& point : points_) {
    point.x += dx;
    point.y += dy;
  }
  contour_start_.x += dx;
  contour_start_.y += dy;
}

std::vector<Path::Polyline> Path::flatten(float tolerance) const {
  if (!(tolerance > 0)) {
    tolerance = 0.25F;
  }

  std::vector<Polyline> contours;
  Polyline current{.points = {}, .closed = false};
  const auto finish = [&] {
    if (current.points.size() >= 2) {
      contours.push_back(std::move(current));
    }
    current = {.points = {}, .closed = false};
  };

  std::size_t next = 0;
  for (const PathVerb verb : verbs_) {
    switch (verb) {
      case PathVerb::move:
        finish();
        current.points.push_back(points_[next++]);
        break;
      case PathVerb::line:
        current.points.push_back(points_[next++]);
        break;
      case PathVerb::cubic: {
        const Point p0 = current.points.back();
        const Point p1 = points_[next];
        const Point p2 = points_[next + 1];
        const Point p3 = points_[next + 2];
        next += 3;
        // Wang's formula: segments for the given flatness
        const float d =
            std::max(length(p0 - p1 - p1 + p2), length(p1 - p2 - p2 + p3));
        // clamped as a float: a tiny tolerance or far control points
        // want more segments than an int holds
        const float wanted = std::ceil(std::sqrt(0.75F * d / tolerance));
        const int segments =
            std::isfinite(wanted)
                ? static_cast<int>(std::clamp(
                      wanted, 1.0F, static_cast<float>(max_segments_per_curve)))
                : max_segments_per_curve;
        for (int i = 1; i <= segments; i++) {
          const float t = static_cast<float>(i) / static_cast<float>(segments);
          const float u = 1 - t;
          const float a = u * u * u;
          const float b = 3 * u * u * t;
          const float c = 3 * u * t * t;
          const float e = t * t * t;
          current.points.emplace_back(
              (a * p0.x) + (b * p1.x) + (c * p2.x) + (e * p3.x),
              (a * p0.y) + (b * p1.y) + (c * p2.y) + (e * p3.y));
        }
        break;
      }
      case PathVerb::close: {
        current.closed = true;
        const Point start = current.points.front();
        finish();
        // a following Line starts here
        current.points.push_back(start);
        break;
      }
    }
  }
  finish();
  return contours;
}

bool Path::is_valid_sequence(std::span<const PathVerb> verbs,
                             std::size_t point_count) {
  if (!verbs.empty() && verbs.front() != PathVerb::move) {
    return false;
  }
  std::size_t needed = 0;
  for (const PathVerb verb : verbs) {
    if (static_cast<std::uint8_t>(verb) >
        static_cast<std::uint8_t>(PathVerb::close)) {
      return false;
    }
    needed += points_of(verb);
  }
  return needed == point_count;
}

void Path::ensure_contour() {
  if (open_) {
    return;
  }
  // start a contour where the last one started (Skia's injected moveTo)
  verbs_.push_back(PathVerb::move);
  points_.push_back(contour_start_);
  open_ = true;
}

}  // namespace ngui::gfx
