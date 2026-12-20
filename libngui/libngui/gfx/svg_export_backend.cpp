/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The SVG export backend (specification 19.3). The body is written first,
// collecting what goes into <defs> (clip paths, gradients, images, glyphs)
// in order of first use; then header, defs and body go out together.

#include <libngui/gfx/svg_export_backend.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/export_backend.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/image_registry.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/private/dump_number.hpp>
#include <libngui/gfx/private/png_writer.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <numbers>
#include <optional>
#include <ostream>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace ngui::gfx {

namespace {

std::string number_text(float value) { return details::dump_number(value); }

std::uint8_t to_channel(float value) {
  return static_cast<std::uint8_t>(
      std::lround(std::clamp(value, 0.0F, 1.0F) * 255.0F));
}

// "#rrggbb" (E3).
std::string hex_color(const Color& color) {
  static constexpr std::string_view digits = "0123456789abcdef";
  std::string text = "#";
  for (const float channel : {color.r, color.g, color.b}) {
    const std::uint8_t value = to_channel(channel);
    text += digits[value >> 4];
    text += digits[value & 15];
  }
  return text;
}

// The length in bytes of the character at \a at of the UTF-8 \a text, if
// XML 1.0 allows it (its production Char: tab, line feed, carriage return,
// U+0020 to U+D7FF, U+E000 to U+FFFD and U+10000 to U+10FFFF); 0 for any
// other control character, for U+FFFE and U+FFFF, and for bytes that are no
// UTF-8 (a broken or overlong sequence, a surrogate).
std::size_t xml_character_length(std::string_view text, std::size_t at) {
  const auto byte = [&](std::size_t i) -> std::uint32_t {
    return i < text.size() ? static_cast<unsigned char>(text[i]) : 0U;
  };
  const std::uint32_t lead = byte(at);
  if (lead < 0x80U) {
    const bool allowed =
        lead >= 0x20U || lead == 0x09U || lead == 0x0aU || lead == 0x0dU;
    return allowed ? 1 : 0;
  }
  std::size_t length = 0;
  std::uint32_t code_point = 0;
  std::uint32_t smallest = 0;
  if ((lead & 0xe0U) == 0xc0U) {
    length = 2;
    code_point = lead & 0x1fU;
    smallest = 0x80U;
  } else if ((lead & 0xf0U) == 0xe0U) {
    length = 3;
    code_point = lead & 0x0fU;
    smallest = 0x800U;
  } else if ((lead & 0xf8U) == 0xf0U) {
    length = 4;
    code_point = lead & 0x07U;
    smallest = 0x10000U;
  } else {
    return 0;
  }
  for (std::size_t i = 1; i < length; i++) {
    const std::uint32_t next = byte(at + i);
    if ((next & 0xc0U) != 0x80U) {
      return 0;
    }
    code_point = (code_point << 6U) | (next & 0x3fU);
  }
  const bool allowed = code_point >= smallest && code_point <= 0x10ffffU &&
                       (code_point < 0xd800U || code_point > 0xdfffU) &&
                       code_point != 0xfffeU && code_point != 0xffffU;
  return allowed ? length : 0;
}

// Whether \a text is UTF-8 of characters XML 1.0 allows only.
bool is_xml_text(std::string_view text) {
  for (std::size_t i = 0; i < text.size();) {
    const std::size_t length = xml_character_length(text, i);
    if (length == 0) {
      return false;
    }
    i += length;
  }
  return true;
}

// \a text for an attribute value or element content, so that the document
// stays well-formed whatever the bytes: the markup characters as entities;
// tab, line feed and carriage return as character references, which a parser
// does not turn into spaces or line feeds; U+FFFD for each byte that begins
// no character XML allows (xml_character_length()).
std::string escape_xml(std::string_view text) {
  std::string escaped;
  for (std::size_t i = 0; i < text.size();) {
    const std::size_t length = xml_character_length(text, i);
    if (length == 0) {
      escaped += "\xef\xbf\xbd";
      i++;
      continue;
    }
    if (length > 1) {
      escaped += text.substr(i, length);
      i += length;
      continue;
    }
    switch (text[i]) {
      case '&':
        escaped += "&amp;";
        break;
      case '<':
        escaped += "&lt;";
        break;
      case '>':
        escaped += "&gt;";
        break;
      case '"':
        escaped += "&quot;";
        break;
      case '\t':
        escaped += "&#9;";
        break;
      case '\n':
        escaped += "&#10;";
        break;
      case '\r':
        escaped += "&#13;";
        break;
      default:
        escaped += text[i];
    }
    i++;
  }
  return escaped;
}

// A point on the ellipse of \a oval at \a degrees (0° at 3 o'clock,
// clockwise).
Point on_ellipse(const Rect& oval, float degrees) {
  const double radians =
      static_cast<double>(degrees) * std::numbers::pi / 180.0;
  const double cx = (static_cast<double>(oval.x0) + oval.x1) / 2;
  const double cy = (static_cast<double>(oval.y0) + oval.y1) / 2;
  return {
      static_cast<float>(cx + ((oval.x1 - oval.x0) / 2.0 * std::cos(radians))),
      static_cast<float>(cy + ((oval.y1 - oval.y0) / 2.0 * std::sin(radians)))};
}

std::string point_text(Point point) {
  return number_text(point.x) + " " + number_text(point.y);
}

// The contour of a rounded rectangle, clockwise from the top left, with
// elliptical arcs of radius × radius at the corners (6.1).
std::string rrect_path(const RRect& rrect) {
  const RRect shape = rrect.normalized();
  const Rect& r = shape.rect;
  const Radii& radii = shape.radii;
  const auto arc = [](float radius, Point end) {
    if (radius <= 0) {
      return "L" + point_text(end);
    }
    return "A" + number_text(radius) + " " + number_text(radius) + " 0 0 1 " +
           point_text(end);
  };
  std::string d = "M" + point_text({r.x0 + radii.tl, r.y0});
  d += "L" + point_text({r.x1 - radii.tr, r.y0});
  d += arc(radii.tr, {r.x1, r.y0 + radii.tr});
  d += "L" + point_text({r.x1, r.y1 - radii.br});
  d += arc(radii.br, {r.x1 - radii.br, r.y1});
  d += "L" + point_text({r.x0 + radii.bl, r.y1});
  d += arc(radii.bl, {r.x0, r.y1 - radii.bl});
  d += "L" + point_text({r.x0, r.y0 + radii.tl});
  d += arc(radii.tl, {r.x0 + radii.tl, r.y0});
  return d + "Z";
}

std::string path_data(std::span<const PathVerb> verbs,
                      std::span<const Point> points) {
  std::string d;
  std::size_t at = 0;
  for (const PathVerb verb : verbs) {
    switch (verb) {
      case PathVerb::move:
        if (at < points.size()) {
          d += "M" + point_text(points[at++]);
        }
        break;
      case PathVerb::line:
        if (at < points.size()) {
          d += "L" + point_text(points[at++]);
        }
        break;
      case PathVerb::cubic:
        if (at + 3 <= points.size()) {
          d += "C" + point_text(points[at]) + " " + point_text(points[at + 1]) +
               " " + point_text(points[at + 2]);
          at += 3;
        }
        break;
      case PathVerb::close:
        d += "Z";
        break;
    }
  }
  return d;
}

std::string points_text(std::span<const Point> points) {
  std::string text;
  for (const Point& point : points) {
    if (!text.empty()) {
      text += ' ';
    }
    text += number_text(point.x) + "," + number_text(point.y);
  }
  return text;
}

const char* cap_name(Paint::Cap cap) {
  switch (cap) {
    case Paint::Cap::round:
      return "round";
    case Paint::Cap::square:
      return "square";
    case Paint::Cap::butt:
      break;
  }
  return "butt";
}

const char* join_name(Paint::Join join) {
  switch (join) {
    case Paint::Join::round:
      return "round";
    case Paint::Join::bevel:
      return "bevel";
    case Paint::Join::miter:
      break;
  }
  return "miter";
}

// The SVG of one export: the defs found on the way and the body.
class Writer {
 public:
  Writer(const text::TextSystem& text, const ExportOptions& options)
      : text_(&text), options_(options) {}

