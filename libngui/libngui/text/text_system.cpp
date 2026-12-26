// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/text/text_system.hpp>

#include <libngui/error.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/private/foundation/utf8_text.hpp>
#include <libngui/text/private/truncate_string.hpp>

#include <algorithm>
#include <atomic>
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

namespace ngui::text {

std::vector<gfx::GlyphRun> ShapedText::runs() const {
  std::vector<gfx::GlyphRun> runs;
  const std::span<const std::uint32_t> all_glyphs(glyphs);
  const std::span<const gfx::Point> all_positions(positions);
  const std::span<const std::uint32_t> all_clusters(clusters);
  const auto add = [&](gfx::FontId run_font, std::size_t begin,
                       std::size_t end) {
    // positions and clusters as many as the glyphs, or broken text
    end = std::min({end, glyphs.size(), positions.size()});
    if (begin >= end) {
      return;
    }
    const std::size_t count = end - begin;
    runs.push_back({.font = run_font,
                    .size_px = size_px,
                    .glyphs = all_glyphs.subspan(begin, count),
                    .positions = all_positions.subspan(begin, count),
                    .text = text,
                    .clusters = clusters.size() == glyphs.size()
                                    ? all_clusters.subspan(begin, count)
                                    : std::span<const std::uint32_t>(),
                    .false_bold_width = false_bold_width});
  };
  if (font_runs.empty()) {
    add(font, 0, glyphs.size());
    return runs;
  }
  std::size_t begin = 0;
  for (const ShapedFontRun& run : font_runs) {
    add(run.font, begin, run.end);
    begin = std::max(begin, run.end);
  }
  return runs;
}

void ShapedText::draw(gfx::Canvas& canvas, gfx::Point origin,
                      const gfx::Paint& paint) const {
  for (const gfx::GlyphRun& run : runs()) {
    canvas.draw_glyph_run(run, origin, paint);
  }
}

gfx::FontId ShapedText::font_of(std::size_t glyph) const {
  for (const ShapedFontRun& run : font_runs) {
    if (glyph < run.end) {
      return run.font;
    }
  }
  return font;
}

namespace {

// The start of each code point of \a text (bytes that are not UTF-8
// continuation bytes).
std::vector<std::size_t> code_point_starts(std::string_view text) {
  std::vector<std::size_t> starts;
  for (std::size_t i = 0; i < text.size(); i++) {
    if (!ngui::details::is_utf8_continuation(text[i])) {
      starts.push_back(i);
    }
  }
  return starts;
}

// Metrics without fonts, for a process that installs no text system
// (TextSystem::get_default()).
class PlaceholderTextSystem final : public TextSystem {
 public:
  static constexpr float size = 12;
  static constexpr float advance = 0.6F * size;

  [[nodiscard]] float font_size(FontRole /*role*/) const override {
    return size;
  }

  [[nodiscard]] FontHeight height(FontRole /*role*/) const override {
    return {.ascent = 0.75F * size, .descent = 0.25F * size, .leading = 0};
  }

  [[nodiscard]] float string_width(std::string_view text,
                                   FontRole /*role*/) const override {
    return advance * static_cast<float>(code_point_starts(text).size());
  }

  [[nodiscard]] std::string truncate(std::string_view text, float width,
                                     TruncationMode mode,
                                     FontRole /*role*/) const override {
    // Haiku's algorithm with the same advance for every character.
    const std::vector<float> escapements(code_point_starts(text).size(), 0.6F);
    return details::truncate_string(text, mode, width, escapements, size,
                                    advance);
  }

