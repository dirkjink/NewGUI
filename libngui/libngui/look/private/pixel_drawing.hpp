/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Drawing by pixels for the looks ported from Haiku: lines that name their
// first and last pixel, rectangles, single pixels, gradients from pixel to
// pixel. Fractional coordinates mean the pixel they lie in. Rectangles are
// half-open, as everywhere in NewGUI.

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/private/pixel_line.hpp>
#include <libngui/gfx/rect.hpp>

#include <array>
#include <cmath>
#include <span>
#include <vector>

namespace ngui::look::details {

// The line from the pixel \a first to the pixel \a last, both included.
inline void stroke_line(gfx::Canvas& canvas, gfx::Point first, gfx::Point last,
                        const gfx::Color& color) {
  gfx::details::draw_pixel_line(canvas, first, last, color);
}

// The outermost pixels of \a rect.
inline void stroke_rect(gfx::Canvas& canvas, const gfx::Rect& rect,
                        const gfx::Color& color) {
  canvas.stroke_rect(gfx::details::pixel_rect(rect),
                     gfx::Paint{.color = color});
}

inline void fill_rect(gfx::Canvas& canvas, const gfx::Rect& rect,
                      const gfx::Color& color) {
  canvas.fill_rect(gfx::details::pixel_rect(rect), gfx::Paint{.color = color});
}

// The pixel at \a point.
inline void fill_pixel(gfx::Canvas& canvas, gfx::Point point,
                       const gfx::Color& color) {
  fill_rect(canvas, {point.x, point.y, point.x + 1, point.y + 1}, color);
}

// Fills \a rect with a gradient from the pixel \a first to the pixel \a last.
// Straight down, every row has one color, the first row that of the first stop
// and the last row that of the last (Haiku's
// Painter::FillRectVerticalGradient()): sampled at the pixels' centers, that
// is a gradient from half a pixel above the first row's corner to half a pixel
// below the last row's.
inline void fill_gradient(gfx::Canvas& canvas, const gfx::Rect& rect,
                          gfx::Point first, gfx::Point last,
                          std::span<const gfx::GradientStop> stops) {
  if (first.x == last.x && first.y <= last.y) {
    first.y = std::trunc(first.y) - 0.5F;
    last.y = std::trunc(last.y) + 0.5F;
  }
  if (const auto gradient = gfx::LinearGradient::create(first, last, stops)) {
    canvas.fill_rect(gfx::details::pixel_rect(rect),
                     gfx::Paint{.gradient = *gradient});
  }
}

// The outermost pixels of a rectangle: its columns at the left and the right,
// its rows at the top and the bottom.
struct EdgePixels {
  float left;
  float top;
  float right;
  float bottom;
};

[[nodiscard]] inline EdgePixels edge_pixels(const gfx::Rect& rect) {
  return {.left = rect.x0,
          .top = rect.y0,
          .right = rect.x1 - 1,
          .bottom = rect.y1 - 1};
}

// Whether \a rect is at least one pixel wide and high.
[[nodiscard]] inline bool has_pixels(const gfx::Rect& rect) {
  const EdgePixels edges = edge_pixels(rect);
  return edges.left <= edges.right && edges.top <= edges.bottom;
}

// Lines by their first and last pixel, drawn in one call.
class PixelLines {
 public:
  void add(gfx::Point first, gfx::Point last, const gfx::Color& color) {
    lines_.push_back(gfx::details::pixel_line(first, last, color));
  }

  void add_pixel(gfx::Point pixel, const gfx::Color& color) {
    add(pixel, pixel, color);
  }

  void draw(gfx::Canvas& canvas) const {
    if (!lines_.empty()) {
      gfx::details::draw_pixel_lines(canvas, lines_);
    }
  }

 private:
  std::vector<gfx::Line> lines_;
};

// The triangle with its corners in the middle of the pixels \a corners.
[[nodiscard]] inline std::array<gfx::Point, 3> pixel_triangle(
    const std::array<gfx::Point, 3>& corners) {
  std::array<gfx::Point, 3> centers = corners;
  for (gfx::Point& corner : centers) {
    corner = {std::floor(corner.x) + 0.5F, std::floor(corner.y) + 0.5F};
  }
  return centers;
}

inline void fill_triangle(gfx::Canvas& canvas,
                          const std::array<gfx::Point, 3>& corners,
                          const gfx::Color& color) {
  canvas.fill_convex_polygon(pixel_triangle(corners),
                             gfx::Paint{.color = color});
}

inline void stroke_triangle(gfx::Canvas& canvas,
                            const std::array<gfx::Point, 3>& corners,
                            const gfx::Color& color) {
  canvas.stroke_polyline(pixel_triangle(corners), true,
                         gfx::Paint{.color = color});
}

// Draws within a rectangle only, until the end of the scope.
class ClipScope {
 public:
  ClipScope(gfx::Canvas& canvas, const gfx::Rect& rect) : canvas_(canvas) {
    canvas_.save();
    canvas_.clip_rect(rect);
  }
  ~ClipScope() { canvas_.restore(); }
  ClipScope(const ClipScope&) = delete;
  ClipScope& operator=(const ClipScope&) = delete;
  ClipScope(ClipScope&&) = delete;
  ClipScope& operator=(ClipScope&&) = delete;

 private:
  gfx::Canvas& canvas_;
};

}  // namespace ngui::look::details