  void write_list(const DisplayList& list, int depth);
  [[nodiscard]] std::string document(const Rect& bounds) const;

 private:
  void open_element(const std::string& element);
  void close_element(const std::string& element);
  void write_element(const std::string& element);
  void write_op(const DisplayList& list, const Op& op, int depth);
  void write_stroke_rect(const Op& op);
  void write_stroke_rrect(const Op& op);
  void write_stroke_arc(const Op& op);
  void write_line(const Line& line, Paint::Cap cap, float width);
  void write_lines(const Op& op);
  void write_image(const Op& op);
  void write_turned_glyph_run(const Op& op);
  void write_nested_list(const DisplayList& list, const Op& op, int depth);
  void write_fill_path(const Op& op);
  std::string fill_attributes(const PaintRecord& paint);
  std::string stroke_attributes(const PaintRecord& paint, float width);
  [[nodiscard]] static std::string crisp_attribute(const PaintRecord& paint);
  std::string clip_id(std::span<const IntRect> rects);
  std::string clip_shape_id(const RRect& shape);
  std::string gradient_id(const GradientRecord& gradient);
  std::optional<std::string> image_id(ImageHandle image, const Rect& src);
  std::optional<std::string> glyph_id(FontId font, std::uint32_t glyph,
                                      float size_px);
  void write_glyph_run(const Op& op);
  bool write_text_run(const Op& op);
  static std::string bold_stroke(const Op& op);
  void write_definition(const std::string& element);

