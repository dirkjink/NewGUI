/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/private/display_list_builder.hpp>

#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/image_registry.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/region.hpp>
#include <libngui/gfx/rrect.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <span>
#include <utility>
#include <vector>

namespace ngui::gfx {

PaintRecord PaintRecord::from(const Paint& paint) {
  // Value-initialized, so that everything not set below, including the
  // unused gradient stops, is zero and the binary form is canonical.
  PaintRecord record = {};
  record.color = paint.color;
  record.stroke_width = paint.stroke_width;
  record.cap = static_cast<std::uint8_t>(paint.cap);
  record.join = static_cast<std::uint8_t>(paint.join);
  record.antialias = paint.antialias ? 1 : 0;
  if (paint.gradient.has_value()) {
    const LinearGradient& gradient = *paint.gradient;
    record.has_gradient = 1;
    record.gradient.p0 = gradient.p0;
    record.gradient.p1 = gradient.p1;
    record.gradient.count = gradient.count;
    const std::span<const GradientStop> stops = gradient.used_stops();
    std::ranges::copy(stops, record.gradient.stops.begin());
  }
  return record;
}

Paint PaintRecord::to_paint() const {
  Paint paint;
  paint.color = color;
  paint.stroke_width = stroke_width;
  paint.cap = static_cast<Paint::Cap>(cap);
  paint.join = static_cast<Paint::Join>(join);
  paint.antialias = antialias != 0;
  if (has_gradient != 0) {
    LinearGradient result = {.p0 = gradient.p0,
                             .p1 = gradient.p1,
                             .stops = {},
                             .count = static_cast<std::uint8_t>(
                                 std::min<std::uint32_t>(gradient.count, 255))};
    std::ranges::copy(gradient.stops, result.stops.begin());
    paint.gradient = result;
  }
  return paint;
}

}  // namespace ngui::gfx

