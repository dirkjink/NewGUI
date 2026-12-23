/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/dump.hpp>

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/private/dump_number.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/private/foundation/utf8_text.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace ngui::gfx {

namespace {

const char* op_name(OpCode code) {
  switch (code) {
    case OpCode::fill_rect:
      return "FillRect";
    case OpCode::fill_rrect:
      return "FillRRect";
    case OpCode::fill_ring:
      return "FillRing";
    case OpCode::fill_ellipse:
      return "FillEllipse";
    case OpCode::fill_convex_polygon:
      return "FillConvexPolygon";
    case OpCode::stroke_rect:
      return "StrokeRect";
    case OpCode::stroke_rrect:
      return "StrokeRRect";
    case OpCode::stroke_polyline:
      return "StrokePolyline";
    case OpCode::stroke_arc:
      return "StrokeArc";
    case OpCode::draw_lines:
      return "DrawLines";
    case OpCode::draw_image:
      return "DrawImage";
    case OpCode::draw_glyph_run:
      return "DrawGlyphRun";
    case OpCode::draw_list:
      return "DrawList";
    case OpCode::fill_path:
      return "FillPath";
    case OpCode::stroke_path:
      return "StrokePath";
  }
  return nullptr;
}

// The letter of a path verb, as in SVG path data.
char verb_letter(PathVerb verb) {
  switch (verb) {
    case PathVerb::move:
      return 'M';
    case PathVerb::line:
      return 'L';
    case PathVerb::cubic:
      return 'C';
    case PathVerb::close:
      return 'Z';
  }
  return '?';
}

// How many points a path verb takes.
std::size_t point_count(PathVerb verb) {
  switch (verb) {
    case PathVerb::cubic:
      return 3;
    case PathVerb::close:
      return 0;
    case PathVerb::move:
    case PathVerb::line:
      break;
  }
  return 1;
}

// The name of \a cap, by its value as the index; "?" for a value that has no
// enumerator.
const char* cap_name(Paint::Cap cap) {
  static constexpr auto names =
      std::to_array<const char*>({"Butt", "Round", "Square"});
  const auto index = std::to_underlying(cap);
  return index < names.size() ? names.at(index) : "?";
}

// The name of \a join, as cap_name().
const char* join_name(Paint::Join join) {
  static constexpr auto names =
      std::to_array<const char*>({"Miter", "Round", "Bevel"});
  const auto index = std::to_underlying(join);
  return index < names.size() ? names.at(index) : "?";
}

// Appends the code point to UTF-8.
void append_utf8(std::string& out, std::uint32_t c) {
  if (c < 0x80) {
    out += static_cast<char>(c);
  } else if (c < 0x800) {
    out += static_cast<char>(0xc0 | (c >> 6));
    out += static_cast<char>(0x80 | (c & 0x3f));
  } else if (c < 0x10000) {
    out += static_cast<char>(0xe0 | (c >> 12));
    out += static_cast<char>(0x80 | ((c >> 6) & 0x3f));
    out += static_cast<char>(0x80 | (c & 0x3f));
  } else {
    out += static_cast<char>(0xf0 | (c >> 18));
    out += static_cast<char>(0x80 | ((c >> 12) & 0x3f));
    out += static_cast<char>(0x80 | ((c >> 6) & 0x3f));
    out += static_cast<char>(0x80 | (c & 0x3f));
  }
}

// Decodes one UTF-8 sequence at the start of text; returns the code point
// and its length, or U+FFFD and 1 for an invalid byte (overlong forms,
// surrogates and values beyond U+10FFFF included).
std::pair<std::uint32_t, std::size_t> decode_utf8(std::string_view text) {
  const ngui::details::Utf8Character character =
      ngui::details::utf8_character_at(text, 0);
  if (character.length == 0) {
    return {0xfffd, 1};
  }
  return {character.code_point, character.length};
}

// A quoted string: valid UTF-8, with quote, backslash and control
// characters escaped as in JSON.
std::string quoted(std::string_view text) {
  std::string out = "\"";
  while (!text.empty()) {
    const auto [c, length] = decode_utf8(text);
    text.remove_prefix(length);
    if (c == '"' || c == '\\') {
      out += '\\';
      out += static_cast<char>(c);
    } else if (c < 0x20) {
      out += std::format("\\u{:04x}", c);
    } else {
      append_utf8(out, c);
    }
  }
  return out + "\"";
}

class TextWriter {
 public:
  void write(const DisplayList& list, int depth);
  std::string take() { return std::move(out_); }

 private:
  void write_line(int depth, std::string_view text);
  static std::string rect_text(const Rect& rect);
  static std::string rrect_text(const RRect& rrect);
  static std::string point_text(Point point);
  static std::string color_text(const Color& color);
  static std::string paint_text(const PaintRecord& paint);
  static std::string op_text(const Op& op);
  static void append_points(const Op& op, std::string& text);
  static void append_lines(const Op& op, std::string& text);
  static void append_glyph_run(const Op& op, std::string& text);
  static void append_path(const Op& op, std::string& text);

  std::string out_;
};

void TextWriter::write(const DisplayList& list, int depth) {
  write_line(depth, std::format("DisplayList bounds={} ops={}",
                                rect_text(list.bounds()), list.op_count()));

  std::uint32_t clip = UINT32_MAX;
  for (const Op& op : list.ops()) {
    if (op.clip_index() != clip) {
      clip = op.clip_index();
      std::string line = "clip";
      for (const IntRect& rect : list.clip(clip)) {
        line +=
            std::format(" [{} {} {} {}]", rect.x0, rect.y0, rect.x1, rect.y1);
      }
      for (const RRect& shape : list.clip_shapes(clip)) {
        line += " rrect=" + rrect_text(shape);
      }
      write_line(depth, line);
    }
    write_line(depth, op_text(op));
    if (op.code() == OpCode::draw_list) {
      // Each level is a recursion. No list from the Canvas or from
      // deserialize() nests deeper than DisplayList::max_depth.
      if (depth >= DisplayList::max_depth) {
        write_line(depth + 1, "nested too deeply, not written");
        continue;
      }
      const std::span<const DisplayListRef> children = list.children();
      write(*children[op.as<ListRecord>().child], depth + 1);
    }
  }
}

void TextWriter::write_line(int depth, std::string_view text) {
  out_.append(static_cast<std::size_t>(depth) * 2, ' ');
  out_ += text;
  out_ += '\n';
}

std::string TextWriter::rect_text(const Rect& rect) {
  return std::format("[{} {} {} {}]", details::dump_number(rect.x0),
                     details::dump_number(rect.y0),
                     details::dump_number(rect.x1),
                     details::dump_number(rect.y1));
}

std::string TextWriter::rrect_text(const RRect& rrect) {
  return std::format("{} radii=({} {} {} {})", rect_text(rrect.rect),
                     details::dump_number(rrect.radii.tl),
                     details::dump_number(rrect.radii.tr),
                     details::dump_number(rrect.radii.br),
                     details::dump_number(rrect.radii.bl));
}

std::string TextWriter::point_text(Point point) {
  return std::format("({} {})", details::dump_number(point.x),
                     details::dump_number(point.y));
}

std::string TextWriter::color_text(const Color& color) {
  return std::format("({} {} {} {})", details::dump_number(color.r),
                     details::dump_number(color.g),
                     details::dump_number(color.b),
                     details::dump_number(color.a));
}

std::string TextWriter::paint_text(const PaintRecord& paint) {
  std::string text = std::format(
      "color={} width={} cap={} join={} aa={}", color_text(paint.color),
      details::dump_number(paint.stroke_width), cap_name(paint.cap),
      join_name(paint.join), paint.antialias);
  if (paint.has_gradient != 0) {
    const GradientRecord& gradient = paint.gradient;
    text += std::format(" gradient={}->{}", point_text(gradient.p0),
                        point_text(gradient.p1));
    for (const GradientStop& stop :
         std::span(gradient.stops)
             .first(std::min<std::size_t>(gradient.count,
                                          LinearGradient::max_stops))) {
      text += std::format(" stop={}:{}", details::dump_number(stop.offset),
                          color_text(stop.color));
    }
  }
  return text;
}

std::string TextWriter::op_text(const Op& op) {
  const char* name = op_name(op.code());
  if (name == nullptr) {
    return std::format("Unknown code={} flags={} bytes={}",
                       static_cast<std::uint16_t>(op.code()), op.flags(),
                       op.payload().size());
  }

  std::string text = name;
  switch (op.code()) {
    case OpCode::fill_rect:
    case OpCode::fill_ellipse:
    case OpCode::stroke_rect: {
      const auto& record = op.as<RectRecord>();
      text += std::format(" rect={} {}", rect_text(record.rect),
                          paint_text(record.paint));
      break;
    }
    case OpCode::fill_rrect:
    case OpCode::stroke_rrect: {
      const auto& record = op.as<RRectRecord>();
      text += std::format(" rrect={} {}", rrect_text(record.rrect),
                          paint_text(record.paint));
      break;
    }
    case OpCode::fill_ring: {
      const auto& record = op.as<RingRecord>();
      text += std::format(" outer={} inner={} {}", rrect_text(record.outer),
                          rrect_text(record.inner), paint_text(record.paint));
      break;
    }
    case OpCode::fill_convex_polygon:
    case OpCode::stroke_polyline:
      append_points(op, text);
      break;
    case OpCode::stroke_arc: {
      const auto& record = op.as<ArcRecord>();
      text += std::format(
          " oval={} start={} sweep={} {}", rect_text(record.oval),
          details::dump_number(record.start_deg),
          details::dump_number(record.sweep_deg), paint_text(record.paint));
      break;
    }
    case OpCode::draw_lines:
      append_lines(op, text);
      break;
    case OpCode::draw_image: {
      const auto& record = op.as<ImageRecord>();
      text += std::format(" image={} src={} dst={} alpha={}", record.image,
                          rect_text(record.src), rect_text(record.dst),
                          details::dump_number(record.alpha));
      break;
    }
    case OpCode::draw_glyph_run:
      append_glyph_run(op, text);
      break;
    case OpCode::draw_list: {
      const auto& record = op.as<ListRecord>();
      text += std::format(" offset={}", point_text(record.offset));
      break;
    }
    case OpCode::fill_path:
    case OpCode::stroke_path:
      append_path(op, text);
      break;
  }
  return text;
}

// The points of a polygon or polyline, its closed flag and its paint.
void TextWriter::append_points(const Op& op, std::string& text) {
  const auto& record = op.as<PointsRecord>();
  text += " points=";
  for (const Point& point : op.points()) {
    text += point_text(point);
  }
  if (op.code() == OpCode::stroke_polyline) {
    text += std::format(" closed={}", record.closed);
  }
  text += " " + paint_text(record.paint);
}

// The width and cap of a draw_lines operation and each of its lines.
void TextWriter::append_lines(const Op& op, std::string& text) {
  const auto& record = op.as<LinesRecord>();
  text += std::format(" width={} cap={}", details::dump_number(record.width),
                      cap_name(record.cap));
  for (const Line& line : op.lines()) {
    text += std::format(" line={}->{}:{}", point_text(line.p0),
                        point_text(line.p1), color_text(line.color));
  }
}

// The font, placement, glyphs, text and clusters of a glyph run.
void TextWriter::append_glyph_run(const Op& op, std::string& text) {
  const auto& record = op.as<GlyphRunRecord>();
  text += std::format(" font={} size={} origin={} color={}", record.font,
                      details::dump_number(record.size_px),
                      point_text(record.origin), color_text(record.color));
  if (op.turn() != QuarterTurn::none) {
    text += std::format(" turn={}", static_cast<int>(op.turn()) * 90);
  }
  if (op.false_bold_width() > 0) {
    text +=
        std::format(" bold={}", details::dump_number(op.false_bold_width()));
  }
  text += " glyphs=";
  const std::span<const std::uint32_t> glyphs = op.glyphs();
  const std::span<const Point> positions = op.positions();
  for (std::size_t i = 0; i < glyphs.size(); i++) {
    text += std::format("{}{}@{}", i == 0 ? "" : ",", glyphs[i],
                        point_text(positions[i]));
  }
  if (!op.text().empty()) {
    text += " text=" + quoted(op.text());
  }
  if (!op.clusters().empty()) {
    text += " clusters=";
    for (std::size_t i = 0; i < op.clusters().size(); i++) {
      text += std::format("{}{}", i == 0 ? "" : ",", op.clusters()[i]);
    }
  }
}

// The path of a fill_path or stroke_path operation, its rule and its paint.
void TextWriter::append_path(const Op& op, std::string& text) {
  // the verbs as SVG letters, each with its points
  const auto& record = op.as<PathRecord>();
  const std::span<const Point> points = op.path_points();
  std::size_t next = 0;
  text += " path=";
  for (const PathVerb verb : op.path_verbs()) {
    text += verb_letter(verb);
    const std::size_t count = point_count(verb);
    for (std::size_t i = 0; i < count; i++) {
      text += point_text(points[next++]);
    }
  }
  if (op.code() == OpCode::fill_path) {
    text += record.fill_rule == FillRule::non_zero ? " rule=nonzero"
                                                   : " rule=evenodd";
  }
  text += " " + paint_text(record.paint);
}

}  // namespace

std::string dump_text(const DisplayList& list) {
  TextWriter writer;
  writer.write(list, 0);
  return writer.take();
}

}  // namespace ngui::gfx
