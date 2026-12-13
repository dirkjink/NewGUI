/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Haiku's names (CONVENTION.md, section N3).
// NOLINTBEGIN(readability-*,bugprone-reserved-identifier,modernize-*,misc-const-correctness)

#include <libngui/compat/private/bitmap.hpp>
#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/gradient.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/compat/private/region.hpp>
#include <libngui/compat/private/shape.hpp>
#include <libngui/compat/private/support_defs.hpp>

#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/region.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <optional>
#include <vector>

#include <libngui/gfx/image_registry.hpp>

namespace ngui::compat {

CompatView::CompatView(look::DrawContext& context)
    : fContext(context),
      // BView's defaults: black on white, pen size 1, B_OP_COPY, butt caps
      // and miter joins.
      fState{{0, 0, 0, 255},
             {255, 255, 255, 255},
             1.0f,
             gfx::Paint::Cap::butt,
             gfx::Paint::Join::miter,
             B_OP_COPY,
             BPoint(0, 0),
             // the view's font (BView::SetFont()), else the plain one
             context.font != nullptr ? BFont(context.text, context.font->spec())
                                     : BFont(context.text)} {}

CompatView::~CompatView() {
  // Every PushState() without a PopState() still has its Save() open.
  while (fCanvasSaves > 0) {
    fContext.canvas.restore();
    fCanvasSaves--;
  }
}

void CompatView::SetHighColor(rgb_color color) { fState.high = color; }

void CompatView::SetHighColor(uint8 r, uint8 g, uint8 b, uint8 a) {
  fState.high = {r, g, b, a};
}

rgb_color CompatView::HighColor() const { return fState.high; }

void CompatView::SetLowColor(rgb_color color) { fState.low = color; }

void CompatView::SetLowColor(uint8 r, uint8 g, uint8 b, uint8 a) {
  fState.low = {r, g, b, a};
}

rgb_color CompatView::LowColor() const { return fState.low; }

rgb_color CompatView::UiColor(color_which which) const {
  return ToRgbColor(fContext.palette.get(which));
}

void CompatView::PushState() {
  // Save()/Restore() for translation and clip, plus the layer's own state
  // (specification 17.2).
  fStack.push_back(fState);
  fContext.canvas.save();
  fCanvasSaves++;
}

void CompatView::PopState() {
  if (fStack.empty()) {
    return;
  }
  fState = fStack.back();
  fStack.pop_back();
  fContext.canvas.restore();
  fCanvasSaves--;
}

void CompatView::SetPenSize(float size) { fState.penSize = size; }

float CompatView::PenSize() const { return fState.penSize; }

void CompatView::SetLineMode(cap_mode cap, join_mode join, float) {
  fState.cap = cap == B_ROUND_CAP    ? gfx::Paint::Cap::round
               : cap == B_SQUARE_CAP ? gfx::Paint::Cap::square
                                     : gfx::Paint::Cap::butt;
  fState.join = join == B_ROUND_JOIN   ? gfx::Paint::Join::round
                : join == B_BEVEL_JOIN ? gfx::Paint::Join::bevel
                                       : gfx::Paint::Join::miter;
}

void CompatView::SetDrawingMode(drawing_mode mode) {
  // Everything is SrcOver (specification 4.3); B_OP_INVERT has no
  // counterpart in the core profile (16).
#ifndef NDEBUG
  if (mode == B_OP_INVERT) {
    std::fprintf(stderr,
                 "ngui::compat::CompatView: B_OP_INVERT is not supported\n");
  }
#endif
  fState.mode = mode;
}

drawing_mode CompatView::DrawingMode() const { return fState.mode; }

void CompatView::MovePenTo(BPoint point) { fState.pen = point; }

BPoint CompatView::PenLocation() const { return fState.pen; }

void CompatView::SetFont(const BFont* font) {
  if (font != nullptr) {
    fState.font = *font;
  }
}

void CompatView::SetFont(const BFont* font, uint32 /* mask*/) {
  // the ported code passes a font it took from GetFont()
  SetFont(font);
}

void CompatView::SetBlendingMode(source_alpha /* source*/,
                                 alpha_function /* function*/) {
  // Everything is SrcOver with the color's alpha (specification 4.3):
  // B_CONSTANT_ALPHA with B_ALPHA_OVERLAY, as the looks use it.
}

void CompatView::GetFont(BFont* font) const {
  if (font != nullptr) {
    *font = fState.font;
  }
}

uint32 CompatView::Flags() const { return fFlags; }

void CompatView::SetFlags(uint32 flags) { fFlags = flags; }

BPoint CompatView::_Align(BPoint point) const {
  // Haiku truncates in screen coordinates, (int) of positive values; with
  // a translation by whole pixels that is floor() in view coordinates.
  if ((fFlags & B_SUBPIXEL_PRECISE) != 0) {
    return point;
  }
  return BPoint(std::floor(point.x), std::floor(point.y));
}

BRect CompatView::_Align(BRect rect) const {
  if ((fFlags & B_SUBPIXEL_PRECISE) != 0) {
    return rect;
  }
  return BRect(std::floor(rect.left), std::floor(rect.top),
               std::floor(rect.right), std::floor(rect.bottom));
}

void CompatView::ClipToRect(BRect rect) {
  fContext.canvas.clip_rect(FromBRect(rect));
}

void CompatView::ClipToInverseRect(BRect rect) {
  fContext.canvas.clip_out_rect(FromBRect(rect));
}

gfx::Paint CompatView::_Paint(pattern_kind pattern) const {
  gfx::Paint paint;
  paint.color = ToColor(pattern == B_SOLID_LOW ? fState.low : fState.high);
  paint.stroke_width = fState.penSize;
  paint.cap = fState.cap;
  paint.join = fState.join;
  return paint;
}

void CompatView::FillRect(BRect rect, pattern_kind pattern) {
  fContext.canvas.fill_rect(FromBRect(_Align(rect)), _Paint(pattern));
}

// The stops as offsets 0 to 1 from \a start to \a end; nullopt without
// stops. One stop fills with its color; the Canvas takes up to four, more
// are dropped with a warning in debug builds.
std::optional<gfx::Paint> CompatView::_Paint(const BGradientLinear& gradient,
                                             BPoint start, BPoint end) const {
  const std::vector<BGradientLinear::ColorStop>& colorStops =
      gradient.ColorStops();
  if (colorStops.empty()) {
    return std::nullopt;
  }
  gfx::Paint paint = _Paint(B_SOLID_HIGH);
  if (colorStops.size() == 1) {
    paint.color = ToColor(colorStops.front().color);
    return paint;
  }
#ifndef NDEBUG
  if (colorStops.size() > 4) {
    std::fprintf(stderr,
                 "ngui::compat::CompatView: a gradient with more than four "
                 "stops is cut to four\n");
  }
#endif
  std::vector<gfx::GradientStop> stops;
  for (const BGradientLinear::ColorStop& stop : colorStops) {
    if (stops.size() == 4) {
      break;
    }
    stops.push_back({stop.offset / 255.0f, ToColor(stop.color)});
  }
  auto linear =
      gfx::LinearGradient::create({start.x, start.y}, {end.x, end.y}, stops);
  if (!linear.has_value()) {
    return std::nullopt;
  }
  paint.gradient = *linear;
  return paint;
}

void CompatView::FillRect(BRect rect, const BGradientLinear& gradient) {
  // Haiku's Painter::FillRect() with a gradient always rounds the corners
  // down, B_SUBPIXEL_PRECISE or not.
  const BRect aligned(std::floor(std::min(rect.left, rect.right)),
                      std::floor(std::min(rect.top, rect.bottom)),
                      std::floor(std::max(rect.left, rect.right)),
                      std::floor(std::max(rect.top, rect.bottom)));
  BPoint start = gradient.Start();
  BPoint end = gradient.End();
  if (start.x == end.x && start.y <= end.y) {
    // Painter::FillRectVerticalGradient(): one color per row, from the
    // row of the start to the row of the end, both included, with the
    // end color in the last row; a linear gradient sampled at pixel
    // centers matches that from half a pixel above the start row to
    // half a pixel below the end row.
    start.y = std::trunc(start.y) - 0.5f;
    end.y = std::trunc(end.y) + 0.5f;
  }
  if (const std::optional<gfx::Paint> paint = _Paint(gradient, start, end)) {
    fContext.canvas.fill_rect(FromBRect(aligned), *paint);
  }
}

void CompatView::StrokeRect(BRect rect, pattern_kind pattern) {
  fContext.canvas.stroke_rect(FromBRect(_Align(rect)), _Paint(pattern));
}

void CompatView::StrokeLine(BPoint start, BPoint end, pattern_kind pattern) {
  // A line through the pixel centers with square caps covers the end
  // pixels as Haiku does (specification 17.2, rule A3).
  const gfx::Paint paint = _Paint(pattern);
  const std::array<gfx::Line, 1> line = {
      {{PixelCenter(_Align(start)), PixelCenter(_Align(end)), paint.color}}};
  fContext.canvas.draw_lines(line, fState.penSize, gfx::Paint::Cap::square);
  fState.pen = end;
}

void CompatView::StrokeLine(BPoint end, pattern_kind pattern) {
  StrokeLine(fState.pen, end, pattern);
}

void CompatView::BeginLineArray(int32 count) {
  fLineArray.clear();
  if (count > 0) {
    fLineArray.reserve(static_cast<std::size_t>(count));
  }
  fInLineArray = true;
}

void CompatView::AddLine(BPoint start, BPoint end, rgb_color color) {
  if (!fInLineArray) {
    return;
  }
  fLineArray.push_back(
      {PixelCenter(_Align(start)), PixelCenter(_Align(end)), ToColor(color)});
}

void CompatView::EndLineArray() {
  // The collected lines as one DrawLines(…, 1, Cap::Square)
  // (specification 17.2).
  if (fInLineArray && !fLineArray.empty()) {
    fContext.canvas.draw_lines(fLineArray, 1, gfx::Paint::Cap::square);
  }
  fLineArray.clear();
  fInLineArray = false;
}

void CompatView::FillTriangle(BPoint p1, BPoint p2, BPoint p3,
                              pattern_kind pattern) {
  const std::array<gfx::Point, 3> points = {PixelCenter(_Align(p1)),
                                            PixelCenter(_Align(p2)),
                                            PixelCenter(_Align(p3))};
  fContext.canvas.fill_convex_polygon(points, _Paint(pattern));
}

void CompatView::StrokeTriangle(BPoint p1, BPoint p2, BPoint p3,
                                pattern_kind pattern) {
  const std::array<gfx::Point, 3> points = {PixelCenter(_Align(p1)),
                                            PixelCenter(_Align(p2)),
                                            PixelCenter(_Align(p3))};
  fContext.canvas.stroke_polyline(points, true, _Paint(pattern));
}

void CompatView::FillEllipse(BRect rect, pattern_kind pattern) {
  fContext.canvas.fill_ellipse(FromBRect(rect), _Paint(pattern));
}

void CompatView::StrokeEllipse(BRect rect, pattern_kind pattern) {
  fContext.canvas.stroke_arc(FromBRect(rect), 0, 360, _Paint(pattern));
}

void CompatView::StrokeArc(BRect rect, float startAngle, float arcAngle,
                           pattern_kind pattern) {
  // Haiku's angles run counterclockwise, the Canvas's clockwise
  // (specification 17.2).
  fContext.canvas.stroke_arc(FromBRect(rect), -startAngle, -arcAngle,
                             _Paint(pattern));
}

void CompatView::FillEllipse(BRect rect, const BGradientLinear& gradient) {
  // AGG samples gradients at pixel centers, as the Canvas does.
  if (const std::optional<gfx::Paint> paint =
          _Paint(gradient, gradient.Start(), gradient.End())) {
    fContext.canvas.fill_ellipse(FromBRect(rect), *paint);
  }
}

void CompatView::StrokeRoundRect(BRect rect, float xRadius, float /* yRadius*/,
                                 pattern_kind pattern) {
  // Haiku strokes centered on the corners, rounded down and moved to the
  // pixel centers for an odd pen size, with the radius at the middle of
  // the stroke (Painter::StrokeRoundRect()); the Canvas strokes inside
  // the outer edge, which lies half the pen size further out. The ported
  // looks pass the same radius twice.
  const float penSize = fState.penSize;
  const float offset = std::fmod(penSize, 2.0f) != 0 ? 0.5f : 0.0f;
  const BRect aligned = _Align(rect);
  const float half = penSize / 2;
  const gfx::Rect outer{
      aligned.left + offset - half, aligned.top + offset - half,
      aligned.right + offset + half, aligned.bottom + offset + half};
  const float radius = xRadius + half;
  fContext.canvas.stroke_rrect({outer, {radius, radius, radius, radius}},
                               _Paint(pattern));
}

// Shapes are offset by the pen location and not rounded (Haiku's
// ServerWindow and Painter::DrawShape()); lines only (specification 17.2):
// a figure is stroked as a polyline, filled as a convex polygon.
void CompatView::_DrawShape(const BShape* shape, bool fill,
                            const gfx::Paint& paint) {
  if (shape == nullptr) {
    return;
  }
  std::vector<gfx::Point> points;
  for (const BShape::Figure& figure : shape->Figures()) {
    points.clear();
    for (const BPoint& point : figure.points) {
      points.push_back({point.x + fState.pen.x, point.y + fState.pen.y});
    }
    if (fill && points.size() >= 3) {
      fContext.canvas.fill_convex_polygon(points, paint);
    } else if (!fill && points.size() >= 2) {
      fContext.canvas.stroke_polyline(points, figure.closed, paint);
    }
  }
}

void CompatView::StrokeShape(const BShape* shape, pattern_kind pattern) {
  _DrawShape(shape, false, _Paint(pattern));
}

void CompatView::FillShape(const BShape* shape, pattern_kind pattern) {
  _DrawShape(shape, true, _Paint(pattern));
}

void CompatView::FillShape(const BShape* shape,
                           const BGradientLinear& gradient) {
  // The gradient lies in view coordinates; only the shape moves with the
  // pen.
  if (const std::optional<gfx::Paint> paint =
          _Paint(gradient, gradient.Start(), gradient.End())) {
    _DrawShape(shape, true, *paint);
  }
}

void CompatView::FillRegion(const BRegion* region, pattern_kind pattern) {
  if (region == nullptr) {
    return;
  }
  const gfx::Paint paint = _Paint(pattern);
  const gfx::Region& rects = region->Region();
  for (int32 i = 0; i < rects.count_rects(); i++) {
    fContext.canvas.fill_rect(rects.rect_at(i).to_rect(), paint);
  }
}

void CompatView::DrawString(const char* string, BPoint where) {
  if (string == nullptr || string[0] == '\0') {
    return;
  }
  // Shaped by the text subsystem, scaled to the size of the current font,
  // drawn at the baseline point \a where (specification 17.2).
  text::ShapedText shaped = fState.font.Shape(string);
  // Haiku's false bold, in pixels of the view (extended profile)
  shaped.false_bold_width = fState.font.FalseBoldWidth();
  shaped.draw(fContext.canvas, {where.x, where.y}, _Paint(B_SOLID_HIGH));
  fState.pen = BPoint(where.x + shaped.advance, where.y);
}

float CompatView::StringWidth(const char* string) const {
  return fState.font.StringWidth(string);
}

void CompatView::DrawBitmap(gfx::ImageHandle bitmap, BPoint where) {
  // The whole bitmap with its left top corner at \a where.
  const std::optional<gfx::Size> size =
      gfx::ImageRegistry::get_default().pixel_size(bitmap);
  if (!size.has_value()) {
    return;
  }
  fContext.canvas.draw_image(
      bitmap, {0, 0, size->w, size->h},
      {where.x, where.y, where.x + size->w, where.y + size->h});
}

void CompatView::DrawBitmap(const BBitmap* bitmap, BPoint where) {
  if (bitmap != nullptr) {
    DrawBitmap(bitmap->Handle(), where);
  }
}

}  // namespace ngui::compat

// NOLINTEND(readability-*,bugprone-reserved-identifier,modernize-*,misc-const-correctness)