namespace ngui::gfx::details {

namespace {

constexpr std::size_t padded(std::size_t size) {
  return (size + 3) & ~static_cast<std::size_t>(3);
}

template <typename T>
void add_unique(std::vector<T>& list, const T& value) {
  if (std::ranges::find(list, value) == list.end()) {
    list.push_back(value);
  }
}

}  // namespace

DisplayListBuilder::DisplayListBuilder(const Rect& bounds)
    // DisplayList's constructor is private: std::make_unique cannot call it
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    : list_(new DisplayList()) {
  list_->bounds_ = bounds;
  list_->clip_starts_.push_back(0);
  list_->clip_shape_starts_.push_back(0);
}

std::uint32_t DisplayListBuilder::add_clip(const Region& clip,
                                           std::span<const RRect> shapes) {
  std::vector<IntRect> rects;
  rects.reserve(static_cast<std::size_t>(clip.count_rects()));
  for (std::int32_t i = 0; i < clip.count_rects(); i++) {
    rects.push_back(clip.rect_at(i));
  }

  const std::size_t count = list_->clip_starts_.size() - 1;
  if (count > 0) {
    const std::span<const IntRect> previous =
        list_->clip(static_cast<std::uint32_t>(count - 1));
    const std::span<const RRect> previous_shapes =
        list_->clip_shapes(static_cast<std::uint32_t>(count - 1));
    if (std::ranges::equal(previous, rects) &&
        std::ranges::equal(previous_shapes, shapes)) {
      return static_cast<std::uint32_t>(count - 1);
    }
  }

  list_->clip_rects_.insert(list_->clip_rects_.end(), rects.begin(),
                            rects.end());
  list_->clip_starts_.push_back(
      static_cast<std::uint32_t>(list_->clip_rects_.size()));
  list_->clip_shapes_.insert(list_->clip_shapes_.end(), shapes.begin(),
                             shapes.end());
  list_->clip_shape_starts_.push_back(
      static_cast<std::uint32_t>(list_->clip_shapes_.size()));
  return static_cast<std::uint32_t>(count);
}

void DisplayListBuilder::fill_rect(std::uint32_t clip, const Rect& rect,
                                   const Paint& paint) {
  begin_op(OpCode::fill_rect, clip,
           RectRecord{.rect = rect, .paint = PaintRecord::from(paint)}, 0);
}

void DisplayListBuilder::fill_rrect(std::uint32_t clip, const RRect& rrect,
                                    const Paint& paint) {
  begin_op(OpCode::fill_rrect, clip,
           RRectRecord{.rrect = rrect, .paint = PaintRecord::from(paint)}, 0);
}

void DisplayListBuilder::fill_ring(std::uint32_t clip, const RRect& outer,
                                   const RRect& inner, const Paint& paint) {
  begin_op(
      OpCode::fill_ring, clip,
      RingRecord{
          .outer = outer, .inner = inner, .paint = PaintRecord::from(paint)},
      0);
}

void DisplayListBuilder::fill_ellipse(std::uint32_t clip, const Rect& rect,
                                      const Paint& paint) {
  begin_op(OpCode::fill_ellipse, clip,
           RectRecord{.rect = rect, .paint = PaintRecord::from(paint)}, 0);
}

void DisplayListBuilder::fill_convex_polygon(std::uint32_t clip,
                                             std::span<const Point> points,
                                             const Paint& paint) {
  const PointsRecord record = {
      .paint = PaintRecord::from(paint),
      .count = static_cast<std::uint32_t>(points.size()),
      .closed = 0};
  const std::size_t offset =
      begin_op(OpCode::fill_convex_polygon, clip, record, points.size_bytes());
  write(offset, points.data(), points.size_bytes());
}

void DisplayListBuilder::stroke_rect(std::uint32_t clip, const Rect& rect,
                                     const Paint& paint) {
  begin_op(OpCode::stroke_rect, clip,
           RectRecord{.rect = rect, .paint = PaintRecord::from(paint)}, 0);
}

void DisplayListBuilder::stroke_rrect(std::uint32_t clip, const RRect& rrect,
                                      const Paint& paint) {
  begin_op(OpCode::stroke_rrect, clip,
           RRectRecord{.rrect = rrect, .paint = PaintRecord::from(paint)}, 0);
}

void DisplayListBuilder::stroke_polyline(std::uint32_t clip,
                                         std::span<const Point> points,
                                         bool closed, const Paint& paint) {
  const PointsRecord record = {
      .paint = PaintRecord::from(paint),
      .count = static_cast<std::uint32_t>(points.size()),
      .closed = closed ? 1U : 0U};
  const std::size_t offset =
      begin_op(OpCode::stroke_polyline, clip, record, points.size_bytes());
  write(offset, points.data(), points.size_bytes());
}

void DisplayListBuilder::draw_path(OpCode code, std::uint32_t clip,
                                   const Path& path, const Paint& paint) {
  // The verbs as bytes, padded with zeros to a multiple of 4, then the
  // points.
  const std::span<const PathVerb> verbs = path.verbs();
  const std::span<const Point> points = path.points();
  const std::size_t verb_bytes =
      (verbs.size() + 3) & ~static_cast<std::size_t>(3);
  const PathRecord record = {
      .paint = PaintRecord::from(paint),
      .verb_count = static_cast<std::uint32_t>(verbs.size()),
      .point_count = static_cast<std::uint32_t>(points.size()),
      .fill_rule = code == OpCode::fill_path
                       ? static_cast<std::uint8_t>(path.fill_rule())
                       : static_cast<std::uint8_t>(0),
      .reserved = {0, 0, 0}};
  const std::size_t offset =
      begin_op(code, clip, record, verb_bytes + points.size_bytes());
  std::vector<std::uint8_t> bytes(verb_bytes, 0);
  for (std::size_t i = 0; i < verbs.size(); i++) {
    bytes[i] = static_cast<std::uint8_t>(verbs[i]);
  }
  write(offset, bytes.data(), bytes.size());
  write(offset + verb_bytes, points.data(), points.size_bytes());
}

void DisplayListBuilder::stroke_arc(std::uint32_t clip, const Rect& oval,
                                    float start_deg, float sweep_deg,
                                    const Paint& paint) {
  begin_op(OpCode::stroke_arc, clip,
           ArcRecord{.oval = oval,
                     .start_deg = start_deg,
                     .sweep_deg = sweep_deg,
                     .paint = PaintRecord::from(paint)},
           0);
}

void DisplayListBuilder::draw_lines(std::uint32_t clip,
                                    std::span<const Line> lines, float width,
                                    Paint::Cap cap) {
  const LinesRecord record = {
      .width = width,
      .cap = static_cast<std::uint8_t>(cap),
      .reserved = {0, 0, 0},
      .count = static_cast<std::uint32_t>(lines.size())};
  const std::size_t offset =
      begin_op(OpCode::draw_lines, clip, record, lines.size_bytes());
  write(offset, lines.data(), lines.size_bytes());
}

void DisplayListBuilder::draw_image(std::uint32_t clip, ImageHandle image,
                                    const Rect& src, const Rect& dst,
                                    float alpha) {
  begin_op(OpCode::draw_image, clip,
           ImageRecord{.image = image, .alpha = alpha, .src = src, .dst = dst},
           0);
  if (std::ranges::find(list_->images_, image) != list_->images_.end()) {
    return;
  }
  list_->images_.push_back(image);
  // Held from its first use on (specification 9), not from finish() on: its
  // owner may let go of it right after drawing. Only an image the registry
  // knows; another is left out by the backends.
  if (ImageRegistry::get_default().retain(image).has_value()) {
    list_->retained_images_.push_back(image);
  }
}

void DisplayListBuilder::draw_glyph_run(std::uint32_t clip, const GlyphRun& run,
                                        Point origin, const Color& color,
                                        QuarterTurn turn) {
  const GlyphRunRecord record = {
      .font = run.font,
      .size_px = run.size_px,
      .origin = origin,
      .color = color,
      .glyph_count = static_cast<std::uint32_t>(run.glyphs.size()),
      .cluster_count = static_cast<std::uint32_t>(run.clusters.size()),
      .text_bytes = static_cast<std::uint32_t>(run.text.size())};
  const std::size_t trailing =
      run.glyphs.size_bytes() + run.positions.size_bytes() +
      run.clusters.size_bytes() + padded(run.text.size());
  // the false bold width in 1/16 pixels above the turn (extended profile)
  const auto bold = static_cast<std::uint16_t>(
      std::clamp(std::lround(run.false_bold_width * 16.0F), 0L, 0x3fffL));
  std::size_t offset = begin_op(
      OpCode::draw_glyph_run, clip, record, trailing,
      static_cast<std::uint16_t>(static_cast<std::uint16_t>(bold << 2) |
                                 static_cast<std::uint16_t>(turn)));
  write(offset, run.glyphs.data(), run.glyphs.size_bytes());
  offset += run.glyphs.size_bytes();
  write(offset, run.positions.data(), run.positions.size_bytes());
  offset += run.positions.size_bytes();
  write(offset, run.clusters.data(), run.clusters.size_bytes());
  offset += run.clusters.size_bytes();
  write(offset, run.text.data(), run.text.size());
  add_unique(list_->fonts_, run.font);
}

void DisplayListBuilder::draw_list(std::uint32_t clip,
                                   const DisplayListRef& child, Point offset) {
  std::vector<DisplayListRef>& children = list_->children_;
  auto found = std::ranges::find(children, child);
  if (found == children.end()) {
    found = children.insert(children.end(), child);
  }
  const auto index = static_cast<std::uint32_t>(found - children.begin());
  list_->depth_ = std::max(list_->depth_, child->depth_ + 1);
  begin_op(OpCode::draw_list, clip,
           ListRecord{.child = index, .offset = offset}, 0);
}

bool DisplayListBuilder::can_nest(const DisplayList& child) {
  return child.depth_ < DisplayList::max_depth;
}

DisplayListRef DisplayListBuilder::finish() {
  DisplayListRef result(std::move(list_));
  // DisplayList's constructor is private: std::make_unique cannot call it
  // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
  list_.reset(new DisplayList());
  list_->clip_starts_.push_back(0);
  list_->clip_shape_starts_.push_back(0);
  return result;
}

template <typename Record>
std::size_t DisplayListBuilder::begin_op(OpCode code, std::uint32_t clip,
                                         const Record& record,
                                         std::size_t trailing_bytes,
                                         std::uint16_t flags) {
  const std::size_t payload = sizeof(Record) + padded(trailing_bytes);
  const auto opcode = static_cast<std::uint16_t>(code);
  const auto size = static_cast<std::uint32_t>(payload);

  const std::size_t start = list_->ops_.size();
  // Zero-filled, so that the padding of the trailing data is zero.
  list_->ops_.resize(start + op_header_size + payload);
  write(start, &opcode, sizeof(opcode));
  write(start + 2, &flags, sizeof(flags));
  write(start + 4, &size, sizeof(size));
  write(start + 8, &clip, sizeof(clip));
  write(start + op_header_size, &record, sizeof(record));
  list_->op_count_++;
  return start + op_header_size + sizeof(Record);
}

void DisplayListBuilder::write(std::size_t offset, const void* data,
                               std::size_t size) {
  if (size > 0) {
    std::memcpy(std::span(list_->ops_).subspan(offset, size).data(), data,
                size);
  }
}

}  // namespace ngui::gfx::details