  const text::TextSystem* text_;
  ExportOptions options_;
  std::string body_;
  int depth_ = 1;
  std::string defs_;
  std::map<std::string, std::string> clips_;      // rects → id
  std::map<std::string, std::string> gradients_;  // definition → id
  std::map<std::tuple<ImageHandle, float, float, float, float>, std::string>
      images_;
  std::map<std::tuple<FontId, std::uint32_t, float>, std::optional<std::string>>
      glyphs_;
  int next_id_ = 1;
};

void Writer::write_element(const std::string& element) {
  if (options_.pretty) {
    body_ += std::string(static_cast<std::size_t>(depth_) * 2, ' ');
  }
  body_ += element;
  if (options_.pretty) {
    body_ += '\n';
  }
}

void Writer::open_element(const std::string& element) {
  write_element(element);
  depth_++;
}

void Writer::close_element(const std::string& element) {
  depth_--;
  write_element(element);
}

void Writer::write_definition(const std::string& element) {
  if (options_.pretty) {
    defs_ += "    ";
  }
  defs_ += element;
  if (options_.pretty) {
    defs_ += '\n';
  }
}

// fill and fill-opacity, or a gradient (E3).
std::string Writer::fill_attributes(const PaintRecord& paint) {
  if (paint.has_gradient != 0) {
    return " fill=\"url(#" + gradient_id(paint.gradient) + ")\"";
  }
  std::string text = " fill=\"" + hex_color(paint.color) + "\"";
  if (paint.color.a < 1) {
    text += " fill-opacity=\"" + number_text(paint.color.a) + "\"";
  }
  return text;
}

std::string Writer::stroke_attributes(const PaintRecord& paint, float width) {
  std::string text = " fill=\"none\"";
  if (paint.has_gradient != 0) {
    text += " stroke=\"url(#" + gradient_id(paint.gradient) + ")\"";
  } else {
    text += " stroke=\"" + hex_color(paint.color) + "\"";
    if (paint.color.a < 1) {
      text += " stroke-opacity=\"" + number_text(paint.color.a) + "\"";
    }
  }
  return text + " stroke-width=\"" + number_text(width) + "\"";
}

// Without antialiasing (Paint::antialias false, rule A2).
std::string Writer::crisp_attribute(const PaintRecord& paint) {
  return paint.antialias == 0 ? " shape-rendering=\"crispEdges\"" : "";
}

std::string Writer::clip_id(std::span<const IntRect> rects) {
  // the extent in 64 bits: a region may span the whole range of int32
  std::string key;
  for (const IntRect& rect : rects) {
    key += "<rect x=\"" + std::to_string(rect.x0) + "\" y=\"" +
           std::to_string(rect.y0) + "\" width=\"" +
           std::to_string(std::int64_t{rect.x1} - rect.x0) + "\" height=\"" +
           std::to_string(std::int64_t{rect.y1} - rect.y0) + "\"/>";
  }
  const auto found = clips_.find(key);
  if (found != clips_.end()) {
    return found->second;
  }
  const std::string id = "c" + std::to_string(next_id_++);
  clips_.emplace(key, id);
  write_definition("<clipPath id=\"" + id + "\">" + key + "</clipPath>");
  return id;
}

// The clip path of the rounded rectangle \a shape, defined once.
std::string Writer::clip_shape_id(const RRect& shape) {
  const std::string key = "<path d=\"" + rrect_path(shape) + "\"/>";
  const auto found = clips_.find(key);
  if (found != clips_.end()) {
    return found->second;
  }
  const std::string id = "c" + std::to_string(next_id_++);
  clips_.emplace(key, id);
  write_definition("<clipPath id=\"" + id + "\">" + key + "</clipPath>");
  return id;
}

std::string Writer::gradient_id(const GradientRecord& gradient) {
  std::string body = R"( gradientUnits="userSpaceOnUse" x1=")" +
                     number_text(gradient.p0.x) + "\" y1=\"" +
                     number_text(gradient.p0.y) + "\" x2=\"" +
                     number_text(gradient.p1.x) + "\" y2=\"" +
                     number_text(gradient.p1.y) + "\">";
  for (const GradientStop& stop :
       std::span(gradient.stops)
           .first(std::min<std::size_t>(gradient.count, 4))) {
    body += "<stop offset=\"" + number_text(stop.offset) + "\" stop-color=\"" +
            hex_color(stop.color) + "\"";
    if (stop.color.a < 1) {
      body += " stop-opacity=\"" + number_text(stop.color.a) + "\"";
    }
    body += "/>";
  }
  const auto found = gradients_.find(body);
  if (found != gradients_.end()) {
    return found->second;
  }
  const std::string id = "g" + std::to_string(next_id_++);
  gradients_.emplace(body, id);
  write_definition("<linearGradient id=\"" + id + "\"" + body +
                   "</linearGradient>");
  return id;
}

