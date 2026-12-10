/*
 * Copyright 2001-2016, Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * NewGUI's BFont (see Font.h): Haiku's API over the text system instead of
 * the app_server. Family and style are kept by name and resolved against
 * TextSystem::Default() when the font is measured.
 */

#include <libngui/text/font.hpp>

#include <algorithm>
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

#include <libngui/gfx/path.hpp>
#include <libngui/gfx/shape.hpp>

namespace ngui {

namespace {

// The style \a family / \a style of \a text, or nullptr.
const FontFamilyStyle* FindStyle(const std::vector<FontFamilyStyle>& styles,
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
const FontFamilyStyle* FindFace(const std::vector<FontFamilyStyle>& styles,
                                std::string_view family, BFontFaceFlags face) {
  const bool bold = face.Has(BFontFace::Bold);
  const bool italic = face.Has(BFontFace::Italic);
  for (const FontFamilyStyle& entry : styles) {
    if (entry.family == family && entry.face.Has(BFontFace::Bold) == bold &&
        entry.face.Has(BFontFace::Italic) == italic) {
      return &entry;
    }
  }
  return nullptr;
}

}  // namespace

BFont::BFont() : BFont(Plain()) {}

BFont BFont::Plain() { return OfRole(FontRole::Plain); }

BFont BFont::Bold() { return OfRole(FontRole::Bold); }

BFont BFont::Fixed() { return OfRole(FontRole::Fixed); }

BFont BFont::OfRole(FontRole role) {
  const TextSystem& text = TextSystem::Default();
  const FontSpec spec = text.RoleFont(role);
  for (const FontFamilyStyle& entry : text.Styles()) {
    if (entry.font == spec.font) {
      return BFont(entry.family, entry.style, spec.size);
    }
  }
  return BFont({}, {}, spec.size);
}

BFont::BFont(std::string family, std::string style, float size)
    : fFamily(std::move(family)), fStyle(std::move(style)), fSize(size) {}

std::expected<void, Error> BFont::SetFamilyAndStyle(std::string_view family,
                                                    std::string_view style) {
  const std::vector<FontFamilyStyle> styles = TextSystem::Default().Styles();
  if (family.empty()) {
    family = fFamily;
  }

  const FontFamilyStyle* found = nullptr;
  if (style.empty()) {
    found = FindFace(styles, family, BFontFace::Regular);
    if (found == nullptr) {
      const auto first = std::find_if(styles.begin(), styles.end(),
                                      [family](const FontFamilyStyle& entry) {
                                        return entry.family == family;
                                      });
      if (first != styles.end()) {
        found = &*first;
      }
    }
  } else {
    found = FindStyle(styles, family, style);
  }

  if (found == nullptr) {
    return Failure(ErrorCode::NotFound, "no such font family or style");
  }

  fFamily = found->family;
  fStyle = found->style;
  return {};
}

std::expected<void, Error> BFont::SetFamilyAndFace(std::string_view family,
                                                   BFontFaceFlags face) {
  const std::vector<FontFamilyStyle> styles = TextSystem::Default().Styles();
  if (family.empty()) {
    family = fFamily;
  }

  const FontFamilyStyle* found = FindFace(styles, family, face);
  if (found == nullptr) {
    return Failure(ErrorCode::NotFound, "no such font family or face");
  }

  fFamily = found->family;
  fStyle = found->style;
  return {};
}

void BFont::SetSize(float size) {
  // not infinity either: no text can be laid out in it
  if (size > 0 && std::isfinite(size)) {
    fSize = size;
  }
}

void BFont::SetSpacing(BFontSpacing spacing) { fSpacing = spacing; }

BFontSpacing BFont::Spacing() const { return fSpacing; }

void BFont::SetFalseBoldWidth(float width) {
  fFalseBoldWidth = std::isfinite(width) && width > 0 ? width : 0;
}

float BFont::FalseBoldWidth() const { return fFalseBoldWidth; }

void BFont::SetFace(BFontFaceFlags face) {
  (void)SetFamilyAndFace(fFamily, face);
}

void BFont::GetFamilyAndStyle(std::string* family, std::string* style) const {
  if (family != nullptr) {
    *family = fFamily;
  }
  if (style != nullptr) {
    *style = fStyle;
  }
}

float BFont::Size() const { return fSize; }

BFontFaceFlags BFont::Face() const {
  const std::optional<FontFamilyStyle> entry =
      TextSystem::Default().Style(fFamily, fStyle);
  return entry.has_value() ? entry->face : BFontFaceFlags(BFontFace::Regular);
}

bool BFont::IsFixed() const {
  const std::optional<FontFamilyStyle> entry =
      TextSystem::Default().Style(fFamily, fStyle);
  return entry.has_value() && entry->fixed;
}

void BFont::GetHeight(FontHeight* height) const {
  if (height != nullptr) {
    *height = TextSystem::Default().Height(Spec());
  }
}

float BFont::StringWidth(std::string_view string) const {
  return TextSystem::Default().StringWidth(string, Spec());
}

void BFont::TruncateString(std::string* inOut, TruncationMode mode,
                           float width) const {
  if (inOut == nullptr) {
    return;
  }
  std::string shown =
      TextSystem::Default().Truncate(*inOut, width, mode, Spec());
  TextSystem::ReportTruncation(*inOut, shown);
  *inOut = std::move(shown);
}

// #pragma mark - measuring characters

namespace {

// Haiku's GlyphLayoutEngine::IsWhiteSpace()
bool IsWhiteSpace(std::string_view character) {
  for (const std::string_view space :
       {"\t", "\v", "\f", " ", "\u00a0", "\n", "\r", "\u2028", "\u2029"}) {
    if (character == space) {
      return true;
    }
  }
  return false;
}

// The characters of \a text: a lead byte and its continuation bytes each.
std::vector<std::string_view> Characters(std::string_view text) {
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
  bool hasGlyph = false;
  bool inFont = false;
};

Laid LayOut(std::string_view character, const FontSpec& spec) {
  const TextSystem& text = TextSystem::Default();
  const ShapedText shaped = text.Shape(character, spec);
  Laid laid;
  laid.advance = shaped.advance;
  laid.inFont = !shaped.glyphs.empty();
  bool first = true;
  for (std::size_t i = 0; i < shaped.glyphs.size(); i++) {
    const gfx::FontId font = shaped.FontOf(i);
    if (shaped.glyphs[i] != 0) {
      laid.hasGlyph = true;
    }
    if (shaped.glyphs[i] == 0 || font != spec.font) {
      laid.inFont = false;
    }
    const std::optional<gfx::Path> outline =
        text.GlyphOutline(font, shaped.glyphs[i], spec.size);
    if (!outline.has_value()) {
      continue;
    }
    const gfx::Point at =
        i < shaped.positions.size() ? shaped.positions[i] : gfx::Point{0, 0};
    const std::span<const gfx::PathVerb> verbs = outline->Verbs();
    const std::span<const gfx::Point> points = outline->Points();
    std::size_t point = 0;
    const auto next = [&]() {
      const gfx::Point p = points[point++];
      return gfx::Point{p.x + at.x, p.y + at.y};
    };
    for (const gfx::PathVerb verb : verbs) {
      switch (verb) {
        case gfx::PathVerb::Move:
          laid.outline.MoveTo(next());
          break;
        case gfx::PathVerb::Line:
          laid.outline.LineTo(next());
          break;
        case gfx::PathVerb::Cubic: {
          const gfx::Point c1 = next();
          const gfx::Point c2 = next();
          laid.outline.CubicTo(c1, c2, next());
          break;
        }
        case gfx::PathVerb::Close:
          laid.outline.Close();
          break;
      }
    }
    if (outline->Points().empty()) {
      continue;
    }
    gfx::Rect box = outline->Bounds();
    box = {box.x0 + at.x, box.y0 + at.y, box.x1 + at.x, box.y1 + at.y};
    laid.bounds = first ? box : (laid.bounds | box);
    first = false;
  }
  return laid;
}

// The advance of \a character with \a delta (Haiku's escapement_delta).
float WithDelta(float advance, std::string_view character,
                const BEscapementDelta* delta) {
  if (delta == nullptr) {
    return advance;
  }
  return advance + (IsWhiteSpace(character) ? delta->space : delta->nonspace);
}

}  // namespace

gfx::Rect BFont::BoundingBox() const {
  return TextSystem::Default().FontBounds(Spec());
}

std::vector<std::string> BFont::GetTruncatedStrings(
    std::span<const std::string_view> strings, TruncationMode mode,
    float width) const {
  std::vector<std::string> truncated;
  for (const std::string_view string : strings) {
    std::string shown(string);
    TruncateString(&shown, mode, width);
    truncated.push_back(std::move(shown));
  }
  return truncated;
}

std::vector<float> BFont::GetStringWidths(
    std::span<const std::string_view> strings) const {
  std::vector<float> widths;
  for (const std::string_view string : strings) {
    widths.push_back(StringWidth(string));
  }
  return widths;
}

std::vector<float> BFont::GetEscapements(std::string_view characters,
                                         const BEscapementDelta* delta) const {
  const FontSpec spec = Spec();
  std::vector<float> escapements;
  for (const std::string_view character : Characters(characters)) {
    const Laid laid = LayOut(character, spec);
    escapements.push_back(
        spec.size > 0 ? WithDelta(laid.advance, character, delta) / spec.size
                      : 0);
  }
  return escapements;
}

std::vector<BEdgeInfo> BFont::GetEdges(std::string_view characters) const {
  const FontSpec spec = Spec();
  std::vector<BEdgeInfo> edges;
  for (const std::string_view character : Characters(characters)) {
    const Laid laid = LayOut(character, spec);
    if (laid.outline.Points().empty() || !(spec.size > 0)) {
      edges.push_back({});
      continue;
    }
    edges.push_back({laid.bounds.x0 / spec.size,
                     (laid.bounds.x1 - laid.advance) / spec.size});
  }
  return edges;
}

std::vector<gfx::Rect> BFont::GetBoundingBoxesAsGlyphs(
    std::string_view characters, BFontMetricMode /* mode*/) const {
  const FontSpec spec = Spec();
  std::vector<gfx::Rect> boxes;
  for (const std::string_view character : Characters(characters)) {
    boxes.push_back(LayOut(character, spec).bounds);
  }
  return boxes;
}

std::vector<gfx::Rect> BFont::GetBoundingBoxesAsString(
    std::string_view characters, BFontMetricMode /* mode*/,
    const BEscapementDelta* delta) const {
  const FontSpec spec = Spec();
  std::vector<gfx::Rect> boxes;
  float x = 0;
  for (const std::string_view character : Characters(characters)) {
    const Laid laid = LayOut(character, spec);
    gfx::Rect box = laid.bounds;
    if (!laid.outline.Points().empty()) {
      box = {box.x0 + x, box.y0, box.x1 + x, box.y1};
    }
    boxes.push_back(box);
    x += WithDelta(laid.advance, character, delta);
  }
  return boxes;
}

std::vector<gfx::Rect> BFont::GetBoundingBoxesForStrings(
    std::span<const std::string_view> strings, BFontMetricMode mode,
    std::span<const BEscapementDelta> deltas) const {
  std::vector<gfx::Rect> boxes;
  for (std::size_t i = 0; i < strings.size(); i++) {
    const BEscapementDelta* delta = i < deltas.size() ? &deltas[i] : nullptr;
    gfx::Rect box = {0, 0, 0, 0};
    bool first = true;
    const std::vector<gfx::Rect> each =
        GetBoundingBoxesAsString(strings[i], mode, delta);
    for (std::size_t j = 0; j < each.size(); j++) {
      if (each[j].IsEmpty()) {
        continue;
      }
      box = first ? each[j] : (box | each[j]);
      first = false;
    }
    boxes.push_back(box);
  }
  return boxes;
}

std::vector<std::unique_ptr<BShape>> BFont::GetGlyphShapes(
    std::string_view characters) const {
  const FontSpec spec = Spec();
  std::vector<std::unique_ptr<BShape>> shapes;
  for (const std::string_view character : Characters(characters)) {
    const Laid laid = LayOut(character, spec);
    auto shape = std::make_unique<BShape>();
    const std::span<const gfx::Point> points = laid.outline.Points();
    std::size_t point = 0;
    for (const gfx::PathVerb verb : laid.outline.Verbs()) {
      switch (verb) {
        case gfx::PathVerb::Move:
          shape->MoveTo(points[point++]);
          break;
        case gfx::PathVerb::Line:
          shape->LineTo(points[point++]);
          break;
        case gfx::PathVerb::Cubic:
          shape->BezierTo(points[point], points[point + 1], points[point + 2]);
          point += 3;
          break;
        case gfx::PathVerb::Close:
          shape->Close();
          break;
      }
    }
    shapes.push_back(std::move(shape));
  }
  return shapes;
}

std::vector<bool> BFont::GetHasGlyphs(std::string_view characters,
                                      bool useFallbacks) const {
  const FontSpec spec = Spec();
  std::vector<bool> has;
  for (const std::string_view character : Characters(characters)) {
    const Laid laid = LayOut(character, spec);
    has.push_back(useFallbacks ? laid.hasGlyph : laid.inFont);
  }
  return has;
}

BUnicodeBlock BFont::Blocks() const {
  const std::optional<std::vector<CodePointRange>> ranges =
      TextSystem::Default().CodePoints(Spec().font);
  if (!ranges) {
    return {~std::uint64_t{0}, ~std::uint64_t{0}};
  }

  // each block that a range of the font overlaps; both lists ascend
  BUnicodeBlock blocks;
  std::size_t at = 0;
  for (const BUnicodeBlockRange& block : kUnicodeBlockRanges) {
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

bool BFont::IncludesBlock(char32_t start, char32_t end) const {
  const std::optional<std::vector<CodePointRange>> ranges =
      TextSystem::Default().CodePoints(Spec().font);
  if (!ranges) {
    return false;
  }
  return std::ranges::any_of(*ranges,
                             [start, end](const CodePointRange& range) {
                               return range.first <= end && range.last >= start;
                             });
}

std::expected<void, Error> BFont::LoadFont(const std::filesystem::path& file,
                                           std::uint32_t index) {
  const std::expected<FontFamilyStyle, Error> added =
      TextSystem::Default().AddFont(file, index);
  if (!added) {
    return std::unexpected(added.error());
  }
  fFamily = added->family;
  fStyle = added->style;
  return {};
}

std::expected<void, Error> BFont::LoadFont(std::span<const std::byte> data,
                                           std::uint32_t index) {
  const std::expected<FontFamilyStyle, Error> added =
      TextSystem::Default().AddFont(data, index);
  if (!added) {
    return std::unexpected(added.error());
  }
  fFamily = added->family;
  fStyle = added->style;
  return {};
}

std::expected<void, Error> BFont::UnloadFont() {
  if (std::expected<void, Error> removed =
          TextSystem::Default().RemoveFont(fFamily, fStyle);
      !removed) {
    return removed;
  }
  // the plain font, at this size (Haiku: family, style and face)
  const BFont plain = Plain();
  fFamily = plain.fFamily;
  fStyle = plain.fStyle;
  return {};
}

FontSpec BFont::Spec() const {
  const TextSystem& text = TextSystem::Default();
  if (const std::optional<FontFamilyStyle> entry =
          text.Style(fFamily, fStyle)) {
    return {entry->font, fSize, fSpacing, fFalseBoldWidth};
  }

  // a font the text system does not have: its plain font
  return {text.RoleFont(FontRole::Plain).font, fSize, fSpacing,
          fFalseBoldWidth};
}

bool BFont::operator==(const BFont& other) const {
  return fFamily == other.fFamily && fStyle == other.fStyle &&
         fSize == other.fSize && fSpacing == other.fSpacing &&
         fFalseBoldWidth == other.fFalseBoldWidth;
}

std::vector<std::string> BFont::Families() {
  std::vector<std::string> families;
  for (const FontFamilyStyle& entry : TextSystem::Default().Styles()) {
    if (std::find(families.begin(), families.end(), entry.family) ==
        families.end()) {
      families.push_back(entry.family);
    }
  }
  return families;
}

std::vector<std::string> BFont::Styles(std::string_view family) {
  std::vector<std::string> styles;
  for (const FontFamilyStyle& entry : TextSystem::Default().Styles()) {
    if (entry.family == family) {
      styles.push_back(entry.style);
    }
  }
  return styles;
}

}  // namespace ngui
