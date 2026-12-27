// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/gfx/canvas.hpp>

#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/image_registry.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/private/display_list_builder.hpp>
#include <libngui/gfx/region.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/private/foundation/report_diagnostic.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <memory>
#include <span>
#include <utility>

namespace ngui::gfx {

namespace {

bool is_finite(const RRect& rrect) {
  return rrect.rect.is_finite() && std::isfinite(rrect.radii.tl) &&
         std::isfinite(rrect.radii.tr) && std::isfinite(rrect.radii.br) &&
         std::isfinite(rrect.radii.bl);
}

bool all_finite(std::span<const Point> points) {
  return std::ranges::all_of(
      points, [](const Point& point) { return point.is_finite(); });
}

#ifndef NDEBUG
// Whether the polygon turns in one direction only; collinear points count
// as convex. Debug builds only (specification 6.1).
bool is_convex(std::span<const Point> points) {
  int sign = 0;
  const std::size_t count = points.size();
  for (std::size_t i = 0; i < count; i++) {
    const Point a = points[i];
    const Point b = points[(i + 1) % count];
    const Point c = points[(i + 2) % count];
    const double cross =
        ((static_cast<double>(b.x) - a.x) * (static_cast<double>(c.y) - b.y)) -
        ((static_cast<double>(b.y) - a.y) * (static_cast<double>(c.x) - b.x));
    int turn = 0;
    if (cross > 0) {
      turn = 1;
    } else if (cross < 0) {
      turn = -1;
    }
    if (turn != 0) {
      if (sign != 0 && turn != sign) {
        return false;
      }
      sign = turn;
    }
  }
  return true;
}
#endif

// What DisplayList::deserialize() accepts for a glyph run (specification
// 10): one position per glyph, clusters empty or one per glyph, monotonic
// and inside the text.
bool is_valid_run(const GlyphRun& run) {
  if (run.glyphs.empty() || run.positions.size() != run.glyphs.size() ||
      !std::isfinite(run.size_px) || run.size_px <= 0 ||
      !all_finite(run.positions) || !std::isfinite(run.false_bold_width) ||
      run.false_bold_width < 0) {
    return false;
  }
  if (run.clusters.empty()) {
    return true;
  }
  if (run.clusters.size() != run.glyphs.size() || run.text.empty()) {
    return false;
  }
  const bool ascending = std::ranges::is_sorted(run.clusters);
  const bool descending =
      std::ranges::is_sorted(run.clusters, std::greater<>());
  return (ascending || descending) &&
         std::ranges::all_of(run.clusters, [&](std::uint32_t cluster) {
           return cluster < run.text.size();
         });
}

}  // namespace

Canvas::Canvas(const Rect& bounds)
    :  // Bounds that are not finite would make a list deserialize() rejects;
       // such a Canvas records into nothing.
      bounds_(bounds.is_finite() ? bounds : Rect{0, 0, 0, 0}),
      images_(&ImageRegistry::get_default()),
      builder_(
          std::make_unique<details::DisplayListBuilder>(bounds_, *images_)),
      state_{.translation = {0, 0},
             .clip = Region(IntRect::rounded_from(bounds_)),
             .clip_shapes = {},
             .text_turn = QuarterTurn::none,
             .text_pivot = {0, 0}} {}

Canvas::~Canvas() = default;

void Canvas::save() {
  if (builder_ == nullptr) {
    return;
  }
  stack_.push_back(state_);
}

void Canvas::restore() {
  assert(!stack_.empty() && "Canvas::restore() without a matching save()");
  if (builder_ == nullptr || stack_.empty()) {
    return;
  }
  state_ = std::move(stack_.back());
  stack_.pop_back();
}

void Canvas::set_text_turn(QuarterTurn turn, Point pivot) {
  const Point moved = translated(pivot);
  if (builder_ == nullptr ||
      !accept(moved.is_finite() && static_cast<std::uint8_t>(turn) <= 3,
              "set_text_turn()")) {
    return;
  }
  state_.text_turn = turn;
  state_.text_pivot = moved;
}

void Canvas::translate(float dx, float dy) {
  const Point moved = state_.translation + Point{dx, dy};
  // after finish() a call does nothing and counts nothing, as every other
  // state operation (API consistency analysis 2026-12-16T15-02-14, finding 64)
  if (builder_ == nullptr || !accept(moved.is_finite(), "translate()")) {
    return;
  }
  state_.translation = moved;
}

void Canvas::clip_rect(const Rect& rect) {
  const Rect moved = translated(rect);
  if (builder_ == nullptr || !accept(moved.is_finite(), "clip_rect()")) {
    return;
  }
  state_.clip.intersect_with(Region(IntRect::rounded_from(moved)));
}

void Canvas::clip_rrect(const RRect& rrect) {
  const RRect moved = translated(rrect);
  if (builder_ == nullptr || !accept(is_finite(moved), "clip_rrect()")) {
    return;
  }
  state_.clip.intersect_with(Region(IntRect::rounded_from(moved.rect)));
  if (!moved.rect.is_empty()) {
    state_.clip_shapes.push_back(moved.normalized());
  }
}

void Canvas::clip_out_rect(const Rect& rect) {
  const Rect moved = translated(rect);
  if (builder_ == nullptr || !accept(moved.is_finite(), "clip_out_rect()")) {
    return;
  }
  state_.clip.exclude(IntRect::rounded_from(moved));
}

void Canvas::fill_rect(const Rect& rect, const Paint& paint) {
  const Rect moved = translated(rect);
  const Paint moved_paint = translated(paint);
  if (!can_draw() ||
      !accept(moved.is_finite() && moved_paint.is_valid(), "fill_rect()") ||
      moved.is_empty()) {
    return;
  }
  builder_->fill_rect(clip(), moved, moved_paint);
}

void Canvas::fill_rrect(const RRect& rrect, const Paint& paint) {
  const RRect moved = translated(rrect);
  const Paint moved_paint = translated(paint);
  if (!can_draw() ||
      !accept(is_finite(moved) && moved_paint.is_valid(), "fill_rrect()") ||
      moved.rect.is_empty()) {
    return;
  }
  builder_->fill_rrect(clip(), moved.normalized(), moved_paint);
}

void Canvas::fill_ring(const RRect& outer, const RRect& inner,
                       const Paint& paint) {
  const RRect moved_outer = translated(outer);
  const RRect moved_inner = translated(inner);
  const Paint moved_paint = translated(paint);
  if (!can_draw() ||
      !accept(is_finite(moved_outer) && is_finite(moved_inner) &&
                  moved_paint.is_valid(),
              "FillRing") ||
      moved_outer.rect.is_empty()) {
    return;
  }
  builder_->fill_ring(clip(), moved_outer.normalized(),
                      moved_inner.normalized(), moved_paint);
}

void Canvas::fill_ellipse(const Rect& rect, const Paint& paint) {
  const Rect moved = translated(rect);
  const Paint moved_paint = translated(paint);
  if (!can_draw() ||
      !accept(moved.is_finite() && moved_paint.is_valid(), "fill_ellipse()") ||
      moved.is_empty()) {
    return;
  }
  builder_->fill_ellipse(clip(), moved, moved_paint);
}

void Canvas::fill_convex_polygon(std::span<const Point> points,
                                 const Paint& paint) {
  if (!can_draw()) {
    return;
  }
  scratch_points_.clear();
  for (const Point& point : points) {
    scratch_points_.push_back(translated(point));
  }
  const Paint moved_paint = translated(paint);
  if (!accept(points.size() >= 3 && all_finite(scratch_points_) &&
                  moved_paint.is_valid(),
              "FillConvexPolygon")) {
    return;
  }
#ifndef NDEBUG
  if (!is_convex(scratch_points_)) {
    ngui::details::report_diagnostic(
        "gfx::Canvas: FillConvexPolygon with a non-convex polygon");
  }
#endif
  builder_->fill_convex_polygon(clip(), scratch_points_, moved_paint);
}

void Canvas::fill_path(const Path& path, const Paint& paint) {
  if (!can_draw()) {
    return;
  }
  scratch_path_ = path;
  scratch_path_.offset_by(state_.translation.x, state_.translation.y);
  const Paint moved_paint = translated(paint);
  if (!accept(scratch_path_.is_finite() && moved_paint.is_valid(),
              "FillPath") ||
      scratch_path_.is_empty()) {
    return;
  }
  builder_->draw_path(OpCode::fill_path, clip(), scratch_path_, moved_paint);
}

void Canvas::stroke_path(const Path& path, const Paint& paint) {
  if (!can_draw()) {
    return;
  }
  scratch_path_ = path;
  scratch_path_.offset_by(state_.translation.x, state_.translation.y);
  const Paint moved_paint = translated(paint);
  if (!accept(scratch_path_.is_finite() && moved_paint.is_valid(),
              "StrokePath") ||
      scratch_path_.is_empty()) {
    return;
  }
  builder_->draw_path(OpCode::stroke_path, clip(), scratch_path_, moved_paint);
}

void Canvas::stroke_rect(const Rect& rect, const Paint& paint) {
  const Rect moved = translated(rect);
  const Paint moved_paint = translated(paint);
  if (!can_draw() ||
      !accept(moved.is_finite() && moved_paint.is_valid(), "stroke_rect()") ||
      moved.is_empty()) {
    return;
  }
  builder_->stroke_rect(clip(), moved, moved_paint);
}

void Canvas::stroke_rrect(const RRect& rrect, const Paint& paint) {
  const RRect moved = translated(rrect);
  const Paint moved_paint = translated(paint);
  if (!can_draw() ||
      !accept(is_finite(moved) && moved_paint.is_valid(), "stroke_rrect()") ||
      moved.rect.is_empty()) {
    return;
  }
  builder_->stroke_rrect(clip(), moved.normalized(), moved_paint);
}

void Canvas::stroke_polyline(std::span<const Point> points, bool closed,
                             const Paint& paint) {
  if (!can_draw()) {
    return;
  }
  scratch_points_.clear();
  for (const Point& point : points) {
    scratch_points_.push_back(translated(point));
  }
  const Paint moved_paint = translated(paint);
  if (!accept(points.size() >= 2 && all_finite(scratch_points_) &&
                  moved_paint.is_valid(),
              "StrokePolyline")) {
    return;
  }
  builder_->stroke_polyline(clip(), scratch_points_, closed, moved_paint);
}

void Canvas::stroke_arc(const Rect& oval, float start_deg, float sweep_deg,
                        const Paint& paint) {
  const Rect moved = translated(oval);
  const Paint moved_paint = translated(paint);
  if (!can_draw() ||
      !accept(moved.is_finite() && std::isfinite(start_deg) &&
                  std::isfinite(sweep_deg) && moved_paint.is_valid(),
              "StrokeArc") ||
      moved.is_empty()) {
    return;
  }
  builder_->stroke_arc(clip(), moved, start_deg, sweep_deg, moved_paint);
}

void Canvas::draw_lines(std::span<const Line> lines, float width,
                        Paint::Cap cap) {
  // no lines are empty input, as an empty Path: dropped, not counted (API
  // consistency analysis 2026-12-16T15-02-14, finding 64)
  if (!can_draw() || lines.empty()) {
    return;
  }
  scratch_lines_.clear();
  for (const Line& line : lines) {
    scratch_lines_.push_back({.p0 = translated(line.p0),
                              .p1 = translated(line.p1),
                              .color = line.color});
  }
  const bool valid = std::isfinite(width) && width >= 0 &&
                     cap <= Paint::Cap::square &&
                     std::ranges::all_of(scratch_lines_, [](const Line& line) {
                       return line.p0.is_finite() && line.p1.is_finite() &&
                              line.color.is_valid();
                     });
  if (!accept(valid, "draw_lines()")) {
    return;
  }
  builder_->draw_lines(clip(), scratch_lines_, width, cap);
}

void Canvas::draw_image(ImageHandle image, const Rect& src, const Rect& dst,
                        float alpha) {
  const Rect moved = translated(dst);
  if (!can_draw() ||
      !accept(image != 0 && src.is_finite() && moved.is_finite() &&
                  alpha >= 0 && alpha <= 1,
              "DrawImage") ||
      moved.is_empty() || src.is_empty()) {
    return;
  }
  builder_->draw_image(clip(), image, src, moved, alpha);
}

const ImageRegistry& Canvas::images() const { return *images_; }

void Canvas::draw_glyph_run(const GlyphRun& run, Point origin,
                            const Paint& paint) {
  const Point moved = translated(origin);
  if (!can_draw() ||
      !accept(moved.is_finite() && paint.color.is_valid() && is_valid_run(run),
              "draw_glyph_run()")) {
    return;
  }
  GlyphRun recorded = run;
  if (!record_glyph_text_) {
    recorded.text = {};
    recorded.clusters = {};
  }
  // turned: the origin around the pivot, the glyphs around the origin (by
  // the backends)
  const Point pivot = state_.text_pivot;
  const float dx = moved.x - pivot.x;
  const float dy = moved.y - pivot.y;
  Point turned = moved;
  switch (state_.text_turn) {
    case QuarterTurn::none:
      break;
    case QuarterTurn::clockwise:
      turned = {pivot.x - dy, pivot.y + dx};
      break;
    case QuarterTurn::half:
      turned = {pivot.x - dx, pivot.y - dy};
      break;
    case QuarterTurn::counterclockwise:
      turned = {pivot.x + dy, pivot.y - dx};
      break;
  }
  // far from the pivot the turned origin may be beyond float
  if (!accept(turned.is_finite(), "draw_glyph_run()")) {
    return;
  }
  builder_->draw_glyph_run(clip(), recorded, turned, paint.color,
                           state_.text_turn);
}

void Canvas::draw_list(const DisplayListRef& child, Point offset) {
  const Point moved = translated(offset);
  // A child that would nest the list deeper than every DisplayList may be
  // (DisplayList::max_depth) is dropped here, the one place that refuses it
  // when recording.
  if (!can_draw() || !accept(child != nullptr && moved.is_finite() &&
                                 details::DisplayListBuilder::can_nest(*child),
                             "DrawList")) {
    return;
  }
  builder_->draw_list(clip(), child, moved);
}

void Canvas::set_record_glyph_text(bool record) { record_glyph_text_ = record; }

DisplayListRef Canvas::finish() {
  if (builder_ == nullptr) {
    return nullptr;
  }
  stack_.clear();
  DisplayListRef list = builder_->finish();
  builder_.reset();
  return list;
}

std::uint32_t Canvas::discarded_operations() const { return discarded_; }

bool Canvas::accept(bool valid, const char* operation) {
  if (valid) {
    return true;
  }
  discarded_++;
#ifndef NDEBUG
  ngui::details::report_diagnostic(
      std::format("gfx::Canvas: {} with invalid arguments dropped", operation));
#else
  (void)operation;
#endif
  return false;
}

bool Canvas::can_draw() const {
  // After finish() nothing is recorded; under an empty clip nothing would
  // be visible (specification 7).
  return builder_ != nullptr && !state_.clip.is_empty();
}

std::uint32_t Canvas::clip() {
  return builder_->add_clip(state_.clip, state_.clip_shapes);
}

Point Canvas::translated(Point point) const {
  return point + state_.translation;
}

Rect Canvas::translated(const Rect& rect) const {
  return rect.offset_by_copy(state_.translation);
}

RRect Canvas::translated(const RRect& rrect) const {
  return {.rect = translated(rrect.rect), .radii = rrect.radii};
}

Paint Canvas::translated(const Paint& paint) const {
  Paint moved = paint;
  if (moved.gradient.has_value()) {
    moved.gradient->p0 = translated(moved.gradient->p0);
    moved.gradient->p1 = translated(moved.gradient->p1);
  }
  return moved;
}

}  // namespace ngui::gfx