// The part \a src of \a image as an <image> in the defs, once.
std::optional<std::string> Writer::image_id(ImageHandle image,
                                            const Rect& src) {
  const auto key = std::make_tuple(image, src.x0, src.y0, src.x1, src.y1);
  const auto found = images_.find(key);
  if (found != images_.end()) {
    return found->second;
  }
  const std::optional<Size> size =
      ImageRegistry::get_default().pixel_size(image);
  if (!size.has_value()) {
    return std::nullopt;
  }
  // the source in whole pixels inside the image
  const auto clamp_to = [](float value, float limit) {
    return static_cast<std::int32_t>(
        std::clamp(std::floor(value + 0.5F), 0.0F, limit));
  };
  const std::int32_t x0 = clamp_to(src.x0, size->w);
  const std::int32_t y0 = clamp_to(src.y0, size->h);
  const std::int32_t x1 = clamp_to(src.x1, size->w);
  const std::int32_t y1 = clamp_to(src.y1, size->h);
  if (x1 <= x0 || y1 <= y0) {
    return std::nullopt;
  }
  std::string id = "i" + std::to_string(next_id_++);
  std::string element = "<image id=\"" + id + "\" width=\"" +
                        std::to_string(x1 - x0) + "\" height=\"" +
                        std::to_string(y1 - y0) +
                        R"(" preserveAspectRatio="none")";
  if (options_.embed_images) {
    if (const auto pixels = ImageRegistry::get_default().pixels(image)) {
      const auto width = static_cast<std::size_t>(size->w);
      std::vector<std::uint8_t> part;
      for (std::int32_t y = y0; y < y1; y++) {
        const auto row =
            pixels->begin() +
            static_cast<std::ptrdiff_t>((static_cast<std::size_t>(y) * width +
                                         static_cast<std::size_t>(x0)) *
                                        4);
        // Row bytes.
        // NOLINTNEXTLINE(bugprone-implicit-widening-of-multiplication-result)
        part.insert(part.end(), row, row + (x1 - x0) * 4);
      }
      element += " xlink:href=\"data:image/png;base64," +
                 details::base64(details::encode_stored_png(
                     static_cast<std::uint32_t>(x1 - x0),
                     static_cast<std::uint32_t>(y1 - y0), part)) +
                 "\"";
    }
  }
  write_definition(element + "/>");
  images_.emplace(key, id);
  return id;
}

// The outline of a glyph as a <path> in the defs, once; nullopt without one.
std::optional<std::string> Writer::glyph_id(FontId font, std::uint32_t glyph,
                                            float size_px) {
  const auto key = std::make_tuple(font, glyph, size_px);
  const auto found = glyphs_.find(key);
  if (found != glyphs_.end()) {
    return found->second;
  }
  std::optional<std::string> id;
  if (const std::optional<Path> outline =
          text_->glyph_outline(font, glyph, size_px)) {
    id = "p" + std::to_string(next_id_++);
    write_definition("<path id=\"" + *id + "\" d=\"" +
                     path_data(outline->verbs(), outline->points()) + "\"/>");
  }
  glyphs_.emplace(key, id);
  return id;
}

// The stroke of a run in false bold (extended profile): its color, twice
// the width (Haiku's contour); empty without.
/* static*/ std::string Writer::bold_stroke(const Op& op) {
  const float bold = op.false_bold_width();
  if (!(bold > 0)) {
    return {};
  }
  const auto& record = op.as<GlyphRunRecord>();
  std::string stroke = " stroke=\"" + hex_color(record.color) +
                       "\" stroke-width=\"" + number_text(2 * bold) + "\"";
  if (record.color.a < 1) {
    stroke += " stroke-opacity=\"" + number_text(record.color.a) + "\"";
  }
  return stroke;
}

