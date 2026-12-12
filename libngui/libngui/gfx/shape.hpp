/*
 * Copyright 2003-2010, Haiku, Inc.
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

class Shape;

/*! Walks through the steps of a Shape (Haiku's BShapeIterator): iterate()
    calls a hook for every step, in order. The hooks do nothing by default.

    Differences to Haiku: the hooks get spans of constant points and return
    nothing (Haiku's status_t was not checked); iterate() takes a constant
    shape.
*/
class LIBNGUI_EXPORT ShapeIterator {
 public:
  virtual ~ShapeIterator();
  /*!< Default. */

  virtual void iterate_move_to(gfx::Point point);
  /*!< A contour starts at \a point. */
  virtual void iterate_line_to(std::span<const gfx::Point> points);
  /*!< Lines to each of \a points in turn. */
  virtual void iterate_bezier_to(std::span<const gfx::Point> points);
  /*!< Cubic Bézier curves, three points each: two
       control points, then the end. */
  virtual void iterate_close();
  /*!< The contour is closed. */
  virtual void iterate_arc_to(float rx, float ry, float angle, bool large_arc,
                              bool counter_clock_wise, gfx::Point point);
  /*!< An elliptical arc to \a point, as arc_to() took
       it. */

  void iterate(const Shape& shape);
  /*!< Calls the hooks for the steps of \a shape. */
};

/*! A figure of lines, cubic Bézier curves and elliptical arcs in contours
    (Haiku's BShape). Canvas::fill_path() and Canvas::stroke_path() draw it as
    to_path(); add a translation for Haiku's pen position:

    \code
    context.canvas.FillPath(shape.to_path(), gfx::Paint{.color = blue});
    \endcode

    Differences to Haiku: no archiving; building returns nothing (no
    B_NO_MEMORY). bounds() covers the points of lines and curves and the
    arcs' control points, not the radii and angles Haiku counted in, and is
    half-open like every NewGUI rectangle. Views draw through their
    DrawContext's Canvas (no BView::FillShape()).
*/
class LIBNGUI_EXPORT Shape {
 public:
  Shape() = default;
  /*!< An empty shape. */
  Shape(const Shape& other) = default;
  /*!< A copy. */
  Shape(Shape&& other) noexcept;
  /*!< Takes over the steps of \a other, which becomes
       empty. */
  Shape& operator=(const Shape& other) = default;
  /*!< Becomes a copy. */
  Shape& operator=(Shape&& other) noexcept;
  /*!< Takes over the steps of \a other, which becomes
       empty. */

  bool operator==(const Shape& other) const;
  /*!< The same steps and points. */

  void clear();
  /*!< Removes everything. */
  void move_from(Shape& other);
  /*!< Takes over the steps of \a other, which becomes
       empty. */
  gfx::Rect bounds() const;
  /*!< The smallest rectangle around the points, control
       points included; empty for an empty shape. */
  gfx::Point current_position() const;
  /*!< The last point added, (0, 0) for none. */

  void add_shape(const Shape& other);
  /*!< Appends the steps of \a other. */
  void move_to(gfx::Point point);
  /*!< Starts a contour; replaces the point of a move_to()
       right before. */
  void line_to(gfx::Point point);
  /*!< A line to \a point. */
  void bezier_to(const gfx::Point control_points[3]);
  /*!< A cubic Bézier curve: two control points, then the
       end. */
  void bezier_to(gfx::Point control1, gfx::Point control2,
                 gfx::Point end_point);
  /*!< A cubic Bézier curve to \a end_point. */
  void arc_to(float rx, float ry, float angle, bool large_arc,
              bool counter_clock_wise, gfx::Point point);
  /*!< An elliptical arc to \a point, as SVG's "A": radii
       \a rx and \a ry, the ellipse turned by \a angle
       (radians, as Haiku's app_server takes it), the large
       or the small one of the two arcs, drawn against or
       with the clock. */
  void close();
  /*!< Closes the contour; nothing after close() or
       move_to(). */

  gfx::Path to_path() const;
  /*!< NewGUI: the shape as a gfx::Path, arcs as cubic
       Bézier curves (as SVG's implementation notes F.6;
       an arc with a zero radius is a line, one to its
       own start nothing). */

 private:
  friend class ShapeIterator;

  std::vector<std::uint32_t> ops_;
  std::vector<gfx::Point> points_;
  std::uint32_t building_op_ = 0;
};

}  // namespace ngui::gfx
