/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Lines that are given by their pixels, as Haiku's controls draw them.

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>

#include <cmath>
#include <span>

namespace ngui::gfx::details {

// The line one pixel wide from the pixel at \a first to the pixel at \a last,
// both included, for draw_pixel_lines(). A pixel is named by its left top
// corner; a point within a pixel stands for that pixel, as in Haiku.
inline Line pixel_line(Point first, Point last, const Color& color) {
  const auto center = [](Point pixel) {
    return Point{std::floor(pixel.x) + 0.5F, std::floor(pixel.y) + 0.5F};
  };
  return {.p0 = center(first), .p1 = center(last), .color = color};
}

// Draws \a lines made with pixel_line(): square caps cover the whole first and
// last pixel (rule A3).
inline void draw_pixel_lines(Canvas& canvas, std::span<const Line> lines) {
  canvas.draw_lines(lines, 1, Paint::Cap::square);
}

inline void draw_pixel_line(Canvas& canvas, Point first, Point last,
                            const Color& color) {
  const Line line = pixel_line(first, last, color);
  draw_pixel_lines(canvas, {&line, 1});
}

}  // namespace ngui::gfx::details