  [[nodiscard]] ShapedText shape(std::string_view /*text*/,
                                 FontRole /*role*/) const override {
    return {};
  }
};

std::atomic<const TextSystem*>& default_text_system() {
  static std::atomic<const TextSystem*> value = nullptr;
  return value;
}

}  // namespace

const TextSystem& TextSystem::get_default() {
  static const PlaceholderTextSystem placeholder;
  const TextSystem* text = default_text_system().load();
  return text != nullptr ? *text : placeholder;
}

void TextSystem::set_default(const TextSystem* text) {
  default_text_system().store(text);
}

std::vector<TextBoundaryFlags> TextSystem::boundaries(
    std::string_view text) const {
  const std::size_t size = text.size();
  std::vector<TextBoundaryFlags> flags(size + 1);
  const auto is_continuation = [&](std::size_t i) {
    return ngui::details::is_utf8_continuation(text[i]);
  };
  const auto is_space = [&](std::size_t i) {
    return text[i] == ' ' || text[i] == '\t';
  };
  const auto is_word = [&](std::size_t i) {
    const auto c = static_cast<unsigned char>(text[i]);
    return c >= 0x80 || c == '_' || (c >= '0' && c <= '9') ||
           (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
  };

  flags[0] = TextBoundary::grapheme | TextBoundary::word;
  flags[size] = TextBoundary::grapheme | TextBoundary::word;
  for (std::size_t i = 1; i < size; i++) {
    if (is_continuation(i)) {
      continue;
    }
    flags[i] |= TextBoundary::grapheme;
    if (text[i - 1] == '\n') {
      flags[i] |= TextBoundary::line | TextBoundary::mandatory_line;
    } else if (is_space(i - 1) && !is_space(i)) {
      flags[i] |= TextBoundary::line;
    }
    if (is_word(i - 1) != is_word(i) || (!is_word(i) && !is_continuation(i))) {
      flags[i] |= TextBoundary::word;
    }
  }
  if (size > 0 && text[size - 1] == '\n') {
    flags[size] |= TextBoundary::line | TextBoundary::mandatory_line;
  }
  return flags;
}

std::vector<float> TextSystem::caret_positions(std::string_view text,
                                               FontRole role) const {
  return caret_positions(text, role_font(role));
}

std::vector<float> TextSystem::caret_positions(std::string_view text,
                                               const FontSpec& font) const {
  return carets_of(text, shape(text, font), false, font);
}

std::vector<float> TextSystem::caret_positions(std::string_view text,
                                               const FontSpec& font,
                                               TextDirection direction) const {
  return carets_of(text, shape_run(text, font, direction),
                   direction == TextDirection::right_to_left, font);
}

namespace {

// carets_of() from the clusters of \a shaped, one per glyph: the carets of
// the code points beginning at \a starts, and the caret after the text of
// \a size bytes.
void place_cluster_carets(const ShapedText& shaped,
                          const std::vector<std::size_t>& starts,
                          std::size_t size, bool right_to_left,
                          std::vector<float>* carets) {
  // The clusters in visual order, from their leftmost glyph to the
  // next cluster's (the last to the advance).
  struct Span {
    std::size_t cluster;
    float left;
    float right;
  };
  std::vector<Span> spans;
  for (std::size_t g = 0; g < shaped.glyphs.size(); g++) {
    const std::size_t cluster = std::min<std::size_t>(shaped.clusters[g], size);
    if (spans.empty() || spans.back().cluster != cluster) {
      spans.push_back(
          {.cluster = cluster, .left = shaped.positions[g].x, .right = 0});
    }
  }
  for (std::size_t v = 0; v < spans.size(); v++) {
    spans[v].right = v + 1 < spans.size() ? spans[v + 1].left : shaped.advance;
  }
  // in logical order; bytes before the first cluster belong to it
  std::ranges::stable_sort(spans, {}, &Span::cluster);
  spans.front().cluster = 0;

  // The code points of a cluster share its width evenly, from its
  // leading edge.
  std::size_t point = 0;
  for (std::size_t c = 0; c < spans.size(); c++) {
    const std::size_t end = c + 1 < spans.size() ? spans[c + 1].cluster : size;
    const std::size_t first = point;
    while (point < starts.size() && starts[point] < end) {
      point++;
    }
    const std::size_t count = point - first;
    const float width = spans[c].right - spans[c].left;
    for (std::size_t k = first; k < point; k++) {
      const float share =
          static_cast<float>(k - first) / static_cast<float>(count);
      (*carets)[starts[k]] = right_to_left ? spans[c].right - (width * share)
                                           : spans[c].left + (width * share);
    }
  }
  (*carets)[size] = right_to_left ? spans.back().left : shaped.advance;
}

}  // namespace

// The x of the caret before each byte of \a text and after it, from its
// glyphs \a shaped: a caret stands at the leading edge of its character,
// the left one left to right, the right one right to left (\a right_to_left,
// then the clusters decrease from left to right).
std::vector<float> TextSystem::carets_of(std::string_view text,
                                         const ShapedText& shaped,
                                         bool right_to_left,
                                         const FontSpec& font) const {
  const std::size_t size = text.size();
  std::vector<float> carets(size + 1, 0.0F);
  if (size == 0) {
    return carets;
  }

  const std::vector<std::size_t> starts = code_point_starts(text);
  // by the clusters only if every glyph has its cluster and its position (a
  // text system of the application may shape otherwise)
  if (shaped.clusters.size() == shaped.glyphs.size() &&
      shaped.positions.size() == shaped.glyphs.size() &&
      !shaped.clusters.empty()) {
    place_cluster_carets(shaped, starts, size, right_to_left, &carets);
  } else if (dynamic_cast<const PlaceholderTextSystem*>(this) != nullptr) {
    // The placeholder's code points all have the same advance: the
    // widths of the beginnings without measuring each anew, which took
    // time growing with the square of the text's length (finding 6 of
    // the defect analysis of 2026-12-06).
    const float width = string_width(text, font);
    const float advance =
        starts.empty() ? 0.0F : width / static_cast<float>(starts.size());
    for (std::size_t k = 0; k < starts.size(); k++) {
      const float before = advance * static_cast<float>(k);
      carets[starts[k]] = right_to_left ? width - before : before;
    }
    carets[size] = right_to_left ? 0.0F : width;
  } else {
    const float width = string_width(text, font);
    for (const std::size_t start : starts) {
      const float before = string_width(text.substr(0, start), font);
      carets[start] = right_to_left ? width - before : before;
    }
    carets[size] = right_to_left ? 0.0F : width;
  }

  // bytes inside a code point: the value of its start
  for (std::size_t i = 1; i < size; i++) {
    if (ngui::details::is_utf8_continuation(text[i])) {
      carets[i] = carets[i - 1];
    }
  }
  return carets;
}

ShapedText TextSystem::shape_run(std::string_view text, const FontSpec& font,
                                 TextDirection direction) const {
  ShapedText shaped = do_shape_run(text, font, direction);
  shaped.false_bold_width = font.false_bold_width;
  return shaped;
}

ShapedText TextSystem::do_shape_run(std::string_view text, const FontSpec& font,
                                    TextDirection /*unused*/) const {
  return do_shape(text, font);
}

namespace {

// A paragraph without right-to-left text.
class LeftToRightParagraph final : public ParagraphOrder {
 public:
  [[nodiscard]] std::vector<DirectionRun> line(std::size_t start,
                                               std::size_t end) const override {
    return {{.start = start,
             .end = end,
             .direction = TextDirection::left_to_right}};
  }

  [[nodiscard]] TextDirection direction() const override {
    return TextDirection::left_to_right;
  }
};

}  // namespace

ParagraphOrder::~ParagraphOrder() = default;

std::unique_ptr<ParagraphOrder> TextSystem::order_paragraph(
    std::string_view /*unused*/) const {
  return std::make_unique<LeftToRightParagraph>();
}

std::vector<DirectionRun> TextSystem::visual_runs(std::string_view paragraph,
                                                  std::size_t line_start,
                                                  std::size_t line_end) const {
  const auto order = order_paragraph(paragraph);
  return order != nullptr ? order->line(line_start, line_end)
                          : LeftToRightParagraph().line(line_start, line_end);
}

TextDirection TextSystem::paragraph_direction(
    std::string_view paragraph) const {
  const auto order = order_paragraph(paragraph);
  return order != nullptr ? order->direction() : TextDirection::left_to_right;
}

std::vector<FontFamilyStyle> TextSystem::styles() const {
  return {{.family = "Default",
           .style = "Regular",
           .font = 1,
           .face = FontFace::regular,
           .fixed = false},
          {.family = "Default",
           .style = "Bold",
           .font = 2,
           .face = FontFace::bold,
           .fixed = false},
          {.family = "Default Mono",
           .style = "Regular",
           .font = 3,
           .face = FontFace::regular,
           .fixed = true}};
}

std::optional<FontFamilyStyle> TextSystem::style(std::string_view family,
                                                 std::string_view style) const {
  for (FontFamilyStyle& entry : styles()) {
    if (entry.family == family && entry.style == style) {
      return std::move(entry);
    }
  }
  return std::nullopt;
}

std::optional<FontFamilyStyle> TextSystem::style_of(gfx::FontId font) const {
  for (FontFamilyStyle& entry : styles()) {
    if (entry.font == font) {
      return std::move(entry);
    }
  }
  return std::nullopt;
}

FontRole TextSystem::role_of(gfx::FontId font) {
  switch (font) {
    case 2:
      return FontRole::bold;
    case 3:
      return FontRole::fixed;
    default:
      return FontRole::plain;
  }
}

FontSpec TextSystem::role_font(FontRole role) const {
  gfx::FontId font = 1;
  if (role == FontRole::bold) {
    font = 2;
  } else if (role == FontRole::fixed) {
    font = 3;
  }
  return {.font = font, .size = font_size(role)};
}

namespace {

// From the size of \a role to \a size; metrics scale linearly without
// hinting (specification 13.4).
float scale_from(const TextSystem& text, FontRole role, float size) {
  const float role_size = text.font_size(role);
  return role_size > 0 ? size / role_size : 1.0F;
}

}  // namespace

FontHeight TextSystem::height(const FontSpec& font) const {
  return do_height(font);
}

gfx::Rect TextSystem::font_bounds(const FontSpec& font) const {
  return do_font_bounds(font);
}

gfx::Rect TextSystem::do_font_bounds(const FontSpec& font) const {
  const FontHeight height = do_height(font);
  return {0, -height.ascent, font.size, height.descent};
}

float TextSystem::string_width(std::string_view text,
                               const FontSpec& font) const {
  return do_string_width(text, font);
}

std::string TextSystem::truncate(std::string_view text, float width,
                                 TruncationMode mode,
                                 const FontSpec& font) const {
  return do_truncate(text, width, mode, font);
}

ShapedText TextSystem::shape(std::string_view text,
                             const FontSpec& font) const {
  ShapedText shaped = do_shape(text, font);
  shaped.false_bold_width = font.false_bold_width;
  return shaped;
}

FontHeight TextSystem::do_height(const FontSpec& font) const {
  const FontRole role = role_of(font.font);
  const float scale = scale_from(*this, role, font.size);
  const FontHeight metrics = height(role);
  return {.ascent = metrics.ascent * scale,
          .descent = metrics.descent * scale,
          .leading = metrics.leading * scale};
}

float TextSystem::do_string_width(std::string_view text,
                                  const FontSpec& font) const {
  const FontRole role = role_of(font.font);
  return string_width(text, role) * scale_from(*this, role, font.size);
}

std::string TextSystem::do_truncate(std::string_view text, float width,
                                    TruncationMode mode,
                                    const FontSpec& font) const {
  const FontRole role = role_of(font.font);
  const float scale = scale_from(*this, role, font.size);
  return truncate(text, scale > 0 ? width / scale : width, mode, role);
}

ShapedText TextSystem::do_shape(std::string_view text,
                                const FontSpec& font) const {
  const FontRole role = role_of(font.font);
  const float scale = scale_from(*this, role, font.size);
  ShapedText shaped = shape(text, role);
  shaped.size_px *= scale;
  for (gfx::Point& position : shaped.positions) {
    position = {position.x * scale, position.y * scale};
  }
  shaped.advance *= scale;
  return shaped;
}

std::optional<gfx::Path> TextSystem::glyph_outline(gfx::FontId /*unused*/,
                                                   std::uint32_t /*unused*/,
                                                   float /*unused*/) const {
  return std::nullopt;
}

std::vector<FontFile> TextSystem::fonts() const { return {}; }

std::optional<std::vector<CodePointRange>> TextSystem::code_points(
    gfx::FontId /* font*/) const {
  return std::nullopt;
}

std::expected<FontFamilyStyle, Error> TextSystem::add_font(
    const std::filesystem::path& /* file*/,
    std::uint32_t /* face_index*/) const {
  return failure(ErrorCode::not_supported, "this text system cannot add fonts");
}

std::expected<FontFamilyStyle, Error> TextSystem::add_font(
    std::span<const std::byte> /* data*/, std::uint32_t /* face_index*/) const {
  return failure(ErrorCode::not_supported, "this text system cannot add fonts");
}

std::expected<void, Error> TextSystem::remove_font(
    std::string_view /* family*/, std::string_view /* style*/) const {
  return failure(ErrorCode::not_supported,
                 "this text system cannot remove fonts");
}

namespace {

TextSystem::TruncationObserver& truncation_observer() {
  thread_local TextSystem::TruncationObserver value;
  return value;
}

}  // namespace

void TextSystem::set_truncation_observer(TruncationObserver observer) {
  truncation_observer() = std::move(observer);
}

void TextSystem::report_truncation(std::string_view text,
                                   std::string_view shown) {
  if (shown == text) {
    return;
  }
  // A copy is called: the observer may set another one from inside its
  // call (set_truncation_observer()), which destroys the one kept here.
  if (const TruncationObserver observer = truncation_observer()) {
    observer(text, shown);
  }
}

}  // namespace ngui::text
