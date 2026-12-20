/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/canvas.hpp>

#include "fuzz_target.hpp"
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>
#include <vector>

namespace {

using namespace ngui::gfx;

// Reads values from the input; missing bytes count as zero.
class Reader {
 public:
  explicit Reader(std::span<const std::uint8_t> data);

  [[nodiscard]] bool at_end() const;
  std::uint8_t byte();
  float next_float();
  Point next_point();
  Rect next_rect();
  Color next_color();
  Paint next_paint();

 private:
  std::span<const std::uint8_t> data_;
};

Reader::Reader(std::span<const std::uint8_t> data) : data_(data) {}

bool Reader::at_end() const { return data_.empty(); }

std::uint8_t Reader::byte() {
  if (data_.empty()) {
    return 0;
  }
  const std::uint8_t value = data_.front();
  data_ = data_.subspan(1);
  return value;
}

float Reader::next_float() {
  // Mostly small whole numbers, so that clips and rectangles overlap; now
  // and then raw bits, for NaN, infinity and extreme values.
  const std::uint8_t kind = byte();
  if (kind < 200) {
    return static_cast<float>(static_cast<int>(byte()) - 64) /
           static_cast<float>((kind % 4) + 1);
  }
  std::array<std::uint8_t, sizeof(float)> bytes = {byte(), byte(), byte(),
                                                   byte()};
  float value = 0.0F;
  std::memcpy(&value, bytes.data(), sizeof(value));
  return value;
}

Point Reader::next_point() {
  const float x = next_float();
  const float y = next_float();
  return {x, y};
}

Rect Reader::next_rect() {
  const float x0 = next_float();
  const float y0 = next_float();
  const float x1 = next_float();
  const float y1 = next_float();
  return {x0, y0, x1, y1};
}

Color Reader::next_color() {
  // Byte / 200 also gives values above 1, which are invalid on purpose.
  const float r = static_cast<float>(byte()) / 200.0F;
  const float g = static_cast<float>(byte()) / 200.0F;
  const float b = static_cast<float>(byte()) / 200.0F;
  const float a = static_cast<float>(byte()) / 200.0F;
  return {r, g, b, a};
}

Paint Reader::next_paint() {
  Paint paint;
  paint.color = next_color();
  paint.stroke_width = next_float();
  paint.cap = static_cast<Paint::Cap>(byte() % 3);
  paint.join = static_cast<Paint::Join>(byte() % 3);
  paint.antialias = byte() % 2 == 0;
  if (byte() % 4 == 0) {
    const Point p0 = next_point();
    const Point p1 = next_point();
    const std::array<GradientStop, 2> stops = {
        {{.offset = 0, .color = next_color()},
         {.offset = 1, .color = next_color()}}};
    const auto gradient = LinearGradient::create(p0, p1, stops);
    if (gradient.has_value()) {
      paint.gradient = *gradient;
    }
  }
  return paint;
}

bool within_bounds(const DisplayList& list) {
  const IntRect bounds = IntRect::rounded_from(list.bounds());
  for (std::uint32_t i = 0; i < list.clip_count(); i++) {
    for (const IntRect& rect : list.clip(i)) {
      if (rect.x0 < bounds.x0 || rect.y0 < bounds.y0 || rect.x1 > bounds.x1 ||
          rect.y1 > bounds.y1) {
        return false;
      }
    }
  }
  return true;
}

// Draws a convex polygon or a polyline of up to 5 points read into points,
// depending on the step.
void draw_polygon(Canvas& canvas, Reader& reader, std::vector<Point>& points,
                  int step) {
  points.resize(reader.byte() % 6);
  for (Point& point : points) {
    point = reader.next_point();
  }
  if (step % 2 == 0) {
    canvas.fill_convex_polygon(points, reader.next_paint());
  } else {
    const bool closed = reader.byte() % 2 == 0;
    canvas.stroke_polyline(points, closed, reader.next_paint());
  }
}

// Draws a glyph run of up to 3 glyphs at positions read into points, with
// or without its text.
void draw_glyph_run(Canvas& canvas, Reader& reader, std::vector<Point>& points,
                    const std::array<std::uint32_t, 3>& glyphs,
                    const std::array<std::uint32_t, 3>& clusters) {
  points.resize(3);
  for (Point& point : points) {
    point = reader.next_point();
  }
  const std::size_t count = reader.byte() % 4;
  const bool with_text = reader.byte() % 2 == 0;
  const GlyphRun run = {
      .font = reader.byte(),
      .size_px = reader.next_float(),
      .glyphs = std::span(glyphs).first(count),
      .positions = std::span(points).first(count),
      .text = with_text ? std::string_view("ab") : std::string_view(),
      .clusters = with_text ? std::span(clusters).first(count)
                            : std::span<const std::uint32_t>(),
      // false bold (extended profile), NaN and negative included
      .false_bold_width = reader.byte() % 2 == 0 ? reader.next_float() : 0.0F};
  const Point origin = reader.next_point();
  canvas.draw_glyph_run(run, origin, reader.next_paint());
}

// Fills or strokes, depending on the step, a path of up to 6 steps.
void draw_path(Canvas& canvas, Reader& reader, int step) {
  Path path;
  path.set_fill_rule(static_cast<FillRule>(reader.byte() % 2));
  const int steps = reader.byte() % 7;
  for (int i = 0; i < steps; i++) {
    switch (reader.byte() % 4) {
      case 0:
        path.move_to(reader.next_point());
        break;
      case 1:
        path.line_to(reader.next_point());
        break;
      case 2: {
        const Point control1 = reader.next_point();
        const Point control2 = reader.next_point();
        path.cubic_to(control1, control2, reader.next_point());
        break;
      }
      case 3:
        path.close();
        break;
      default:
        break;
    }
  }
  if (step % 2 == 0) {
    canvas.fill_path(path, reader.next_paint());
  } else {
    canvas.stroke_path(path, reader.next_paint());
  }
}

}  // namespace