// A run as <text> with the family of its font and a position per character;
// false if its glyphs do not map 1:1 to the characters of its text, or if
// XML cannot hold its text (a control character, bytes that are no UTF-8):
// with other characters in their place the text would not be what the glyphs
// show, so such a run is drawn as paths.
bool Writer::write_text_run(const Op& op) {
  const auto& record = op.as<GlyphRunRecord>();
  const std::string_view text = op.text();
  const std::span<const std::uint32_t> clusters = op.clusters();
  const std::span<const Point> positions = op.positions();
  if (text.empty() || clusters.size() != positions.size() ||
      !is_xml_text(text)) {
    return false;
  }
  // one glyph per code point, in order
  std::vector<std::size_t> starts;
  for (std::size_t i = 0; i < text.size(); i++) {
    if ((static_cast<unsigned char>(text[i]) & 0xc0) != 0x80) {
      starts.push_back(i);
    }
  }
  if (starts.size() != clusters.size()) {
    return false;
  }
  for (std::size_t i = 0; i < starts.size(); i++) {
    if (clusters[i] != starts[i]) {
      return false;
    }
  }
  std::string family = "sans-serif";
  std::string weight;
  std::string style;
  for (const text::FontFamilyStyle& font : text_->styles()) {
    if (font.font == record.font) {
      family = font.family;
      if (font.face.has(text::FontFace::bold)) {
        weight = " font-weight=\"bold\"";
      }
      if (font.face.has(text::FontFace::italic)) {
        style = " font-style=\"italic\"";
      }
      break;
    }
  }
  std::string xs;
  std::string ys;
  for (const Point& position : positions) {
    xs += (xs.empty() ? "" : " ") + number_text(record.origin.x + position.x);
    ys += (ys.empty() ? "" : " ") + number_text(record.origin.y + position.y);
  }
  std::string element =
      "<text x=\"" + xs + "\" y=\"" + ys + "\" font-family=\"" +
      escape_xml(family) + "\" font-size=\"" + number_text(record.size_px) +
      "\"" + weight + style + " fill=\"" + hex_color(record.color) + "\"";
  if (record.color.a < 1) {
    element += " fill-opacity=\"" + number_text(record.color.a) + "\"";
  }
  element += bold_stroke(op);
  write_element(element + " xml:space=\"preserve\">" + escape_xml(text) +
                "</text>");
  return true;
}

void Writer::write_glyph_run(const Op& op) {
  if (options_.text == ExportOptions::TextMode::text && write_text_run(op)) {
    return;
  }
  const auto& record = op.as<GlyphRunRecord>();
  const std::span<const std::uint32_t> glyphs = op.glyphs();
  const std::span<const Point> positions = op.positions();
  std::vector<std::string> uses;
  bool outlined = true;
  for (std::size_t i = 0; i < glyphs.size() && i < positions.size(); i++) {
    const std::optional<std::string> id =
        glyph_id(record.font, glyphs[i], record.size_px);
    if (!id.has_value()) {
      outlined = false;
      break;
    }
    uses.push_back("<use xlink:href=\"#" + *id + "\" x=\"" +
                   number_text(record.origin.x + positions[i].x) + "\" y=\"" +
                   number_text(record.origin.y + positions[i].y) + "\"/>");
  }
  // without outlines, the text if it can be written
  if (!outlined) {
    (void)write_text_run(op);
    return;
  }
  std::string group = "<g fill=\"" + hex_color(record.color) + "\"";
  if (record.color.a < 1) {
    group += " fill-opacity=\"" + number_text(record.color.a) + "\"";
  }
  group += bold_stroke(op);
  open_element(group + ">");
  for (const std::string& use : uses) {
    write_element(use);
  }
  close_element("</g>");
}

// A stroked rectangle, inside it (6.1): its center line half the width in.
void Writer::write_stroke_rect(const Op& op) {
  const auto& record = op.as<RectRecord>();
  const float half = record.paint.stroke_width / 2;
  const Rect r = {record.rect.x0 + half, record.rect.y0 + half,
                  record.rect.x1 - half, record.rect.y1 - half};
  if (r.x1 < r.x0 || r.y1 < r.y0) {
    return;
  }
  write_element("<rect x=\"" + number_text(r.x0) + "\" y=\"" +
                number_text(r.y0) + "\" width=\"" + number_text(r.x1 - r.x0) +
                "\" height=\"" + number_text(r.y1 - r.y0) + "\"" +
                stroke_attributes(record.paint, record.paint.stroke_width) +
                " shape-rendering=\"crispEdges\"/>");
}

// A stroked rounded rectangle, inset by half the stroke width.
void Writer::write_stroke_rrect(const Op& op) {
  const auto& record = op.as<RRectRecord>();
  const float half = record.paint.stroke_width / 2;
  const Radii& radii = record.rrect.radii;
  const RRect inset = {.rect = record.rrect.rect.inset_by_copy(half, half),
                       .radii = {.tl = std::max(0.0F, radii.tl - half),
                                 .tr = std::max(0.0F, radii.tr - half),
                                 .br = std::max(0.0F, radii.br - half),
                                 .bl = std::max(0.0F, radii.bl - half)}};
  if (inset.rect.is_empty()) {
    return;
  }
  write_element("<path d=\"" + rrect_path(inset) + "\"" +
                stroke_attributes(record.paint, record.paint.stroke_width) +
                crisp_attribute(record.paint) + "/>");
}

