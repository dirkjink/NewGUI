/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/compat/private/compat_view.hpp>

#include <libngui/compat/private/bitmap.hpp>
#include <libngui/compat/private/gradient.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/compat/private/region.hpp>
#include <libngui/compat/private/shape.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/image_registry.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/region.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <vector>

namespace ngui::compat {

CompatView::CompatView(look::DrawContext& context)
    : context_(context),
      // BView's defaults: black on white, pen size 1, B_OP_COPY, butt caps
      // and miter joins.
      state_{.high = {.red = 0, .green = 0, .blue = 0, .alpha = 255},
             .low = {.red = 255, .green = 255, .blue = 255, .alpha = 255},
             .pen_size = 1.0F,
             .cap = gfx::Paint::Cap::butt,
             .join = gfx::Paint::Join::miter,
             .mode = DrawingMode::copy,
             .pen = Point(0, 0),
             // the view's font (BView::SetFont()), else the plain one
             .font = context.font != nullptr
                         ? Font(context.text, context.font->spec())
                         : Font(context.text)} {}

CompatView::~CompatView() {
  // Every PushState() without a PopState() still has its Save() open.
  while (canvas_saves_ > 0) {
    context_.canvas.restore();
    canvas_saves_--;
  }
}

void CompatView::set_high_color(RgbColor color) { state_.high = color; }

void CompatView::set_high_color(std::uint8_t r, std::uint8_t g, std::uint8_t b,
                                std::uint8_t a) {
  state_.high = {.red = r, .green = g, .blue = b, .alpha = a};
}

RgbColor CompatView::high_color() const { return state_.high; }

void CompatView::set_low_color(RgbColor color) { state_.low = color; }

void CompatView::set_low_color(std::uint8_t r, std::uint8_t g, std::uint8_t b,
                               std::uint8_t a) {
  state_.low = {.red = r, .green = g, .blue = b, .alpha = a};
}

RgbColor CompatView::low_color() const { return state_.low; }

RgbColor CompatView::ui_color(look::ColorRole which) const {
  return to_rgb_color(context_.palette.get(which));
}

void CompatView::push_state() {
  // Save()/Restore() for translation and clip, plus the layer's own state
  // (specification 17.2).
  stack_.push_back(state_);
  context_.canvas.save();
  canvas_saves_++;
}

void CompatView::pop_state() {
  if (stack_.empty()) {
    return;
  }
  state_ = stack_.back();
  stack_.pop_back();
  context_.canvas.restore();
  canvas_saves_--;
}

void CompatView::set_pen_size(float size) { state_.pen_size = size; }

float CompatView::pen_size() const { return state_.pen_size; }

void CompatView::set_line_mode(gfx::Paint::Cap cap, gfx::Paint::Join join,
                               float /*miter_limit*/) {
  state_.cap = cap;
  state_.join = join;
}

void CompatView::set_drawing_mode(DrawingMode mode) {
  // Everything is SrcOver (specification 4.3); B_OP_INVERT has no
  // counterpart in the core profile (16).
#ifndef NDEBUG
  if (mode == DrawingMode::invert) {
    std::fprintf(stderr,
                 "ngui::compat::CompatView: B_OP_INVERT is not supported\n");
  }
#endif
  state_.mode = mode;
}

DrawingMode CompatView::drawing_mode() const { return state_.mode; }

void CompatView::move_pen_to(Point point) { state_.pen = point; }

Point CompatView::pen_location() const { return state_.pen; }

void CompatView::set_font(const Font* font) {
  if (font != nullptr) {
    state_.font = *font;
  }
}

void CompatView::set_font(const Font* font, text::FontModeFlags /* mask*/) {
  // the ported code passes a font it took from GetFont()
  set_font(font);
}

void CompatView::set_blending_mode(SourceAlpha /* source*/,
                                   AlphaFunction /* function*/) {
  // Everything is SrcOver with the color's alpha (specification 4.3):
  // B_CONSTANT_ALPHA with B_ALPHA_OVERLAY, as the looks use it.
}

void CompatView::get_font(Font* font) const {
  if (font != nullptr) {
    *font = state_.font;
  }
}

CompatViewFlags CompatView::flags() const { return flags_; }

void CompatView::set_flags(CompatViewFlags flags) { flags_ = flags; }

Point CompatView::align(Point point) const {
  // Haiku truncates in screen coordinates, (int) of positive values; with
  // a translation by whole pixels that is floor() in view coordinates.
  if (flags_.has(CompatViewFlag::subpixel_precise)) {
    return point;
  }
  return {std::floor(point.x), std::floor(point.y)};
}

Rect CompatView::align(Rect rect) const {
  if (flags_.has(CompatViewFlag::subpixel_precise)) {
    return rect;
  }
  return {std::floor(rect.left), std::floor(rect.top), std::floor(rect.right),
          std::floor(rect.bottom)};
}

void CompatView::clip_to_rect(Rect rect) {
  context_.canvas.clip_rect(from_rect(rect));
}

void CompatView::clip_to_inverse_rect(Rect rect) {
  context_.canvas.clip_out_rect(from_rect(rect));
}

gfx::Paint CompatView::make_paint(Pattern pattern) const {
  gfx::Paint paint;
  paint.color =
      to_color(pattern == Pattern::solid_low ? state_.low : state_.high);
  paint.stroke_width = state_.pen_size;
  paint.cap = state_.cap;
  paint.join = state_.join;
  return paint;
}

void CompatView::fill_rect(Rect rect, Pattern pattern) {
  context_.canvas.fill_rect(from_rect(align(rect)), make_paint(pattern));
}

// The stops as offsets 0 to 1 from \a start to \a end; nullopt without
// stops. One stop fills with its color; the Canvas takes up to four, more
// are dropped with a warning in debug builds.
std::optional<gfx::Paint> CompatView::make_paint(const GradientLinear& gradient,
                                                 Point start, Point end) const {
  const std::vector<GradientLinear::ColorStop>& color_stops =
      gradient.color_stops();
  if (color_stops.empty()) {
    return std::nullopt;
  }
  gfx::Paint paint = make_paint(Pattern::solid_high);
  if (color_stops.size() == 1) {
    paint.color = to_color(color_stops.front().color);
    return paint;
  }
#ifndef NDEBUG
  if (color_stops.size() > 4) {
    std::fprintf(stderr,
                 "ngui::compat::CompatView: a gradient with more than four "
                 "stops is cut to four\n");
  }
#endif
  std::vector<gfx::GradientStop> stops;
  for (const GradientLinear::ColorStop& stop : color_stops) {
    if (stops.size() == 4) {
      break;
    }
    stops.push_back({stop.offset / 255.0F, to_color(stop.color)});
  }
  auto linear =
      gfx::LinearGradient::create({start.x, start.y}, {end.x, end.y}, stops);
  if (!linear.has_value()) {
    return std::nullopt;
  }
  paint.gradient = *linear;
  return paint;
}

void CompatView::fill_rect(Rect rect, const GradientLinear& gradient) {
  // Haiku's Painter::FillRect() with a gradient always rounds the corners
  // down, B_SUBPIXEL_PRECISE or not.
  const Rect aligned(std::floor(std::min(rect.left, rect.right)),
                     std::floor(std::min(rect.top, rect.bottom)),
                     std::floor(std::max(rect.left, rect.right)),
                     std::floor(std::max(rect.top, rect.bottom)));
  Point start = gradient.start();
  Point end = gradient.end();
  if (start.x == end.x && start.y <= end.y) {
    // Painter::FillRectVerticalGradient(): one color per row, from the
    // row of the start to the row of the end, both included, with the
    // end color in the last row; a linear gradient sampled at pixel
    // centers matches that from half a pixel above the start row to
    // half a pixel below the end row.
    start.y = std::trunc(start.y) - 0.5F;
    end.y = std::trunc(end.y) + 0.5F;
  }
  if (const std::optional<gfx::Paint> paint =
          make_paint(gradient, start, end)) {
    context_.canvas.fill_rect(from_rect(aligned), *paint);
  }
}

void CompatView::stroke_rect(Rect rect, Pattern pattern) {
  context_.canvas.stroke_rect(from_rect(align(rect)), make_paint(pattern));
}

void CompatView::stroke_line(Point start, Point end, Pattern pattern) {
  // A line through the pixel centers with square caps covers the end
  // pixels as Haiku does (specification 17.2, rule A3).
  const gfx::Paint paint = make_paint(pattern);
  const std::array<gfx::Line, 1> line = {{{.p0 = pixel_center(align(start)),
                                           .p1 = pixel_center(align(end)),
                                           .color = paint.color}}};
  context_.canvas.draw_lines(line, state_.pen_size, gfx::Paint::Cap::square);
  state_.pen = end;
}

void CompatView::stroke_line(Point end, Pattern pattern) {
  stroke_line(state_.pen, end, pattern);
}

void CompatView::begin_line_array(std::int32_t count) {
  line_array_.clear();
  if (count > 0) {
    line_array_.reserve(static_cast<std::size_t>(count));
  }
  in_line_array_ = true;
}

void CompatView::add_line(Point start, Point end, RgbColor color) {
  if (!in_line_array_) {
    return;
  }
  line_array_.push_back(
      {pixel_center(align(start)), pixel_center(align(end)), to_color(color)});
}

void CompatView::end_line_array() {
  // The collected lines as one DrawLines(…, 1, Cap::Square)
  // (specification 17.2).
  if (in_line_array_ && !line_array_.empty()) {
    context_.canvas.draw_lines(line_array_, 1, gfx::Paint::Cap::square);
  }
  line_array_.clear();
  in_line_array_ = false;
}

void CompatView::fill_triangle(Point p1, Point p2, Point p3, Pattern pattern) {
  const std::array<gfx::Point, 3> points = {pixel_center(align(p1)),
                                            pixel_center(align(p2)),
                                            pixel_center(align(p3))};
  context_.canvas.fill_convex_polygon(points, make_paint(pattern));
}

void CompatView::stroke_triangle(Point p1, Point p2, Point p3,
                                 Pattern pattern) {
  const std::array<gfx::Point, 3> points = {pixel_center(align(p1)),
                                            pixel_center(align(p2)),
                                            pixel_center(align(p3))};
  context_.canvas.stroke_polyline(points, true, make_paint(pattern));
}

void CompatView::fill_ellipse(Rect rect, Pattern pattern) {
  context_.canvas.fill_ellipse(from_rect(rect), make_paint(pattern));
}

void CompatView::stroke_ellipse(Rect rect, Pattern pattern) {
  context_.canvas.stroke_arc(from_rect(rect), 0, 360, make_paint(pattern));
}

void CompatView::stroke_arc(Rect rect, float start_angle, float arc_angle,
                            Pattern pattern) {
  // Haiku's angles run counterclockwise, the Canvas's clockwise
  // (specification 17.2).
  context_.canvas.stroke_arc(from_rect(rect), -start_angle, -arc_angle,
                             make_paint(pattern));
}

void CompatView::fill_ellipse(Rect rect, const GradientLinear& gradient) {
  // AGG samples gradients at pixel centers, as the Canvas does.
  if (const std::optional<gfx::Paint> paint =
          make_paint(gradient, gradient.start(), gradient.end())) {
    context_.canvas.fill_ellipse(from_rect(rect), *paint);
  }
}

void CompatView::stroke_round_rect(Rect rect, float x_radius,
                                   float /* yRadius*/, Pattern pattern) {
  // Haiku strokes centered on the corners, rounded down and moved to the
  // pixel centers for an odd pen size, with the radius at the middle of
  // the stroke (Painter::StrokeRoundRect()); the Canvas strokes inside
  // the outer edge, which lies half the pen size further out. The ported
  // looks pass the same radius twice.
  const float pen_size = state_.pen_size;
  const float offset = std::fmod(pen_size, 2.0F) != 0 ? 0.5F : 0.0F;
  const Rect aligned = align(rect);
  const float half = pen_size / 2;
  const gfx::Rect outer{
      aligned.left + offset - half, aligned.top + offset - half,
      aligned.right + offset + half, aligned.bottom + offset + half};
  const float radius = x_radius + half;
  context_.canvas.stroke_rrect(
      {.rect = outer,
       .radii = {.tl = radius, .tr = radius, .br = radius, .bl = radius}},
      make_paint(pattern));
}

// Shapes are offset by the pen location and not rounded (Haiku's
// ServerWindow and Painter::DrawShape()); lines only (specification 17.2):
// a figure is stroked as a polyline, filled as a convex polygon.
void CompatView::draw_shape(const Shape* shape, bool fill,
                            const gfx::Paint& paint) {
  if (shape == nullptr) {
    return;
  }
  std::vector<gfx::Point> points;
  for (const Shape::Figure& figure : shape->figures()) {
    points.clear();
    for (const Point& point : figure.points) {
      points.emplace_back(point.x + state_.pen.x, point.y + state_.pen.y);
    }
    if (fill && points.size() >= 3) {
      context_.canvas.fill_convex_polygon(points, paint);
    } else if (!fill && points.size() >= 2) {
      context_.canvas.stroke_polyline(points, figure.closed, paint);
    }
  }
}

void CompatView::stroke_shape(const Shape* shape, Pattern pattern) {
  draw_shape(shape, false, make_paint(pattern));
}

void CompatView::fill_shape(const Shape* shape, Pattern pattern) {
  draw_shape(shape, true, make_paint(pattern));
}

void CompatView::fill_shape(const Shape* shape,
                            const GradientLinear& gradient) {
  // The gradient lies in view coordinates; only the shape moves with the
  // pen.
  if (const std::optional<gfx::Paint> paint =
          make_paint(gradient, gradient.start(), gradient.end())) {
    draw_shape(shape, true, *paint);
  }
}

void CompatView::fill_region(const Region* region, Pattern pattern) {
  if (region == nullptr) {
    return;
  }
  const gfx::Paint paint = make_paint(pattern);
  const gfx::Region& rects = region->region();
  for (std::int32_t i = 0; i < rects.count_rects(); i++) {
    context_.canvas.fill_rect(rects.rect_at(i).to_rect(), paint);
  }
}

void CompatView::draw_string(const char* string, Point where) {
  if (string == nullptr || string[0] == '\0') {
    return;
  }
  // Shaped by the text subsystem, scaled to the size of the current font,
  // drawn at the baseline point \a where (specification 17.2).
  text::ShapedText shaped = state_.font.shape(string);
  // Haiku's false bold, in pixels of the view (extended profile)
  shaped.false_bold_width = state_.font.false_bold_width();
  shaped.draw(context_.canvas, {where.x, where.y},
              make_paint(Pattern::solid_high));
  state_.pen = Point(where.x + shaped.advance, where.y);
}

float CompatView::string_width(const char* string) const {
  return state_.font.string_width(string);
}

void CompatView::draw_bitmap(gfx::ImageHandle bitmap, Point where) {
  // The whole bitmap with its left top corner at \a where.
  const std::optional<gfx::Size> size =
      gfx::ImageRegistry::get_default().pixel_size(bitmap);
  if (!size.has_value()) {
    return;
  }
  context_.canvas.draw_image(
      bitmap, {0, 0, size->w, size->h},
      {where.x, where.y, where.x + size->w, where.y + size->h});
}

void CompatView::draw_bitmap(const Bitmap* bitmap, Point where) {
  if (bitmap != nullptr) {
    draw_bitmap(bitmap->handle(), where);
  }
}

}  // namespace ngui::compat
