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
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/private/dump_number.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>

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

// Nesting depth of draw_list beyond which children are not written, as in
// the Skia and Blend2D backends: lists from the Canvas can be nested deeper
// than deserialize() allows, and each level is a recursion.
constexpr int max_list_depth = 256;

std::string json_number(float value) {
  return std::isfinite(value) ? details::dump_number(value) : "null";
}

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

const char* cap_name(std::uint8_t cap) {
  static const auto names =
      std::to_array<const char*>({"Butt", "Round", "Square"});
  return cap < names.size() ? names.at(cap) : "?";
}

const char* join_name(std::uint8_t join) {
  static const auto names =
      std::to_array<const char*>({"Miter", "Round", "Bevel"});
  return join < names.size() ? names.at(join) : "?";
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
  const auto byte = [&](std::size_t i) {
    return static_cast<std::uint32_t>(static_cast<unsigned char>(text[i]));
  };
  const std::uint32_t first = byte(0);
  if (first < 0x80) {
    return {first, 1};
  }

  std::size_t length = 0;
  std::uint32_t c = 0;
  std::uint32_t minimum = 0;
  if ((first & 0xe0) == 0xc0) {
    length = 2;
    c = first & 0x1f;
    minimum = 0x80;
  } else if ((first & 0xf0) == 0xe0) {
    length = 3;
    c = first & 0x0f;
    minimum = 0x800;
  } else if ((first & 0xf8) == 0xf0) {
    length = 4;
    c = first & 0x07;
    minimum = 0x10000;
  } else {
    return {0xfffd, 1};
  }
  if (text.size() < length) {
    return {0xfffd, 1};
  }
  for (std::size_t i = 1; i < length; i++) {
    if ((byte(i) & 0xc0) != 0x80) {
      return {0xfffd, 1};
    }
    c = (c << 6) | (byte(i) & 0x3f);
  }
  if (c < minimum || c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff)) {
    return {0xfffd, 1};
  }
  return {c, length};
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

// #pragma mark - text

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
      if (depth >= max_list_depth) {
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
             .first(std::min<std::size_t>(gradient.count, 4))) {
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
    text += record.fill_rule == 0 ? " rule=nonzero" : " rule=evenodd";
  }
  text += " " + paint_text(record.paint);
}

// #pragma mark - JSON

class JsonWriter {
 public:
  void write(const DisplayList& list, int depth);
  std::string take() { return std::move(out_); }

 private:
  void write_op(const DisplayList& list, const Op& op, int depth);
  void write_clip(const DisplayList& list, const Op& op);
  void write_points(const Op& op);
  void write_lines(const Op& op);
  void write_glyph_run(const Op& op);
  void write_nested_list(const DisplayList& list, const Op& op, int depth);
  void write_path(const Op& op);
  static std::string rect_json(const Rect& rect);
  static std::string rrect_json(const RRect& rrect);
  static std::string point_json(Point point);
  static std::string color_json(const Color& color);
  static std::string paint_json(const PaintRecord& paint);

  std::string out_;
};

void JsonWriter::write(const DisplayList& list, int depth) {
  out_ += std::format(R"({{"bounds":{},"ops":[)", rect_json(list.bounds()));
  bool first = true;
  for (const Op& op : list.ops()) {
    if (!first) {
      out_ += ',';
    }
    first = false;
    write_op(list, op, depth);
  }
  out_ += "]}";
}