// A stroked elliptical arc as a <path>.
void Writer::write_stroke_arc(const Op& op) {
  const auto& record = op.as<ArcRecord>();
  const Rect& oval = record.oval;
  const float rx = (oval.x1 - oval.x0) / 2;
  const float ry = (oval.y1 - oval.y0) / 2;
  const float sweep = std::clamp(record.sweep_deg, -360.0F, 360.0F);
  std::string d = "M" + point_text(on_ellipse(oval, record.start_deg));
  // a full turn as two halves; SVG cannot draw an arc to its start
  const int halves = std::abs(sweep) >= 360 ? 2 : 1;
  const float step = sweep / static_cast<float>(halves);
  for (int i = 1; i <= halves; i++) {
    d += "A" + number_text(rx) + " " + number_text(ry) + " 0 " +
         (std::abs(step) > 180 ? "1" : "0") + " " + (step > 0 ? "1" : "0") +
         " " +
         point_text(on_ellipse(
             oval, record.start_deg + (step * static_cast<float>(i))));
  }
  const auto cap = static_cast<Paint::Cap>(record.paint.cap);
  write_element("<path d=\"" + d + "\"" +
                stroke_attributes(record.paint, record.paint.stroke_width) +
                " stroke-linecap=\"" + cap_name(cap) + "\"" +
                crisp_attribute(record.paint) + "/>");
}

// One line of a draw_lines operation: a horizontal or vertical one without
// round caps as a <rect>, any other as a <line>.
void Writer::write_line(const Line& line, Paint::Cap cap, float width) {
  const float half = width / 2;
  const bool horizontal = line.p0.y == line.p1.y;
  const bool vertical = line.p0.x == line.p1.x;
  const std::string color = hex_color(line.color);
  const std::string opacity =
      line.color.a < 1 ? "\" fill-opacity=\"" + number_text(line.color.a) : "";
  if ((horizontal || vertical) && cap != Paint::Cap::round) {
    // rule A3, as the render backends draw it
    const float extend = cap == Paint::Cap::square ? half : 0;
    const float x_min = std::min(line.p0.x, line.p1.x);
    const float x_max = std::max(line.p0.x, line.p1.x);
    const float y_min = std::min(line.p0.y, line.p1.y);
    const float y_max = std::max(line.p0.y, line.p1.y);
    const Rect r =
        horizontal && !(vertical && cap == Paint::Cap::butt)
            ? Rect{x_min - extend, y_min - half, x_max + extend, y_max + half}
            : Rect{x_min - half, y_min - extend, x_max + half, y_max + extend};
    if (r.x1 <= r.x0 || r.y1 <= r.y0) {
      return;
    }
    // NOLINTBEGIN(performance-inefficient-string-concatenation): one
    // element per line, as the other elements are written
    write_element("<rect x=\"" + number_text(r.x0) + "\" y=\"" +
                  number_text(r.y0) + "\" width=\"" + number_text(r.x1 - r.x0) +
                  "\" height=\"" + number_text(r.y1 - r.y0) + "\" fill=\"" +
                  color + opacity + R"(" shape-rendering="crispEdges"/>)");
    // NOLINTEND(performance-inefficient-string-concatenation)
    return;
  }
  std::string element = "<line x1=\"" + number_text(line.p0.x) + "\" y1=\"" +
                        number_text(line.p0.y) + "\" x2=\"" +
                        number_text(line.p1.x) + "\" y2=\"" +
                        number_text(line.p1.y) + "\" stroke=\"" + color + "\"";
  if (line.color.a < 1) {
    element += " stroke-opacity=\"" + number_text(line.color.a) + "\"";
  }
  write_element(element + " stroke-width=\"" + number_text(width) +
                "\" stroke-linecap=\"" + cap_name(cap) + "\"/>");
}

// The lines of a draw_lines operation, one element each.
void Writer::write_lines(const Op& op) {
  const auto& record = op.as<LinesRecord>();
  const auto cap = static_cast<Paint::Cap>(record.cap);
  for (const Line& line : op.lines()) {
    write_line(line, cap, record.width);
  }
}

// An image as a <use> of its definition, translated and scaled to its
// destination.
void Writer::write_image(const Op& op) {
  const auto& record = op.as<ImageRecord>();
  const std::optional<std::string> id = image_id(record.image, record.src);
  if (!id.has_value()) {
    return;
  }
  const Rect& src = record.src;
  const Rect& dst = record.dst;
  const float scale_x = (dst.x1 - dst.x0) / std::max(src.x1 - src.x0, 1e-6F);
  const float scale_y = (dst.y1 - dst.y0) / std::max(src.y1 - src.y0, 1e-6F);
  std::string element = "<use xlink:href=\"#" + *id +
                        "\" transform=\"translate(" + number_text(dst.x0) +
                        " " + number_text(dst.y0) + ")";
  if (scale_x != 1 || scale_y != 1) {
    element +=
        " scale(" + number_text(scale_x) + " " + number_text(scale_y) + ")";
  }
  element += "\"";
  if (record.alpha < 1) {
    element += " opacity=\"" + number_text(record.alpha) + "\"";
  }
  write_element(element + "/>");
}

