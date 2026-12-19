/*
 * Copyright 2003-2010, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Shape: a path of lines and curves, and ShapeIterator to walk it.

#include <libngui/export.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>

#include <cstdint>
#include <span>
#include <vector>

namespace ngui::gfx {

class Shape;

/// Walks through the steps of a Shape (Haiku's BShapeIterator): iterate() calls
/// a hook for every step, in order. The hooks do nothing by default.
///
/// Differences to Haiku: the hooks get spans of constant points and return
/// nothing (Haiku's status_t was not checked); iterate() takes a constant
/// shape.
class LIBNGUI_EXPORT ShapeIterator {
 public:
  /// Default.
  ShapeIterator() = default;
  virtual ~ShapeIterator();
  ShapeIterator(const ShapeIterator&) = delete;
  ShapeIterator& operator=(const ShapeIterator&) = delete;
  ShapeIterator(ShapeIterator&&) = delete;
  ShapeIterator& operator=(ShapeIterator&&) = delete;

  /// A contour starts at \a point.
  /// \param point The start of the contour.
  virtual void iterate_move_to(gfx::Point point);
  /// Lines to each of \a points in turn.
  /// \param points The end points of the lines, in order; each line starts at
  /// the end of the previous step.
  virtual void iterate_line_to(std::span<const gfx::Point> points);
  /// Cubic Bézier curves, three points each: two control points, then the end
  /// (NewGUI: iterate_bezier_to() before, named as Path::cubic_to(); API
  /// consistency finding 80).
  /// \param points The curves' points, a multiple of three: control point 1,
  /// control point 2, end point for each curve.
  virtual void iterate_cubic_to(std::span<const gfx::Point> points);
  /// The contour is closed.
  virtual void iterate_close();
  /// An elliptical arc to \a point, as arc_to() took it.
  /// \param rx The ellipse's horizontal radius.
  /// \param ry The ellipse's vertical radius.
  /// \param angle The rotation of the ellipse, in radians.
  /// \param large_arc true for the larger of the two possible arcs, false for
  /// the smaller one.
  /// \param counter_clock_wise true if the arc runs against the clock, false if
  /// with it.
  /// \param point The end point of the arc.
  virtual void iterate_arc_to(float rx, float ry, float angle, bool large_arc,
                              bool counter_clock_wise, gfx::Point point);

  /// Calls the hooks for the steps of \a shape. A hook that changes \a shape
  /// ends the walk: no further hook is called.
  /// \param shape The shape whose steps are walked through.
  void iterate(const Shape& shape);
};

/// A figure of lines, cubic Bézier curves and elliptical arcs in contours
/// (Haiku's BShape). Canvas::fill_path() and Canvas::stroke_path() draw it as
/// to_path(); add a translation for Haiku's pen position:
///
/// \code
/// context.canvas.fill_path(shape.to_path(), gfx::Paint{.color = blue});
/// \endcode
///
/// Differences to Haiku: no archiving; building returns nothing (no
/// B_NO_MEMORY). bounds() covers the points of lines and curves and the
/// arcs' control points, not the radii and angles Haiku counted in, and is
/// half-open like every NewGUI rectangle. Views draw through their
/// DrawContext's Canvas (no BView::FillShape()).
class LIBNGUI_EXPORT Shape {
 public:
  /// An empty shape.
  Shape() = default;
  /// A copy.
  /// \param other The shape to copy.
  Shape(const Shape& other) = default;
  /// Takes over the steps of \a other, which becomes empty.
  /// \param other The shape to take the steps from; empty afterwards.
  Shape(Shape&& other) noexcept;
  /// Becomes a copy.
  /// \param other The shape to copy.
  /// \return This shape.
  Shape& operator=(const Shape& other) = default;
  /// Takes over the steps of \a other, which becomes empty.
  /// \param other The shape to take the steps from; empty afterwards.
  /// \return This shape.
  Shape& operator=(Shape&& other) noexcept;
  /// Destroys the steps.
  ~Shape() = default;

  /// The same steps and points.
  /// \param other The shape to compare with.
  /// \return true if both shapes have the same steps with the same points,
  /// false otherwise.
  bool operator==(const Shape& other) const;

  /// Removes everything.
  void clear();
  /// Takes over the steps of \a other, which becomes empty.
  /// \param other The shape to take the steps from; empty afterwards.
  void move_from(Shape& other);
  /// The smallest rectangle around the points, control points included; empty
  /// for an empty shape.
  /// \return The bounds, half-open; empty for an empty shape.
  /// These are geometric bounds, the extremes of the points: a line or a single
  /// point has an empty Rect (is_empty()), which Rect::operator| leaves out,
  /// and the largest point lies on the edge, not inside (contains() is false).
  /// Outset them by the stroke before joining them with other areas.
  [[nodiscard]] gfx::Rect bounds() const;
  /// The last point added, (0, 0) for none.
  /// \return The last point added; (0, 0) for an empty shape.
  [[nodiscard]] gfx::Point current_position() const;

  /// Appends the steps of \a other.
  /// \param other The shape whose steps are appended; may be this shape itself.
  void add_shape(const Shape& other);
  /// Starts a contour; replaces the point of a move_to() right before.
  /// \param point The start of the new contour.
  void move_to(gfx::Point point);
  /// A line to \a point.
  /// \param point The end point of the line; it starts at the current position.
  void line_to(gfx::Point point);
  /// A cubic Bézier curve: two control points, then the end (NewGUI:
  /// bezier_to() before, named as Path's; API consistency finding 80).
  /// \param control_points The first control point, the second control point
  /// and the end point, in this order.
  void cubic_to(std::span<const gfx::Point, 3> control_points);
  /// A cubic Bézier curve to \a end_point.
  /// \param control1 The first control point.
  /// \param control2 The second control point.
  /// \param end_point The end point of the curve.
  void cubic_to(gfx::Point control1, gfx::Point control2, gfx::Point end_point);
  /// An elliptical arc to \a point, as SVG's "A": radii \a rx and \a ry, the
  /// ellipse turned by \a angle (radians, as Haiku's app_server takes it), the
  /// large or the small one of the two arcs, drawn against or with the clock.
  /// \param rx The ellipse's horizontal radius; 0 makes the arc a line.
  /// \param ry The ellipse's vertical radius; 0 makes the arc a line.
  /// \param angle The rotation of the ellipse, in radians.
  /// \param large_arc true for the larger of the two possible arcs, false for
  /// the smaller one.
  /// \param counter_clock_wise true to draw against the clock, false to draw
  /// with it.
  /// \param point The end point of the arc.
  void arc_to(float rx, float ry, float angle, bool large_arc,
              bool counter_clock_wise, gfx::Point point);
  /// Closes the contour; nothing after close() or move_to().
  void close();

  /// NewGUI: the shape as a gfx::Path, arcs as cubic Bézier curves (as SVG's
  /// implementation notes F.6; an arc with a zero radius is a line, one to its
  /// own start nothing).
  /// \return The path with the same contours; empty for an empty shape.
  [[nodiscard]] gfx::Path to_path() const;

 private:
  friend class ShapeIterator;

  std::vector<std::uint32_t> ops_;
  std::vector<gfx::Point> points_;
  std::uint32_t building_op_ = 0;
};

}  // namespace ngui::gfx
