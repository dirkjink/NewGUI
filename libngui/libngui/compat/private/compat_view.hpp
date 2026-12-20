/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The compatibility layer for Haiku code (specification 17): a BView-like
// drawing API with state (high and low color, pen size, line mode, drawing
// mode, font, pen location) over the Canvas. It exists so that Haiku's
// control looks can be ported line by line (K3); it is internal (K2), and its
// headers are never installed.
//
// Rectangles and points are inclusive, as Haiku's BRect and BPoint; they are
// converted when drawing, as table 17.2 says:
//   from_rect(r)    = {r.left, r.top, r.right + 1, r.bottom + 1}
//   pixel_center(p) = {p.x + 0.5, p.y + 0.5}   for lines and polygons
//
// Without B_SUBPIXEL_PRECISE, Haiku's app_server rounds the coordinates of
// rectangles, lines and polygons down to whole pixels before it draws them
// (Painter::_Align()); the layer does the same unless set_flags() gives it
// CompatViewFlag::subpixel_precise, so that ported code with fractional
// coordinates hits the same pixels.

#include <libngui/compat/private/bitmap.hpp>
#include <libngui/compat/private/font.hpp>
#include <libngui/compat/private/gradient.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/point.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/compat/private/region.hpp>
#include <libngui/compat/private/shape.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/text/font.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ngui::compat {

// Specification 17.1.
inline gfx::Rect from_rect(Rect rect) {
  return {rect.left, rect.top, rect.right + 1, rect.bottom + 1};
}

// The other way: a half-open rectangle as Haiku's inclusive one.
inline Rect to_rect(const gfx::Rect& rect) {
  return {rect.x0, rect.y0, rect.x1 - 1, rect.y1 - 1};
}

inline gfx::Point pixel_center(Point point) {
  return {point.x + 0.5F, point.y + 0.5F};
}

class CompatView {
 public:
  explicit CompatView(look::DrawContext& context);
  ~CompatView();

  CompatView(const CompatView&) = delete;
  CompatView& operator=(const CompatView&) = delete;
  CompatView(CompatView&&) = delete;
  CompatView& operator=(CompatView&&) = delete;

  // Colors

  void set_high_color(RgbColor color);
  void set_high_color(std::uint8_t r, std::uint8_t g, std::uint8_t b,
                      std::uint8_t a = 255);
  [[nodiscard]] RgbColor high_color() const;
  void set_low_color(RgbColor color);
  void set_low_color(std::uint8_t r, std::uint8_t g, std::uint8_t b,
                     std::uint8_t a = 255);
  [[nodiscard]] RgbColor low_color() const;
  [[nodiscard]] RgbColor ui_color(look::ColorRole which) const;

  // State

  void push_state();
  void pop_state();
  void set_pen_size(float size);
  [[nodiscard]] float pen_size() const;
  void set_line_mode(gfx::Paint::Cap cap, gfx::Paint::Join join,
                     float miter_limit = 10.0F);
  void set_drawing_mode(compat::DrawingMode mode);
  [[nodiscard]] compat::DrawingMode drawing_mode() const;
  void move_pen_to(Point point);
  [[nodiscard]] Point pen_location() const;
  void set_font(const Font* font);
  void set_font(const Font* font, text::FontModeFlags mask);
  void set_blending_mode(SourceAlpha source, AlphaFunction function);
  [[nodiscard]] Font font() const;
  [[nodiscard]] CompatViewFlags flags() const;
  void set_flags(CompatViewFlags flags);

  // Clipping

  void clip_to_rect(Rect rect);
  void clip_to_inverse_rect(Rect rect);

  // Drawing

  void fill_rect(Rect rect, Pattern pattern = Pattern::solid_high);
  void fill_rect(Rect rect, const GradientLinear& gradient);
  void stroke_rect(Rect rect, Pattern pattern = Pattern::solid_high);
  void stroke_line(Point start, Point end,
                   Pattern pattern = Pattern::solid_high);
  void stroke_line(Point end, Pattern pattern = Pattern::solid_high);
  void begin_line_array(std::int32_t count);
  void add_line(Point start, Point end, RgbColor color);
  void end_line_array();
  void fill_triangle(Point p1, Point p2, Point p3,
                     Pattern pattern = Pattern::solid_high);
  void stroke_triangle(Point p1, Point p2, Point p3,
                       Pattern pattern = Pattern::solid_high);
  void fill_ellipse(Rect rect, Pattern pattern = Pattern::solid_high);
  void fill_ellipse(Rect rect, const GradientLinear& gradient);
  void stroke_ellipse(Rect rect, Pattern pattern = Pattern::solid_high);
  void stroke_arc(Rect rect, float start_angle, float arc_angle,
                  Pattern pattern = Pattern::solid_high);
  void fill_region(const Region* region, Pattern pattern = Pattern::solid_high);
  void stroke_round_rect(Rect rect, float x_radius, float y_radius,
                         Pattern pattern = Pattern::solid_high);
  void stroke_shape(const Shape* shape, Pattern pattern = Pattern::solid_high);
  void fill_shape(const Shape* shape, Pattern pattern = Pattern::solid_high);
  void fill_shape(const Shape* shape, const GradientLinear& gradient);
  void draw_string(const char* string, Point where);
  float string_width(const char* string) const;
  void draw_bitmap(gfx::ImageHandle bitmap, Point where);
  void draw_bitmap(const Bitmap* bitmap, Point where);

 private:
  struct State {
    RgbColor high;
    RgbColor low;
    float pen_size;
    gfx::Paint::Cap cap;
    gfx::Paint::Join join;
    compat::DrawingMode mode;
    Point pen;
    Font font;
  };

  [[nodiscard]] gfx::Paint make_paint(Pattern pattern) const;
  [[nodiscard]] std::optional<gfx::Paint> make_paint(
      const GradientLinear& gradient, Point start, Point end) const;
  void draw_shape(const Shape* shape, bool fill, const gfx::Paint& paint);
  [[nodiscard]] Point align(Point point) const;
  [[nodiscard]] Rect align(Rect rect) const;

  look::DrawContext& context_;
  State state_;
  std::vector<State> stack_;
  std::vector<gfx::Line> line_array_;
  bool in_line_array_ = false;
  CompatViewFlags flags_;
  int canvas_saves_ = 0;
};

}  // namespace ngui::compat