// A glyph run, in a rotated group when it is turned.
void Writer::write_turned_glyph_run(const Op& op) {
  if (op.turn() == QuarterTurn::none) {
    write_glyph_run(op);
    return;
  }
  // turned clockwise around its origin (extended profile)
  const Point origin = op.as<GlyphRunRecord>().origin;
  open_element("<g transform=\"rotate(" +
               number_text(static_cast<float>(op.turn()) * 90.0F) + " " +
               number_text(origin.x) + " " + number_text(origin.y) + ")\">");
  write_glyph_run(op);
  close_element("</g>");
}

// A nested list in a translated group. No list from the Canvas or from
// deserialize() nests deeper than DisplayList::max_depth; the check keeps
// the recursion within it whatever the list.
void Writer::write_nested_list(const DisplayList& list, const Op& op,
                               int depth) {
  const auto& record = op.as<ListRecord>();
  if (depth >= DisplayList::max_depth ||
      record.child >= list.children().size()) {
    return;
  }
  open_element("<g transform=\"translate(" + number_text(record.offset.x) +
               " " + number_text(record.offset.y) + ")\">");
  write_list(*list.children()[record.child], depth + 1);
  close_element("</g>");
}

// A filled path, with its fill rule.
void Writer::write_fill_path(const Op& op) {
  const auto& record = op.as<PathRecord>();
  const char* rule =
      static_cast<FillRule>(record.fill_rule) == FillRule::even_odd
          ? " fill-rule=\"evenodd\""
          : "";
  write_element("<path d=\"" + path_data(op.path_verbs(), op.path_points()) +
                "\"" + rule + fill_attributes(record.paint) +
                crisp_attribute(record.paint) + "/>");
}

void Writer::write_op(const DisplayList& list, const Op& op, int depth) {
  switch (op.code()) {
    case OpCode::fill_rect: {
      const auto& record = op.as<RectRecord>();
      const Rect& r = record.rect;
      write_element(
          "<rect x=\"" + number_text(r.x0) + "\" y=\"" + number_text(r.y0) +
          "\" width=\"" + number_text(r.x1 - r.x0) + "\" height=\"" +
          number_text(r.y1 - r.y0) + "\"" + fill_attributes(record.paint) +
          " shape-rendering=\"crispEdges\"/>");
      break;
    }
    case OpCode::fill_rrect: {
      const auto& record = op.as<RRectRecord>();
      write_element("<path d=\"" + rrect_path(record.rrect) + "\"" +
                    fill_attributes(record.paint) +
                    crisp_attribute(record.paint) + "/>");
      break;
    }
    case OpCode::fill_ring: {
      const auto& record = op.as<RingRecord>();
      write_element("<path d=\"" + rrect_path(record.outer) +
                    rrect_path(record.inner) + R"(" fill-rule="evenodd")" +
                    fill_attributes(record.paint) +
                    crisp_attribute(record.paint) + "/>");
      break;
    }
    case OpCode::fill_ellipse: {
      const auto& record = op.as<RectRecord>();
      const Rect& r = record.rect;
      write_element("<ellipse cx=\"" + number_text((r.x0 + r.x1) / 2) +
                    "\" cy=\"" + number_text((r.y0 + r.y1) / 2) + "\" rx=\"" +
                    number_text((r.x1 - r.x0) / 2) + "\" ry=\"" +
                    number_text((r.y1 - r.y0) / 2) + "\"" +
                    fill_attributes(record.paint) +
                    crisp_attribute(record.paint) + "/>");
      break;
    }
    case OpCode::fill_convex_polygon: {
      const auto& record = op.as<PointsRecord>();
      write_element("<polygon points=\"" + points_text(op.points()) + "\"" +
                    fill_attributes(record.paint) +
                    crisp_attribute(record.paint) + "/>");
      break;
    }
    case OpCode::stroke_rect:
      write_stroke_rect(op);
      break;
    case OpCode::stroke_rrect:
      write_stroke_rrect(op);
      break;
    case OpCode::stroke_polyline: {
      const auto& record = op.as<PointsRecord>();
      const auto cap = static_cast<Paint::Cap>(record.paint.cap);
      const auto join = static_cast<Paint::Join>(record.paint.join);
      write_element(std::string(record.closed != 0 ? "<polygon" : "<polyline") +
                    " points=\"" + points_text(op.points()) + "\"" +
                    stroke_attributes(record.paint, record.paint.stroke_width) +
                    " stroke-linecap=\"" + cap_name(cap) +
                    "\" stroke-linejoin=\"" + join_name(join) + "\"" +
                    crisp_attribute(record.paint) + "/>");
      break;
    }
    case OpCode::stroke_arc:
      write_stroke_arc(op);
      break;
    case OpCode::draw_lines:
      write_lines(op);
      break;
    case OpCode::draw_image:
      write_image(op);
      break;
    case OpCode::draw_glyph_run:
      write_turned_glyph_run(op);
      break;
    case OpCode::draw_list:
      write_nested_list(list, op, depth);
      break;
    case OpCode::fill_path:
      write_fill_path(op);
      break;
    case OpCode::stroke_path: {
      const auto& record = op.as<PathRecord>();
      const auto cap = static_cast<Paint::Cap>(record.paint.cap);
      const auto join = static_cast<Paint::Join>(record.paint.join);
      write_element(
          "<path d=\"" + path_data(op.path_verbs(), op.path_points()) + "\"" +
          stroke_attributes(record.paint, record.paint.stroke_width) +
          " stroke-linecap=\"" + cap_name(cap) + "\" stroke-linejoin=\"" +
          join_name(join) + "\"" + crisp_attribute(record.paint) + "/>");
      break;
    }
    default:
      // unknown opcodes are skipped (specification 12)
      break;
  }
}

