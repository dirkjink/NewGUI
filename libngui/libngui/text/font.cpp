/*
 * Copyright 2001-2016, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * NewGUI's BFont (see Font.h): Haiku's API over the text system instead of
 * the app_server. Family and style are kept by name and resolved against
 * TextSystem::get_default() when the font is measured.
 */

#include <algorithm>
#include <array>
#include <libngui/text/font.hpp>

#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <libngui/error.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/shape.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/text/unicode_block.hpp>

namespace ngui::text {

namespace {

// The style \a family / \a style of \a text, or nullptr.
const FontFamilyStyle* find_style(const std::vector<FontFamilyStyle>& styles,
                                  std::string_view family,
                                  std::string_view style) {
  for (const FontFamilyStyle& entry : styles) {
    if (entry.family == family && entry.style == style) {
      return &entry;
    }
  }
  return nullptr;
}

// The style of \a family whose face has the bold and italic of \a face, or
// nullptr.
const FontFamilyStyle* find_face(const std::vector<FontFamilyStyle>& styles,
                                 std::string_view family, FontFaceFlags face) {
  const bool bold = face.has(FontFace::bold);
  const bool italic = face.has(FontFace::italic);
  for (const FontFamilyStyle& entry : styles) {
    if (entry.family == family && entry.face.has(FontFace::bold) == bold &&
        entry.face.has(FontFace::italic) == italic) {
      return &entry;
    }
  }
  return nullptr;
}

}  // namespace

Font::Font() : Font(plain()) {}

Font Font::plain() { return of_role(FontRole::plain); }

Font Font::bold() { return of_role(FontRole::bold); }

Font Font::fixed() { return of_role(FontRole::fixed); }

Font Font::of_role(FontRole role) {
  const TextSystem& text = TextSystem::get_default();
  const FontSpec spec = text.role_font(role);
  for (const FontFamilyStyle& entry : text.styles()) {
    if (entry.font == spec.font) {
      return {entry.family, entry.style, spec.size};
    }
  }
  return {{}, {}, spec.size};
}

Font::Font(std::string family, std::string style, float size)
    : family_(std::move(family)), style_(std::move(style)), size_(size) {}

std::expected<void, Error> Font::set_family_and_style(std::string_view family,
                                                      std::string_view style) {
  const std::vector<FontFamilyStyle> styles =
      TextSystem::get_default().styles();
  if (family.empty()) {
    family = family_;
  }

  const FontFamilyStyle* found = nullptr;
  if (style.empty()) {
    found = find_face(styles, family, FontFace::regular);
    if (found == nullptr) {
      const auto first =
          std::ranges::find_if(styles, [family](const FontFamilyStyle& entry) {
            return entry.family == family;
          });
      if (first != styles.end()) {
        found = &*first;
      }
    }
  } else {
    found = find_style(styles, family, style);
  }

  if (found == nullptr) {
    return failure(ErrorCode::not_found, "no such font family or style");
  }

  family_ = found->family;
  style_ = found->style;
  return {};
}

std::expected<void, Error> Font::set_family_and_face(std::string_view family,
                                                     FontFaceFlags face) {
  const std::vector<FontFamilyStyle> styles =
      TextSystem::get_default().styles();
  if (family.empty()) {
    family = family_;
  }

  const FontFamilyStyle* found = find_face(styles, family, face);
  if (found == nullptr) {
    return failure(ErrorCode::not_found, "no such font family or face");
  }

  family_ = found->family;
  style_ = found->style;
  return {};
}

void Font::set_size(float size) {
  // not infinity either: no text can be laid out in it
  const bool valid = size > 0 && std::isfinite(size);
  assert(valid && "Font::set_size(): not above 0 or not finite");
  if (valid) {
    size_ = size;
  }
}

void Font::set_spacing(FontSpacing spacing) { spacing_ = spacing; }

FontSpacing Font::spacing() const { return spacing_; }

void Font::set_false_bold_width(float width) {
  const bool valid = width >= 0 && std::isfinite(width);
  assert(valid && "Font::set_false_bold_width(): below 0 or not finite");
  if (valid) {
    false_bold_width_ = width;
  }
}

float Font::false_bold_width() const { return false_bold_width_; }

std::expected<void, Error> Font::set_face(FontFaceFlags face) {
  return set_family_and_face(family_, face);
}

void Font::get_family_and_style(std::string* family, std::string* style) const {
  if (family != nullptr) {
    *family = family_;
  }
  if (style != nullptr) {
    *style = style_;
  }
}

float Font::size() const { return size_; }

FontFaceFlags Font::face() const {
  const std::optional<FontFamilyStyle> entry =
      TextSystem::get_default().style(family_, style_);
  return entry.has_value() ? entry->face : FontFaceFlags(FontFace::regular);
}

bool Font::is_fixed() const {
  const std::optional<FontFamilyStyle> entry =
      TextSystem::get_default().style(family_, style_);
  return entry.has_value() && entry->fixed;
}

void Font::get_height(FontHeight* height) const {
  if (height != nullptr) {
    *height = TextSystem::get_default().height(spec());
  }
}

float Font::string_width(std::string_view string) const {
  return TextSystem::get_default().string_width(string, spec());
}

void Font::truncate_string(std::string* in_out, TruncationMode mode,
                           float width) const {
  if (in_out == nullptr) {
    return;
  }
  std::string shown =
      TextSystem::get_default().truncate(*in_out, width, mode, spec());
  TextSystem::report_truncation(*in_out, shown);
  *in_out = std::move(shown);
}

// #pragma mark - measuring characters

namespace {

// Haiku's GlyphLayoutEngine::IsWhiteSpace()
bool is_white_space(std::string_view character) {
  constexpr auto spaces = std::to_array<std::string_view>(
      {"\t", "\v", "\f", " ", "\u00a0", "\n", "\r", "\u2028", "\u2029"});
  return std::ranges::find(spaces, character) != spaces.end();
}

// The characters of \a text: a lead byte and its continuation bytes each.
std::vector<std::string_view> split_characters(std::string_view text) {
  std::vector<std::string_view> characters;
  std::size_t start = 0;
  for (std::size_t i = 1; i <= text.size(); i++) {
    if (i == text.size() ||
        (static_cast<unsigned char>(text[i]) & 0xc0) != 0x80) {
      characters.push_back(text.substr(start, i - start));
      start = i;
    }
  }
  return characters;
}

// One character shaped alone: its advance, the box of its glyphs' outlines
// from its origin (empty without one) and the outline itself.
struct Laid {
  float advance = 0;
  gfx::Rect bounds = {0, 0, 0, 0};
  gfx::Path outline;
  bool has_glyph = false;
  bool in_font = false;
};

Laid lay_out(std::string_view character, const FontSpec& spec) {
  const TextSystem& text = TextSystem::get_default();
  const ShapedText shaped = text.shape(character, spec);
  Laid laid;
  laid.advance = shaped.advance;
  laid.in_font = !shaped.glyphs.empty();
  bool first = true;
  for (std::size_t i = 0; i < shaped.glyphs.size(); i++) {
    const gfx::FontId font = shaped.font_of(i);
    if (shaped.glyphs[i] != 0) {
      laid.has_glyph = true;
    }
    if (shaped.glyphs[i] == 0 || font != spec.font) {
      laid.in_font = false;
    }
    const std::optional<gfx::Path> outline =
        text.glyph_outline(font, shaped.glyphs[i], spec.size);
    if (!outline.has_value()) {
      continue;
    }
    const gfx::Point at =
        i < shaped.positions.size() ? shaped.positions[i] : gfx::Point{0, 0};
    const std::span<const gfx::PathVerb> verbs = outline->verbs();
    const std::span<const gfx::Point> points = outline->points();
    std::size_t point = 0;
    const auto next = [&]() {
      const gfx::Point p = points[point++];
      return gfx::Point{p.x + at.x, p.y + at.y};
    };
    for (const gfx::PathVerb verb : verbs) {
      switch (verb) {
        case gfx::PathVerb::move:
          laid.outline.move_to(next());
          break;
        case gfx::PathVerb::line:
          laid.outline.line_to(next());
          break;
        case gfx::PathVerb::cubic: {
          const gfx::Point c1 = next();
          const gfx::Point c2 = next();
          laid.outline.cubic_to(c1, c2, next());
          break;
        }
        case gfx::PathVerb::close:
          laid.outline.close();
          break;
      }
    }
    if (outline->points().empty()) {
      continue;
    }
    gfx::Rect box = outline->bounds();
    box = {box.x0 + at.x, box.y0 + at.y, box.x1 + at.x, box.y1 + at.y};
    laid.bounds = first ? box : (laid.bounds | box);
    first = false;
  }
  return laid;
}

// The advance of \a character with \a delta (Haiku's escapement_delta).
float with_delta(float advance, std::string_view character,
                 const EscapementDelta* delta) {
  if (delta == nullptr) {
    return advance;
  }
  return advance + (is_white_space(character) ? delta->space : delta->nonspace);
}

}  // namespace

gfx::Rect Font::bounding_box() const {
  return TextSystem::get_default().font_bounds(spec());
}

std::vector<std::string> Font::get_truncated_strings(
    std::span<const std::string_view> strings, TruncationMode mode,
    float width) const {
  std::vector<std::string> truncated;
  for (const std::string_view string : strings) {
    std::string shown(string);
    truncate_string(&shown, mode, width);
    truncated.push_back(std::move(shown));
  }
  return truncated;
}

std::vector<float> Font::get_string_widths(
    std::span<const std::string_view> strings) const {
  std::vector<float> widths;
  for (const std::string_view string : strings) {
    widths.push_back(string_width(string));
  }
  return widths;
}

std::vector<float> Font::get_escapements(std::string_view characters,
                                         const EscapementDelta* delta) const {
  const FontSpec font_spec = spec();
  std::vector<float> escapements;
  for (const std::string_view character : split_characters(characters)) {
    const Laid laid = lay_out(character, font_spec);
    escapements.push_back(font_spec.size > 0
                              ? with_delta(laid.advance, character, delta) /
                                    font_spec.size
                              : 0);
  }
  return escapements;
}

std::vector<EdgeInfo> Font::get_edges(std::string_view characters) const {
  const FontSpec font_spec = spec();
  std::vector<EdgeInfo> edges;
  for (const std::string_view character : split_characters(characters)) {
    const Laid laid = lay_out(character, font_spec);
    if (laid.outline.points().empty() || !(font_spec.size > 0)) {
      edges.push_back({});
      continue;
    }
    edges.push_back({laid.bounds.x0 / font_spec.size,
                     (laid.bounds.x1 - laid.advance) / font_spec.size});
  }
  return edges;
}

std::vector<gfx::Rect> Font::get_bounding_boxes_as_glyphs(
    std::string_view characters, FontMetricMode /* mode*/) const {
  const FontSpec font_spec = spec();
  std::vector<gfx::Rect> boxes;
  for (const std::string_view character : split_characters(characters)) {
    boxes.push_back(lay_out(character, font_spec).bounds);
  }
  return boxes;
}

std::vector<gfx::Rect> Font::get_bounding_boxes_as_string(
    std::string_view characters, FontMetricMode /* mode*/,
    const EscapementDelta* delta) const {
  const FontSpec font_spec = spec();
  std::vector<gfx::Rect> boxes;
  float x = 0;
  for (const std::string_view character : split_characters(characters)) {
    const Laid laid = lay_out(character, font_spec);
    gfx::Rect box = laid.bounds;
    if (!laid.outline.points().empty()) {
      box = {box.x0 + x, box.y0, box.x1 + x, box.y1};
    }
    boxes.push_back(box);
    x += with_delta(laid.advance, character, delta);
  }
  return boxes;
}

std::vector<gfx::Rect> Font::get_bounding_boxes_for_strings(
    std::span<const std::string_view> strings, FontMetricMode mode,
    std::span<const EscapementDelta> deltas) const {
  std::vector<gfx::Rect> boxes;
  for (std::size_t i = 0; i < strings.size(); i++) {
    const EscapementDelta* delta = i < deltas.size() ? &deltas[i] : nullptr;
    gfx::Rect box = {0, 0, 0, 0};
    bool first = true;
    const std::vector<gfx::Rect> each =
        get_bounding_boxes_as_string(strings[i], mode, delta);
    for (const gfx::Rect& rect : each) {
      if (rect.is_empty()) {
        continue;
      }
      box = first ? rect : (box | rect);
      first = false;
    }
    boxes.push_back(box);
  }
  return boxes;
}

std::vector<std::unique_ptr<gfx::Shape>> Font::get_glyph_shapes(
    std::string_view characters) const {
  const FontSpec font_spec = spec();
  std::vector<std::unique_ptr<gfx::Shape>> shapes;
  for (const std::string_view character : split_characters(characters)) {
    const Laid laid = lay_out(character, font_spec);
    auto shape = std::make_unique<gfx::Shape>();
    const std::span<const gfx::Point> points = laid.outline.points();
    std::size_t point = 0;
    for (const gfx::PathVerb verb : laid.outline.verbs()) {
      switch (verb) {
        case gfx::PathVerb::move:
          shape->move_to(points[point++]);
          break;
        case gfx::PathVerb::line:
          shape->line_to(points[point++]);
          break;
        case gfx::PathVerb::cubic:
          shape->bezier_to(points[point], points[point + 1], points[point + 2]);
          point += 3;
          break;
        case gfx::PathVerb::close:
          shape->close();
          break;
      }
    }
    shapes.push_back(std::move(shape));
  }
  return shapes;
}

std::vector<bool> Font::get_has_glyphs(std::string_view characters,
                                       bool use_fallbacks) const {
  const FontSpec font_spec = spec();
  std::vector<bool> has;
  for (const std::string_view character : split_characters(characters)) {
    const Laid laid = lay_out(character, font_spec);
    has.push_back(use_fallbacks ? laid.has_glyph : laid.in_font);
  }
  return has;
}

UnicodeBlock Font::blocks() const {
  const std::optional<std::vector<CodePointRange>> ranges =
      TextSystem::get_default().code_points(spec().font);
  if (!ranges) {
    return {~std::uint64_t{0}, ~std::uint64_t{0}};
  }

  // each block that a range of the font overlaps; both lists ascend
  UnicodeBlock blocks;
  std::size_t at = 0;
  for (const UnicodeBlockRange& block : unicode_block_ranges) {
    while (at < ranges->size() && (*ranges)[at].last < block.start) {
      at++;
    }
    if (at == ranges->size()) {
      break;
    }
    if ((*ranges)[at].first <= block.end) {
      blocks = blocks | block.block;
    }
  }
  return blocks;
}

bool Font::includes_block(char32_t start, char32_t end) const {
  const std::optional<std::vector<CodePointRange>> ranges =
      TextSystem::get_default().code_points(spec().font);
  if (!ranges) {
    return false;
  }
  return std::ranges::any_of(*ranges,
                             [start, end](const CodePointRange& range) {
                               return range.first <= end && range.last >= start;
                             });
}

std::expected<void, Error> Font::load_font(const std::filesystem::path& file,
                                           std::uint32_t index) {
  const std::expected<FontFamilyStyle, Error> added =
      TextSystem::get_default().add_font(file, index);
  if (!added) {
    return std::unexpected(added.error());
  }
  family_ = added->family;
  style_ = added->style;
  return {};
}

std::expected<void, Error> Font::load_font(std::span<const std::byte> data,
                                           std::uint32_t index) {
  const std::expected<FontFamilyStyle, Error> added =
      TextSystem::get_default().add_font(data, index);
  if (!added) {
    return std::unexpected(added.error());
  }
  family_ = added->family;
  style_ = added->style;
  return {};
}

std::expected<void, Error> Font::unload_font() {
  if (std::expected<void, Error> removed =
          TextSystem::get_default().remove_font(family_, style_);
      !removed) {
    return removed;
  }
  // the plain font, at this size (Haiku: family, style and face)
  const Font plain_font = plain();
  family_ = plain_font.family_;
  style_ = plain_font.style_;
  return {};
}

FontSpec Font::spec() const {
  const TextSystem& text = TextSystem::get_default();
  if (const std::optional<FontFamilyStyle> entry =
          text.style(family_, style_)) {
    return {.font = entry->font,
            .size = size_,
            .spacing = spacing_,
            .false_bold_width = false_bold_width_};
  }

  // a font the text system does not have: its plain font
  return {.font = text.role_font(FontRole::plain).font,
          .size = size_,
          .spacing = spacing_,
          .false_bold_width = false_bold_width_};
}

bool Font::operator==(const Font& other) const {
  return family_ == other.family_ && style_ == other.style_ &&
         size_ == other.size_ && spacing_ == other.spacing_ &&
         false_bold_width_ == other.false_bold_width_;
}

std::vector<std::string> Font::families() {
  std::vector<std::string> families;
  for (const FontFamilyStyle& entry : TextSystem::get_default().styles()) {
    if (std::ranges::find(families, entry.family) == families.end()) {
      families.push_back(entry.family);
    }
  }
  return families;
}

std::vector<std::string> Font::styles(std::string_view family) {
  std::vector<std::string> styles;
  for (const FontFamilyStyle& entry : TextSystem::get_default().styles()) {
    if (entry.family == family) {
      styles.push_back(entry.style);
    }
  }
  return styles;
}

}  // namespace ngui::text