void JsonWriter::write_op(const DisplayList& list, const Op& op, int depth) {
  const char* name = op_name(op.code());
  out_ += std::format(R"({{"op":"{}","clip":[)",
                      name != nullptr ? name : "Unknown");
  write_clip(list, op);

  if (name == nullptr) {
    out_ += std::format(R"(,"code":{},"flags":{},"bytes":{}}})",
                        static_cast<std::uint16_t>(op.code()), op.flags(),
                        op.payload().size());
    return;
  }

  switch (op.code()) {
    case OpCode::fill_rect:
    case OpCode::fill_ellipse:
    case OpCode::stroke_rect: {
      const auto& record = op.as<RectRecord>();
      out_ += std::format(R"(,"rect":{},"paint":{})", rect_json(record.rect),
                          paint_json(record.paint));
      break;
    }
    case OpCode::fill_rrect:
    case OpCode::stroke_rrect: {
      const auto& record = op.as<RRectRecord>();
      out_ += std::format(R"(,"rrect":{},"paint":{})", rrect_json(record.rrect),
                          paint_json(record.paint));
      break;
    }
    case OpCode::fill_ring: {
      const auto& record = op.as<RingRecord>();
      out_ += std::format(R"(,"outer":{},"inner":{},"paint":{})",
                          rrect_json(record.outer), rrect_json(record.inner),
                          paint_json(record.paint));
      break;
    }
    case OpCode::fill_convex_polygon:
    case OpCode::stroke_polyline:
      write_points(op);
      break;
    case OpCode::stroke_arc: {
      const auto& record = op.as<ArcRecord>();
      out_ +=
          std::format(R"(,"oval":{},"start":{},"sweep":{},"paint":{})",
                      rect_json(record.oval), json_number(record.start_deg),
                      json_number(record.sweep_deg), paint_json(record.paint));
      break;
    }
    case OpCode::draw_lines:
      write_lines(op);
      break;
    case OpCode::draw_image: {
      const auto& record = op.as<ImageRecord>();
      out_ += std::format(R"(,"image":{},"src":{},"dst":{},"alpha":{})",
                          record.image, rect_json(record.src),
                          rect_json(record.dst), json_number(record.alpha));
      break;
    }
    case OpCode::draw_glyph_run:
      write_glyph_run(op);
      break;
    case OpCode::draw_list:
      write_nested_list(list, op, depth);
      break;
    case OpCode::fill_path:
    case OpCode::stroke_path:
      write_path(op);
      break;
  }
  out_ += '}';
}

// The rectangles of the clip region of \a op, closing the clip array, and
// its rounded rectangles if it has any.
void JsonWriter::write_clip(const DisplayList& list, const Op& op) {
  bool first = true;
  for (const IntRect& rect : list.clip(op.clip_index())) {
    out_ += std::format("{}[{},{},{},{}]", first ? "" : ",", rect.x0, rect.y0,
                        rect.x1, rect.y1);
    first = false;
  }
  out_ += ']';
  if (const std::span<const RRect> shapes = list.clip_shapes(op.clip_index());
      !shapes.empty()) {
    out_ += ",\"clipShapes\":[";
    for (std::size_t i = 0; i < shapes.size(); i++) {
      const RRect& shape = shapes[i];
      out_ +=
          std::format(R"({}{{"rect":[{},{},{},{}],"radii":[{},{},{},{}]}})",
                      i == 0 ? "" : ",", details::dump_number(shape.rect.x0),
                      details::dump_number(shape.rect.y0),
                      details::dump_number(shape.rect.x1),
                      details::dump_number(shape.rect.y1),
                      details::dump_number(shape.radii.tl),
                      details::dump_number(shape.radii.tr),
                      details::dump_number(shape.radii.br),
                      details::dump_number(shape.radii.bl));
    }
    out_ += ']';
  }
}

// The points of a polygon or polyline, its closed flag and its paint.
void JsonWriter::write_points(const Op& op) {
  const auto& record = op.as<PointsRecord>();
  out_ += ",\"points\":[";
  bool first_point = true;
  for (const Point& point : op.points()) {
    out_ += (first_point ? "" : ",") + point_json(point);
    first_point = false;
  }
  out_ += ']';
  if (op.code() == OpCode::stroke_polyline) {
    out_ += std::format(",\"closed\":{}", record.closed != 0);
  }
  out_ += ",\"paint\":" + paint_json(record.paint);
}

// The width and cap of a draw_lines operation and each of its lines.
void JsonWriter::write_lines(const Op& op) {
  const auto& record = op.as<LinesRecord>();
  out_ += std::format(R"(,"width":{},"cap":"{}","lines":[)",
                      json_number(record.width), cap_name(record.cap));
  bool first_line = true;
  for (const Line& line : op.lines()) {
    out_ += std::format(R"({}{{"p0":{},"p1":{},"color":{}}})",
                        first_line ? "" : ",", point_json(line.p0),
                        point_json(line.p1), color_json(line.color));
    first_line = false;
  }
  out_ += ']';
}