// The operations of \a list, each run of them with the same clip region in
// a group clipped to it, inside a group for each of its rounded rectangles
// (Canvas::clip_rrect()).
void Writer::write_list(const DisplayList& list, int depth) {
  std::uint32_t clip = UINT32_MAX;
  int open = 0;
  const auto close_all = [this, &open] {
    for (; open > 0; open--) {
      close_element("</g>");
    }
  };
  for (const Op& op : list.ops()) {
    if (op.clip_index() != clip) {
      close_all();
      clip = op.clip_index();
      open_element("<g clip-path=\"url(#" + clip_id(list.clip(clip)) + ")\">");
      open++;
      for (const RRect& shape : list.clip_shapes(clip)) {
        open_element("<g clip-path=\"url(#" + clip_shape_id(shape) + ")\">");
        open++;
      }
    }
    write_op(list, op, depth);
  }
  close_all();
}

std::string Writer::document(const Rect& bounds) const {
  const char* newline = options_.pretty ? "\n" : "";
  std::string svg =
      "<svg xmlns=\"http://www.w3.org/2000/svg\" "
      "xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\"" +
      number_text((bounds.x1 - bounds.x0) * options_.scale) + "\" height=\"" +
      number_text((bounds.y1 - bounds.y0) * options_.scale) + "\" viewBox=\"" +
      number_text(bounds.x0) + " " + number_text(bounds.y0) + " " +
      number_text(bounds.x1 - bounds.x0) + " " +
      number_text(bounds.y1 - bounds.y0) + "\">" + newline;
  if (!defs_.empty()) {
    svg += std::string(options_.pretty ? "  " : "") + "<defs>" + newline +
           defs_ + (options_.pretty ? "  " : "") + "</defs>" + newline;
  }
  return svg + body_ + "</svg>" + newline;
}

}  // namespace

SvgExportBackend::SvgExportBackend(const text::TextSystem* text)
    : text_(text) {}

extension::Caps SvgExportBackend::capabilities() const {
  extension::Caps caps;
  caps.bezier_paths = true;
  caps.concave_polygons = true;
  return caps;
}

std::expected<void, Error> SvgExportBackend::write(
    const DisplayList& list, const Rect& bounds, std::ostream& out,
    const ExportOptions& options) {
  if (!bounds.is_finite() || bounds.is_empty()) {
    return failure(ErrorCode::invalid_argument,
                   "the bounds of an export must not be empty");
  }
  if (!(options.scale > 0) || !std::isfinite(options.scale)) {
    return failure(ErrorCode::invalid_argument,
                   "the scale of an export must be positive");
  }
  Writer writer(text_ != nullptr ? *text_ : text::TextSystem::get_default(),
                options);
  writer.write_list(list, 0);
  const std::string document = writer.document(bounds);
  // The stream is the caller's and may throw for a failure (exceptions());
  // that is the io_error of write() like any other. What a stream buffer of
  // the caller throws is not known: all of it.
  try {
    out << document;
  } catch (...) {
    return failure(ErrorCode::io_error, "the SVG could not be written");
  }
  if (!out) {
    return failure(ErrorCode::io_error, "the SVG could not be written");
  }
  return {};
}

std::expected<std::string, Error> export_svg(const DisplayList& list,
                                             const Rect& bounds,
                                             const ExportOptions& options,
                                             const text::TextSystem* text) {
  std::ostringstream out;
  SvgExportBackend backend(text);
  if (auto exported = backend.write(list, bounds, out, options); !exported) {
    return std::unexpected(exported.error());
  }
  return out.str();
}

}  // namespace ngui::gfx
