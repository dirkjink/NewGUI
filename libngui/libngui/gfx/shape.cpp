/*
 * Copyright 2003-2010, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      Marc Flerackers, mflerackers@androme.be
 *      Michael Lotz, mmlr@mlotz.ch
 *      Marcus Overhagen, marcus@overhagen.de
 */

// Ported from Haiku: src/kits/interface/Shape.cpp and the op encoding of
// headers/private/interface/ShapePrivate.h (commit b1d497bb69). The steps
// are kept in Haiku's encoding, so that ShapeIterator groups them as in
// Haiku. to_path() replaces the app_server's Painter::_IterateShapeData():
// arcs become cubic Bézier curves as AGG's arc_to() makes them (SVG's
// implementation notes F.6), with the angle in radians and "clockwise" as
// SVG's sweep flag 1.
//
// Differences to Haiku: no archiving and no B_NO_MEMORY; bounds() leaves
// out the radii and angles of arcs; a step count is kept below the 24 bits
// of its op (Haiku's count would run into the flags after 16 million
// points).

#include <libngui/gfx/shape.hpp>

#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <utility>

namespace ngui::gfx {

namespace {

constexpr std::uint32_t op_line_to = 0x10000000;
constexpr std::uint32_t op_bezier_to = 0x20000000;
constexpr std::uint32_t op_close = 0x40000000;
constexpr std::uint32_t op_move_to = 0x80000000;
constexpr std::uint32_t op_large_arc_to_cw = 0x01000000;
constexpr std::uint32_t op_large_arc_to_ccw = 0x02000000;
constexpr std::uint32_t op_small_arc_to_cw = 0x04000000;
constexpr std::uint32_t op_small_arc_to_ccw = 0x08000000;
constexpr std::uint32_t op_arcs = op_large_arc_to_cw | op_large_arc_to_ccw |
                                  op_small_arc_to_cw | op_small_arc_to_ccw;
constexpr std::uint32_t count_mask = 0x00FFFFFF;
// NewGUI: a new op before the count reaches the flags
constexpr std::uint32_t max_count = count_mask - 3;

// An elliptical arc from \a from to \a to into \a path as cubic Bézier
// curves (SVG 1.1, implementation notes F.6.5 and F.6.6; AGG's
// bezier_arc_svg). \a sweep: the positive-angle direction, clockwise on the
// screen.
void add_arc(gfx::Path& path, gfx::Point from, float rx, float ry, float angle,
             bool large_arc, bool sweep, gfx::Point to) {
  // F.6.2: identical end points omit the arc, a zero radius makes a line
  if (from == to) {
    return;
  }
  double radius_x = std::fabs(static_cast<double>(rx));
  double radius_y = std::fabs(static_cast<double>(ry));
  if (radius_x == 0 || radius_y == 0 || !std::isfinite(radius_x) ||
      !std::isfinite(radius_y) || !std::isfinite(angle)) {
    path.line_to(to);
    return;
  }

  const double cos_phi = std::cos(static_cast<double>(angle));
  const double sin_phi = std::sin(static_cast<double>(angle));
  const double dx = (static_cast<double>(from.x) - to.x) / 2;
  const double dy = (static_cast<double>(from.y) - to.y) / 2;
  // F.6.5.1
  const double x1 = (cos_phi * dx) + (sin_phi * dy);
  const double y1 = (-sin_phi * dx) + (cos_phi * dy);
  // F.6.6: radii too small are scaled up
  const double lambda =
      ((x1 * x1) / (radius_x * radius_x)) + ((y1 * y1) / (radius_y * radius_y));
  if (lambda > 1) {
    radius_x *= std::sqrt(lambda);
    radius_y *= std::sqrt(lambda);
  }
  // F.6.5.2
  const double rx2 = radius_x * radius_x;
  const double ry2 = radius_y * radius_y;
  const double denominator = (rx2 * y1 * y1) + (ry2 * x1 * x1);
  double coefficient =
      denominator > 0
          ? std::sqrt(std::max(0.0, (rx2 * ry2 - denominator) / denominator))
          : 0;
  if (large_arc == sweep) {
    coefficient = -coefficient;
  }
  const double cx1 = coefficient * radius_x * y1 / radius_y;
  const double cy1 = -coefficient * radius_y * x1 / radius_x;
  // F.6.5.3
  const double cx = (cos_phi * cx1) - (sin_phi * cy1) +
                    ((static_cast<double>(from.x) + to.x) / 2);
  const double cy = (sin_phi * cx1) + (cos_phi * cy1) +
                    ((static_cast<double>(from.y) + to.y) / 2);
  // F.6.5.5 and 6
  const auto angle_of = [](double ux, double uy, double vx, double vy) {
    return std::atan2((ux * vy) - (uy * vx), (ux * vx) + (uy * vy));
  };
  const double ux = (x1 - cx1) / radius_x;
  const double uy = (y1 - cy1) / radius_y;
  const double vx = (-x1 - cx1) / radius_x;
  const double vy = (-y1 - cy1) / radius_y;
  const double start = angle_of(1, 0, ux, uy);
  double extent = angle_of(ux, uy, vx, vy);
  if (!sweep && extent > 0) {
    extent -= 2 * std::numbers::pi;
  } else if (sweep && extent < 0) {
    extent += 2 * std::numbers::pi;
  }
  if (!std::isfinite(start) || !std::isfinite(extent)) {
    path.line_to(to);
    return;
  }

  // at most a quarter turn per curve
  const int segments = std::max(
      1, static_cast<int>(
             std::ceil((std::fabs(extent) / (std::numbers::pi / 2)) - 1e-9)));
  const double step = extent / segments;
  const double handle = 4.0 / 3.0 * std::tan(step / 4);
  const auto map = [&](double x, double y) {
    return gfx::Point{static_cast<float>(cx + (radius_x * cos_phi * x) -
                                         (radius_y * sin_phi * y)),
                      static_cast<float>(cy + (radius_x * sin_phi * x) +
                                         (radius_y * cos_phi * y))};
  };
  for (int i = 0; i < segments; i++) {
    const double a = start + (step * i);
    const double b = a + step;
    const double cos_a = std::cos(a);
    const double sin_a = std::sin(a);
    const double cos_b = std::cos(b);
    const double sin_b = std::sin(b);
    const gfx::Point control1 =
        map(cos_a - (handle * sin_a), sin_a + (handle * cos_a));
    const gfx::Point control2 =
        map(cos_b + (handle * sin_b), sin_b - (handle * cos_b));
    // the last curve ends exactly at the target
    const gfx::Point end = i == segments - 1 ? to : map(cos_b, sin_b);
    path.cubic_to(control1, control2, end);
  }
}

}  // namespace

// #pragma mark - ShapeIterator

ShapeIterator::~ShapeIterator() = default;

void ShapeIterator::iterate_move_to(gfx::Point /* point*/) {}

void ShapeIterator::iterate_line_to(std::span<const gfx::Point> /* points*/) {}

void ShapeIterator::iterate_bezier_to(std::span<const gfx::Point> /* points*/) {
}

void ShapeIterator::iterate_close() {}

void ShapeIterator::iterate_arc_to(float /* rx*/, float /* ry*/,
                                   float /* angle*/, bool /* large_arc*/,
                                   bool /* counter_clock_wise*/,
                                   gfx::Point /* point*/) {}

void ShapeIterator::iterate(const Shape& shape) {
  const std::span<const gfx::Point> points = shape.points_;
  std::size_t next = 0;
  for (const std::uint32_t entry : shape.ops_) {
    const std::uint32_t op = entry & ~count_mask;
    const std::size_t count = entry & count_mask;
    if ((op & op_move_to) != 0) {
      iterate_move_to(points[next]);
      next++;
    }

    if ((op & op_line_to) != 0) {
      iterate_line_to(points.subspan(next, count));
      next += count;
    }

    if ((op & op_bezier_to) != 0) {
      iterate_bezier_to(points.subspan(next, count));
      next += count;
    }

    if ((op & op_arcs) != 0) {
      for (std::size_t i = 0; i < count / 3; i++) {
        iterate_arc_to(points[next].x, points[next].y, points[next + 1].x,
                       (op & (op_large_arc_to_cw | op_large_arc_to_ccw)) != 0,
                       (op & (op_small_arc_to_ccw | op_large_arc_to_ccw)) != 0,
                       points[next + 2]);
        next += 3;
      }
    }

    if ((op & op_close) != 0) {
      iterate_close();
    }
  }
}

// #pragma mark - Shape

Shape::Shape(Shape&& other) noexcept { move_from(other); }

Shape& Shape::operator=(Shape&& other) noexcept {
  if (this != &other) {
    move_from(other);
  }
  return *this;
}

bool Shape::operator==(const Shape& other) const {
  return ops_ == other.ops_ && points_ == other.points_;
}

void Shape::clear() {
  ops_.clear();
  points_.clear();
  building_op_ = 0;
}

void Shape::move_from(Shape& other) {
  ops_ = std::move(other.ops_);
  points_ = std::move(other.points_);
  building_op_ = other.building_op_;
  other.clear();
}

gfx::Rect Shape::bounds() const {
  // NewGUI: from the path; Haiku took the arcs' radii and angles for points
  return to_path().bounds();
}

gfx::Point Shape::current_position() const {
  if (points_.empty()) {
    return {0, 0};
  }
  return points_.back();
}

void Shape::add_shape(const Shape& other) {
  // NewGUI: a shape added to itself goes through a copy; insert() must
  // not read from the vector it inserts into.
  if (&other == this) {
    // Other is this, see above.
    // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
    const Shape copy(other);
    add_shape(copy);
    return;
  }
  ops_.insert(ops_.end(), other.ops_.begin(), other.ops_.end());
  points_.insert(points_.end(), other.points_.begin(), other.points_.end());
  building_op_ = other.building_op_;
}

void Shape::move_to(gfx::Point point) {
  // If the last op is move_to, replace the point
  if (building_op_ == op_move_to) {
    points_.back() = point;
    return;
  }

  building_op_ = op_move_to;
  ops_.push_back(building_op_);
  points_.push_back(point);
}

void Shape::line_to(gfx::Point point) {
  // If the last op is move_to, replace the op and set the count
  // If the last op is line_to increase the count
  // Otherwise add the op
  if (((building_op_ & op_line_to) != 0 || building_op_ == op_move_to) &&
      (building_op_ & count_mask) < max_count) {
    building_op_ |= op_line_to;
    building_op_ += 1;
    ops_.back() = building_op_;
  } else {
    building_op_ = op_line_to + 1;
    ops_.push_back(building_op_);
  }

  points_.push_back(point);
}

void Shape::bezier_to(std::span<const gfx::Point, 3> control_points) {
  bezier_to(control_points[0], control_points[1], control_points[2]);
}

void Shape::bezier_to(gfx::Point control1, gfx::Point control2,
                      gfx::Point end_point) {
  // If the last op is move_to, replace the op and set the count
  // If the last op is bezier_to increase the count
  // Otherwise add the op
  if (((building_op_ & op_bezier_to) != 0 || building_op_ == op_move_to) &&
      (building_op_ & count_mask) < max_count) {
    building_op_ |= op_bezier_to;
    building_op_ += 3;
    ops_.back() = building_op_;
  } else {
    building_op_ = op_bezier_to + 3;
    ops_.push_back(building_op_);
  }

  points_.push_back(control1);
  points_.push_back(control2);
  points_.push_back(end_point);
}

void Shape::arc_to(float rx, float ry, float angle, bool large_arc,
                   bool counter_clock_wise, gfx::Point point) {
  std::uint32_t op = 0;
  if (large_arc) {
    op = counter_clock_wise ? op_large_arc_to_ccw : op_large_arc_to_cw;
  } else {
    op = counter_clock_wise ? op_small_arc_to_ccw : op_small_arc_to_cw;
  }

  // If the last op is move_to, replace the op and set the count
  // If the last op is arc_to increase the count
  // Otherwise add the op
  if ((building_op_ == op || building_op_ == (op | op_move_to)) &&
      (building_op_ & count_mask) < max_count) {
    building_op_ |= op;
    building_op_ += 3;
    ops_.back() = building_op_;
  } else {
    building_op_ = op + 3;
    ops_.push_back(building_op_);
  }

  points_.emplace_back(rx, ry);
  points_.emplace_back(angle, 0.0F);
  points_.push_back(point);
}

void Shape::close() {
  // If the last op is Close or move_to, ignore this
  if (building_op_ == op_close || building_op_ == op_move_to) {
    return;
  }

  building_op_ = op_close;
  ops_.push_back(building_op_);
}

gfx::Path Shape::to_path() const {
  // Haiku's Painter::_IterateShapeData()
  struct Builder : ShapeIterator {
    gfx::Path path;
    gfx::Point current = {0, 0};
    gfx::Point contour_start = {0, 0};

    void iterate_move_to(gfx::Point point) override {
      path.move_to(point);
      current = contour_start = point;
    }

    void iterate_line_to(std::span<const gfx::Point> points) override {
      for (const gfx::Point& point : points) {
        path.line_to(point);
      }
      if (!points.empty()) {
        current = points.back();
      }
    }

    void iterate_bezier_to(std::span<const gfx::Point> points) override {
      for (std::size_t i = 0; i + 2 < points.size(); i += 3) {
        path.cubic_to(points[i], points[i + 1], points[i + 2]);
      }
      if (points.size() >= 3) {
        current = points[(points.size() / 3 * 3) - 1];
      }
    }

    void iterate_close() override {
      path.close();
      current = contour_start;
    }

    void iterate_arc_to(float rx, float ry, float angle, bool large_arc,
                        bool counter_clock_wise, gfx::Point point) override {
      // AGG's arc_to() without a point before it moves to the end
      if (path.is_empty()) {
        path.move_to(point);
        current = contour_start = point;
        return;
      }
      add_arc(path, current, rx, ry, angle, large_arc, !counter_clock_wise,
              point);
      current = point;
    }
  } builder;
  builder.iterate(*this);
  return std::move(builder.path);
}

}  // namespace ngui::gfx