// The font, placement, glyphs, text and clusters of a glyph run.
void JsonWriter::write_glyph_run(const Op& op) {
  const auto& record = op.as<GlyphRunRecord>();
  out_ += std::format(R"(,"font":{},"size":{},"origin":{},"color":{})",
                      record.font, json_number(record.size_px),
                      point_json(record.origin), color_json(record.color));
  if (op.turn() != QuarterTurn::none) {
    out_ += std::format(",\"turn\":{}", static_cast<int>(op.turn()) * 90);
  }
  if (op.false_bold_width() > 0) {
    out_ += std::format(",\"bold\":{}", json_number(op.false_bold_width()));
  }
  out_ += ",\"glyphs\":[";
  const std::span<const std::uint32_t> glyphs = op.glyphs();
  const std::span<const Point> positions = op.positions();
  for (std::size_t i = 0; i < glyphs.size(); i++) {
    out_ += std::format(R"({}{{"glyph":{},"at":{}}})", i == 0 ? "" : ",",
                        glyphs[i], point_json(positions[i]));
  }
  out_ += "],\"text\":" + quoted(op.text()) + ",\"clusters\":[";
  for (std::size_t i = 0; i < op.clusters().size(); i++) {
    out_ += std::format("{}{}", i == 0 ? "" : ",", op.clusters()[i]);
  }
  out_ += ']';
}

// The offset of a nested list and the list itself, null when too deep.
void JsonWriter::write_nested_list(const DisplayList& list, const Op& op,
                                   int depth) {
  const auto& record = op.as<ListRecord>();
  out_ += std::format(R"(,"offset":{},"list":)", point_json(record.offset));
  if (depth >= max_list_depth) {
    out_ += "null";
  } else {
    write(*list.children()[record.child], depth + 1);
  }
}

// The path of a fill_path or stroke_path operation, its rule and its paint.
void JsonWriter::write_path(const Op& op) {
  const auto& record = op.as<PathRecord>();
  const std::span<const Point> points = op.path_points();
  std::size_t next = 0;
  out_ += ",\"path\":[";
  bool first_verb = true;
  for (const PathVerb verb : op.path_verbs()) {
    out_ += std::format("{}[\"{}\"", first_verb ? "" : ",", verb_letter(verb));
    first_verb = false;
    const std::size_t count = point_count(verb);
    for (std::size_t i = 0; i < count; i++) {
      out_ += "," + point_json(points[next++]);
    }
    out_ += ']';
  }
  out_ += ']';
  if (op.code() == OpCode::fill_path) {
    out_ +=
        record.fill_rule == 0 ? R"(,"rule":"nonzero")" : R"(,"rule":"evenodd")";
  }
  out_ += ",\"paint\":" + paint_json(record.paint);
}

std::string JsonWriter::rect_json(const Rect& rect) {
  return std::format("[{},{},{},{}]", json_number(rect.x0),
                     json_number(rect.y0), json_number(rect.x1),
                     json_number(rect.y1));
}

std::string JsonWriter::rrect_json(const RRect& rrect) {
  return std::format(R"({{"rect":{},"radii":[{},{},{},{}]}})",
                     rect_json(rrect.rect), json_number(rrect.radii.tl),
                     json_number(rrect.radii.tr), json_number(rrect.radii.br),
                     json_number(rrect.radii.bl));
}

std::string JsonWriter::point_json(Point point) {
  return std::format("[{},{}]", json_number(point.x), json_number(point.y));
}

std::string JsonWriter::color_json(const Color& color) {
  return std::format("[{},{},{},{}]", json_number(color.r),
                     json_number(color.g), json_number(color.b),
                     json_number(color.a));
}

std::string JsonWriter::paint_json(const PaintRecord& paint) {
  std::string text = std::format(
      "{{\"color\":{},\"width\":{},\"cap\":\"{}\",\"join\":\"{}\","
      "\"antialias\":{}",
      color_json(paint.color), json_number(paint.stroke_width),
      cap_name(paint.cap), join_name(paint.join), paint.antialias != 0);
  if (paint.has_gradient != 0) {
    const GradientRecord& gradient = paint.gradient;
    text += std::format(R"(,"gradient":{{"p0":{},"p1":{},"stops":[)",
                        point_json(gradient.p0), point_json(gradient.p1));
    const char* separator = "";
    for (const GradientStop& stop :
         std::span(gradient.stops)
             .first(std::min<std::size_t>(gradient.count, 4))) {
      text += std::format(R"({}{{"offset":{},"color":{}}})", separator,
                          json_number(stop.offset), color_json(stop.color));
      separator = ",";
    }
    text += "]}";
  }
  return text + "}";
}

}  // namespace

std::string dump_text(const DisplayList& list) {
  TextWriter writer;
  writer.write(list, 0);
  return writer.take();
}

std::string dump_json(const DisplayList& list) {
  JsonWriter writer;
  writer.write(list, 0);
  return writer.take();
}

}  // namespace ngui::gfx