LIBNGUI_FUZZ_TARGET(Canvas) {
  // What is tested: Arbitrary sequences of Canvas calls (state, clip and
  // every drawing operation, paths and text turns of the extended profile
  // included) with
  // arbitrary arguments, NaN, infinity and extreme values included.
  // Success criteria: No call crashes (checked by the sanitizers); the
  // finished list is accepted by DisplayList::deserialize() and serializes
  // back to the same bytes; every clip lies inside the rounded bounds.
  // Why it matters: The Canvas is where specification 6.2 is enforced; if
  // it recorded anything deserialize() rejects, a list would not survive
  // its own binary form, and backends would see input no check covered.
  //
  // Given
  Reader reader(data);
  Canvas canvas(reader.next_rect());
  std::vector<Point> points;
  std::vector<Line> lines;
  const std::array<std::uint32_t, 3> glyphs = {1, 2, 3};
  const std::array<std::uint32_t, 3> clusters = {0, 1, 1};
  Canvas child_canvas({0, 0, 8, 8});
  child_canvas.fill_rect({0, 0, 8, 8}, Paint{});
  const DisplayListRef child = child_canvas.finish();
  // restore() without a save() asserts in debug builds, and the regression
  // run also happens in debug builds; CanvasTest covers that case.
  int saved = 0;

  // When
  for (int step = 0; step < 48 && !reader.at_end(); step++) {
    switch (reader.byte() % 24) {
      case 0:
        canvas.save();
        saved++;
        break;
      case 1:
        if (saved > 0) {
          canvas.restore();
          saved--;
        }
        break;
      case 2: {
        const Point delta = reader.next_point();
        canvas.translate(delta.x, delta.y);
        break;
      }
      case 3:
        canvas.clip_rect(reader.next_rect());
        break;
      case 4:
        canvas.clip_out_rect(reader.next_rect());
        break;
      case 5: {
        const Rect rect = reader.next_rect();
        canvas.fill_rect(rect, reader.next_paint());
        break;
      }
      case 6: {
        const Rect rect = reader.next_rect();
        const Radii radii = {.tl = reader.next_float(),
                             .tr = reader.next_float(),
                             .br = reader.next_float(),
                             .bl = reader.next_float()};
        canvas.fill_rrect({.rect = rect, .radii = radii}, reader.next_paint());
        break;
      }
      case 7: {
        const Rect outer = reader.next_rect();
        const Rect inner = reader.next_rect();
        const float outer_radius = reader.next_float();
        const float inner_radius = reader.next_float();
        canvas.fill_ring({.rect = outer, .radii = Radii::uniform(outer_radius)},
                         {.rect = inner, .radii = Radii::uniform(inner_radius)},
                         reader.next_paint());
        break;
      }
      case 8: {
        const Rect oval = reader.next_rect();
        canvas.fill_ellipse(oval, reader.next_paint());
        break;
      }
      case 9:
      case 10:
        draw_polygon(canvas, reader, points, step);
        break;
      case 11: {
        const Rect rect = reader.next_rect();
        canvas.stroke_rect(rect, reader.next_paint());
        break;
      }
      case 12: {
        const Rect rect = reader.next_rect();
        const float radius = reader.next_float();
        canvas.stroke_rrect({.rect = rect, .radii = Radii::uniform(radius)},
                            reader.next_paint());
        break;
      }
      case 13: {
        const Rect oval = reader.next_rect();
        const float start = reader.next_float();
        const float sweep = reader.next_float();
        canvas.stroke_arc(oval, start, sweep, reader.next_paint());
        break;
      }
      case 14: {
        lines.resize(reader.byte() % 4);
        for (Line& line : lines) {
          line.p0 = reader.next_point();
          line.p1 = reader.next_point();
          line.color = reader.next_color();
        }
        const float width = reader.next_float();
        canvas.draw_lines(lines, width,
                          static_cast<Paint::Cap>(reader.byte() % 4));
        break;
      }
      case 15: {
        const ImageHandle image = reader.byte() % 3;
        const Rect src = reader.next_rect();
        const Rect dst = reader.next_rect();
        canvas.draw_image(image, src, dst,
                          static_cast<float>(reader.byte()) / 200.0F);
        break;
      }
      case 16:
        draw_glyph_run(canvas, reader, points, glyphs, clusters);
        break;
      case 17: {
        const DisplayListRef nested = reader.byte() % 2 == 0 ? child : nullptr;
        canvas.draw_list(nested, reader.next_point());
        break;
      }
      case 18:
        canvas.set_record_glyph_text(reader.byte() % 2 == 0);
        break;
      case 19:
        canvas.save();
        saved++;
        canvas.clip_rect(reader.next_rect());
        break;
      case 23: {
        // a rounded clip (specification 7.1), any radii
        canvas.save();
        saved++;
        const Rect rect = reader.next_rect();
        const Radii radii = {.tl = reader.next_float(),
                             .tr = reader.next_float(),
                             .br = reader.next_float(),
                             .bl = reader.next_float()};
        canvas.clip_rrect({.rect = rect, .radii = radii});
        break;
      }
      case 20:
      case 22: {
        // text turned around a point (extended profile); a byte
        // beyond the four turns is dropped
        const auto turn = static_cast<QuarterTurn>(reader.byte() % 5);
        canvas.set_text_turn(turn, reader.next_point());
        break;
      }
      case 21:
        // a path of up to 6 steps (extended profile)
        draw_path(canvas, reader, step);
        break;
      default:
        break;
    }
  }
  const DisplayListRef list = canvas.finish();

  // Then
  LIBNGUI_FUZZ_CHECK(list != nullptr);
  LIBNGUI_FUZZ_CHECK(within_bounds(*list));
  const std::vector<std::byte> bytes = list->serialize();
  const auto restored = DisplayList::deserialize(bytes);
  LIBNGUI_FUZZ_CHECK(restored.has_value());
  LIBNGUI_FUZZ_CHECK(restored.has_value() && (*restored)->serialize() == bytes);
}
