/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of FontTextSystem that handles text: its bidirectional order,
// its stretches by font, the heights, shaping, widths and truncation, and
// the boundaries of graphemes, words and lines. The other part is in
// font_text_system.cpp.

#include <libngui/private/foundation/byte_view.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/private/font_text_system_font.hpp>
#include <libngui/text/private/harfbuzz_holders.hpp>
#include <libngui/text/private/truncate_string.hpp>
#include <libngui/text/text_system.hpp>

#include <SheenBidi/SheenBidi.h>
#include <graphemebreak.h>
#include <hb.h>
#include <linebreak.h>
#include <unibreakbase.h>
#include <wordbreak.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::text {

namespace {

using details::HbBuffer;

// A code point of a text and the byte it begins at.
struct CodePoint {
  char32_t value;
  std::size_t offset;
};

// The UTF-8 decoding HarfBuzz does: the code points of \a text, invalid
// bytes as U+FFFD.
std::vector<CodePoint> decoded_code_points(std::string_view text) {
  std::vector<CodePoint> code_points;
  const HbBuffer buffer(hb_buffer_create());
  hb_buffer_add_utf8(buffer.get(), text.data(), static_cast<int>(text.size()),
                     0, static_cast<int>(text.size()));
  unsigned int count = 0;
  const hb_glyph_info_t* infos =
      hb_buffer_get_glyph_infos(buffer.get(), &count);
  code_points.reserve(count);
  for (const hb_glyph_info_t& info : std::span(infos, count)) {
    code_points.push_back(
        {static_cast<char32_t>(info.codepoint), info.cluster});
  }
  return code_points;
}

// Whether \a text may have a character of a right-to-left script or a
// control that makes text right to left; otherwise the bidirectional
// algorithm leaves it left to right, and it is not needed. By the bytes
// that begin such characters in UTF-8, so that malformed text cannot hide
// one (a decoder that loses step could): U+0580 to U+08FF, U+F000 to
// U+FFFF (the presentation forms), U+10000 to U+13FFF and U+1E000 to
// U+1EFFF, RLM, RLE, RLO and RLI. A false yes only costs time.
bool has_right_to_left(std::string_view text) {
  const auto byte = [&](std::size_t i) -> unsigned char {
    return i < text.size() ? static_cast<unsigned char>(text[i]) : 0;
  };
  for (std::size_t i = 0; i < text.size(); i++) {
    const unsigned char lead = byte(i);
    if (lead < 0xd6) {
      continue;
    }
    if (lead <= 0xdf || lead == 0xef) {
      return true;
    }
    if (lead == 0xe0 && byte(i + 1) >= 0xa0 && byte(i + 1) <= 0xa3) {
      return true;
    }
    if (lead == 0xf0 && (byte(i + 1) == 0x90 || byte(i + 1) == 0x9e)) {
      return true;
    }
    if (lead == 0xe2 && byte(i + 1) == 0x80 &&
        (byte(i + 2) == 0x8f || byte(i + 2) == 0xab || byte(i + 2) == 0xae)) {
      return true;
    }
    if (lead == 0xe2 && byte(i + 1) == 0x81 && byte(i + 2) == 0xa7) {
      return true;
    }
  }
  return false;
}

// The bidirectional types (UAX #9, SheenBidi) of a text in UTF-8, found once
// for all of its paragraphs. The text must outlive this object.
class BidiText {
 public:
  explicit BidiText(std::string_view text)
      : sequence_{SBStringEncodingUTF8, text.data(), text.size()},
        algorithm_(SBAlgorithmCreate(&sequence_)),
        size_(text.size()) {}

  ~BidiText() {
    if (algorithm_ != nullptr) {
      SBAlgorithmRelease(algorithm_);
    }
  }

  BidiText(const BidiText&) = delete;
  BidiText& operator=(const BidiText&) = delete;
  BidiText(BidiText&&) = delete;
  BidiText& operator=(BidiText&&) = delete;

  // The paragraph that begins at \a start, for its owner to release; nullptr
  // if there is none.
  [[nodiscard]] SBParagraphRef create_paragraph(std::size_t start) const {
    return algorithm_ != nullptr && start < size_
               ? SBAlgorithmCreateParagraph(algorithm_, start, size_ - start,
                                            SBLevelDefaultLTR)
               : nullptr;
  }

 private:
  SBCodepointSequence sequence_;
  SBAlgorithmRef algorithm_;
  std::size_t size_;
};

// The bidirectional algorithm over the first paragraph of a BidiText from
// an offset, and lines of it.
class Bidi {
 public:
  Bidi(const BidiText& text, std::size_t paragraph_start)
      : paragraph_(text.create_paragraph(paragraph_start)) {}

  ~Bidi() {
    if (paragraph_ != nullptr) {
      SBParagraphRelease(paragraph_);
    }
  }

  Bidi(const Bidi&) = delete;
  Bidi& operator=(const Bidi&) = delete;
  Bidi(Bidi&&) = delete;
  Bidi& operator=(Bidi&&) = delete;

  // The offset after the paragraph (its separator included).
  [[nodiscard]] std::size_t paragraph_end() const {
    return paragraph_ != nullptr ? SBParagraphGetOffset(paragraph_) +
                                       SBParagraphGetLength(paragraph_)
                                 : 0;
  }

  [[nodiscard]] bool right_to_left() const {
    return paragraph_ != nullptr &&
           (SBParagraphGetBaseLevel(paragraph_) & 1) != 0;
  }

  // The runs of the line from \a start to \a end in visual order; empty
  // if the line is not in the paragraph.
  [[nodiscard]] std::vector<DirectionRun> line(std::size_t start,
                                               std::size_t end) const {
    std::vector<DirectionRun> runs;
    if (paragraph_ == nullptr || end <= start) {
      return runs;
    }
    const SBLineRef line =
        SBParagraphCreateLine(paragraph_, start, end - start);
    if (line == nullptr) {
      return runs;
    }
    for (const SBRun& item :
         std::span(SBLineGetRunsPtr(line), SBLineGetRunCount(line))) {
      runs.push_back({item.offset, item.offset + item.length,
                      (item.level & 1) != 0 ? TextDirection::right_to_left
                                            : TextDirection::left_to_right});
    }
    SBLineRelease(line);
    return runs;
  }

 private:
  SBParagraphRef paragraph_;
};

// \a paragraph as SheenBidi reads it as one paragraph. UAX #9 ends a
// paragraph at the information separators U+001C to U+001E too (class B),
// a layout only where a line must end (UAX #14 breaks no line after them),
// so they stand inside the paragraphs it asks about. SheenBidi analyzed the
// text up to the first of them only, and a line past it had no order. Here
// they become U+001F, their neighbor of class S: a segment separator, which
// takes the paragraph's level as they do (rule L1) and ends nothing. The
// offsets stay. \a storage holds a changed copy.
std::string_view as_one_paragraph(std::string_view paragraph,
                                  std::string& storage) {
  const auto ends_paragraph = [](char c) { return c >= 0x1c && c <= 0x1e; };
  if (std::ranges::none_of(paragraph, ends_paragraph)) {
    return paragraph;
  }
  storage.assign(paragraph);
  std::ranges::replace_if(storage, ends_paragraph, '\x1f');
  return storage;
}

// One left-to-right run from \a start to \a end.
std::vector<DirectionRun> left_to_right(std::size_t start, std::size_t end) {
  return {
      {.start = start, .end = end, .direction = TextDirection::left_to_right}};
}

// A paragraph with right-to-left text and its analysis, the same for all of
// its lines. The paragraph must outlive this object.
class AnalyzedParagraph final : public ParagraphOrder {
 public:
  explicit AnalyzedParagraph(std::string_view paragraph)
      : types_(as_one_paragraph(paragraph, separated_)), bidi_(types_, 0) {}

  [[nodiscard]] std::vector<DirectionRun> line(std::size_t start,
                                               std::size_t end) const override {
    std::vector<DirectionRun> runs = bidi_.line(start, end);
    if (runs.empty()) {
      return left_to_right(start, end);
    }
    return runs;
  }

  [[nodiscard]] TextDirection direction() const override {
    return bidi_.right_to_left() ? TextDirection::right_to_left
                                 : TextDirection::left_to_right;
  }

 private:
  // what as_one_paragraph() made of the paragraph, if it differs; declared
  // before what reads it
  std::string separated_;
  BidiText types_;
  Bidi bidi_;
};

// A paragraph without right-to-left text.
class LeftToRightParagraph final : public ParagraphOrder {
 public:
  [[nodiscard]] std::vector<DirectionRun> line(std::size_t start,
                                               std::size_t end) const override {
    return left_to_right(start, end);
  }

  [[nodiscard]] TextDirection direction() const override {
    return TextDirection::left_to_right;
  }
};

// The analysis of \a paragraph for visual_runs() and paragraph_direction(),
// nullptr without right-to-left text; valid until this thread asks again. The
// last one of the thread is kept, as a caller asks for line after line of a
// paragraph; compared by its bytes, as at the same address the caller may have
// another text by now. A TextLayout, for which that comparison would grow with
// the square of a paragraph's length, keeps the analysis itself
// (order_paragraph()).
const AnalyzedParagraph* last_analyzed(std::string_view paragraph) {
  struct Kept {
    std::string text;
    std::unique_ptr<AnalyzedParagraph> analysis;  // of text
  };
  thread_local Kept kept;
  if (kept.analysis != nullptr && kept.text == paragraph) {
    return kept.analysis.get();
  }
  if (!has_right_to_left(paragraph)) {
    return nullptr;
  }
  kept.analysis.reset();
  kept.text.assign(paragraph);
  kept.analysis = std::make_unique<AnalyzedParagraph>(kept.text);
  return kept.analysis.get();
}

void init_unibreak() {
  static std::once_flag initialized;
  std::call_once(initialized, [] {
    init_linebreak();
    init_wordbreak();
    init_graphemebreak();
  });
}

// \a text as libunibreak may read it. Its decoder takes a lead byte and the
// bytes after it as one character without looking at them, so a lead byte
// without its continuation bytes swallowed what follows, a line break too
// (open question Q3 of the defect analysis of 2026-11-30). Such a lead byte
// becomes 0xFF, which libunibreak reads as a character of its own, a letter
// as U+FFFD would be; the offsets stay. \a storage holds a changed copy.
std::string_view for_unibreak(std::string_view text, std::string& storage) {
  const auto is_continuation = [&](std::size_t i) {
    return i < text.size() &&
           (static_cast<unsigned char>(text[i]) & 0xc0) == 0x80;
  };
  for (std::size_t i = 0; i < text.size(); i++) {
    const auto lead = static_cast<unsigned char>(text[i]);
    if (lead < 0xc2 || lead > 0xf4) {
      continue;
    }
    std::size_t length = 4;
    if (lead < 0xe0) {
      length = 2;
    } else if (lead < 0xf0) {
      length = 3;
    }
    std::size_t next = 1;
    while (next < length && is_continuation(i + next)) {
      next++;
    }
    if (next == length) {
      i += length - 1;
      continue;
    }
    if (storage.empty()) {
      storage.assign(text);
    }
    storage[i] = '\xff';
  }
  return storage.empty() ? text : std::string_view(storage);
}

}  // namespace

// The stretches of \a text by font: their ends (byte offsets) and fonts.
// A grapheme cluster stays in one font.
std::vector<std::pair<std::size_t, const FontTextSystem::Font*>>
FontTextSystem::itemize(std::string_view text, const Font& primary) const {
  const std::vector<CodePoint> code_points = decoded_code_points(text);
  if (std::ranges::all_of(code_points, [&](const CodePoint& c) {
        return primary.has(c.value);
      })) {
    return {{text.size(), &primary}};
  }

  init_unibreak();
  std::vector<char> breaks(text.size(), GRAPHEMEBREAK_NOBREAK);
  std::string storage;
  const std::string_view readable = for_unibreak(text, storage);
  set_graphemebreaks_utf8(ngui::details::bytes_of<utf8_t>(readable).data(),
                          readable.size(), nullptr, breaks.data());
  const auto begins_cluster = [&](std::size_t offset) {
    return offset == 0 || breaks[offset - 1] != GRAPHEMEBREAK_NOBREAK;
  };

  std::vector<std::pair<std::size_t, const Font*>> pieces;
  std::vector<char32_t> cluster;
  const auto close = [&](std::size_t end) {
    if (cluster.empty()) {
      return;
    }
    const Font* font = font_for(primary, cluster);
    if (font == nullptr) {
      font = &primary;
    }
    if (!pieces.empty() && pieces.back().second == font) {
      pieces.back().first = end;
    } else {
      pieces.emplace_back(end, font);
    }
    cluster.clear();
  };
  for (const CodePoint& code_point : code_points) {
    if (code_point.offset > 0 && begins_cluster(code_point.offset)) {
      close(code_point.offset);
    }
    cluster.push_back(code_point.value);
  }
  close(text.size());
  return pieces;
}

float FontTextSystem::font_size(FontRole /*role*/) const { return size_; }

FontHeight FontTextSystem::height(FontRole role) const {
  return do_height(role_font(role));
}

FontHeight FontTextSystem::do_height(const FontSpec& spec) const {
  const Font& face = font(spec.font);
  hb_font_extents_t extents{};
  hb_font_get_h_extents(face.font.get(), &extents);
  const float scale = spec.size / face.units_per_em;
  return {.ascent = static_cast<float>(extents.ascender) * scale,
          .descent = -static_cast<float>(extents.descender) * scale,
          .leading = static_cast<float>(extents.line_gap) * scale};
}

ShapedText FontTextSystem::shape(std::string_view text, FontRole role) const {
  return do_shape(text, role_font(role));
}

ShapedText FontTextSystem::do_shape(std::string_view text,
                                    const FontSpec& spec) const {
  const Font& primary = font(spec.font);
  ShapedText shaped;
  shaped.font = primary.file.id;
  shaped.size_px = spec.size;
  shaped.text.assign(text.begin(), text.end());
  if (text.empty()) {
    return shaped;
  }

  // The text's runs in visual order, each paragraph's lines after the
  // other (UAX #9; left to right without right-to-left characters).
  std::vector<DirectionRun> runs;
  if (!has_right_to_left(text)) {
    runs.push_back({0, text.size(), TextDirection::left_to_right});
  } else {
    // the types of the whole text once, not again for each paragraph
    const BidiText types(text);
    std::size_t paragraph = 0;
    while (paragraph < text.size()) {
      const Bidi bidi(types, paragraph);
      const std::size_t end = bidi.paragraph_end();
      if (end <= paragraph) {
        runs.push_back({paragraph, text.size(), TextDirection::left_to_right});
        break;
      }
      for (const DirectionRun& run : bidi.line(paragraph, end)) {
        runs.push_back(run);
      }
      paragraph = end;
    }
  }

  std::vector<ShapedFontRun> fonts;
  float pen = 0;
  for (const DirectionRun& run : runs) {
    shape_range(&shaped, &fonts, text, run, primary, &pen, spec.spacing);
  }
  set_font_runs(&shaped, std::move(fonts));
  shaped.advance = pen;
  return shaped;
}

ShapedText FontTextSystem::do_shape_run(std::string_view text,
                                        const FontSpec& spec,
                                        TextDirection direction) const {
  const Font& primary = font(spec.font);
  ShapedText shaped;
  shaped.font = primary.file.id;
  shaped.size_px = spec.size;
  shaped.text.assign(text.begin(), text.end());
  std::vector<ShapedFontRun> fonts;
  float pen = 0;
  if (!text.empty()) {
    shape_range(&shaped, &fonts, text,
                {.start = 0, .end = text.size(), .direction = direction},
                primary, &pen, spec.spacing);
  }
  set_font_runs(&shaped, std::move(fonts));
  shaped.advance = pen;
  return shaped;
}

// Appends the glyphs of \a run of \a text to \a shaped from \a pen on,
// each stretch in its font (a fallback for characters \a primary lacks),
// with the whole text as context; the clusters stay offsets in the whole
// text. A right-to-left run's stretches come last first, and HarfBuzz
// gives their glyphs in visual order, mirrored where Unicode says so.
void FontTextSystem::shape_range(ShapedText* shaped,
                                 std::vector<ShapedFontRun>* fonts,
                                 std::string_view text, const DirectionRun& run,
                                 const Font& primary, float* pen,
                                 FontSpacing spacing) const {
  // Haiku's spacing: string as the font shapes; the others character by
  // character (no kerning, no ligatures), bitmap and fixed on whole pixels
  const bool by_character = spacing != FontSpacing::string;
  const bool whole_pixels =
      spacing == FontSpacing::bitmap || spacing == FontSpacing::fixed;
  static const auto unjoined = std::to_array<hb_feature_t>({
      {.tag = HB_TAG('k', 'e', 'r', 'n'),
       .value = 0,
       .start = HB_FEATURE_GLOBAL_START,
       .end = HB_FEATURE_GLOBAL_END},
      {.tag = HB_TAG('l', 'i', 'g', 'a'),
       .value = 0,
       .start = HB_FEATURE_GLOBAL_START,
       .end = HB_FEATURE_GLOBAL_END},
      {.tag = HB_TAG('c', 'l', 'i', 'g'),
       .value = 0,
       .start = HB_FEATURE_GLOBAL_START,
       .end = HB_FEATURE_GLOBAL_END},
  });
  const bool right_to_left = run.direction == TextDirection::right_to_left;
  struct Piece {
    std::size_t begin;
    std::size_t end;
    const Font* font;
  };
  std::vector<Piece> pieces;
  std::size_t begin = run.start;
  for (const auto& [end, font] :
       itemize(text.substr(run.start, run.end - run.start), primary)) {
    pieces.push_back({begin, run.start + end, font});
    begin = run.start + end;
  }
  if (right_to_left) {
    std::ranges::reverse(pieces);
  }

  for (const Piece& piece : pieces) {
    const HbBuffer buffer(hb_buffer_create());
    hb_buffer_add_utf8(buffer.get(), text.data(), static_cast<int>(text.size()),
                       static_cast<unsigned int>(piece.begin),
                       static_cast<int>(piece.end - piece.begin));
    hb_buffer_set_direction(
        buffer.get(), right_to_left ? HB_DIRECTION_RTL : HB_DIRECTION_LTR);
    hb_buffer_guess_segment_properties(buffer.get());
    hb_shape(piece.font->font.get(), buffer.get(),
             by_character ? unjoined.data() : nullptr,
             by_character ? static_cast<unsigned int>(unjoined.size()) : 0);

    unsigned int count = 0;
    const hb_glyph_info_t* info_list =
        hb_buffer_get_glyph_infos(buffer.get(), &count);
    const std::span<const hb_glyph_info_t> infos(info_list, count);
    const hb_glyph_position_t* position_list =
        hb_buffer_get_glyph_positions(buffer.get(), &count);
    const std::span<const hb_glyph_position_t> positions(position_list, count);
    const float scale = shaped->size_px / piece.font->units_per_em;
    float x = 0;  // in pixels
    for (std::size_t i = 0; i < infos.size(); i++) {
      shaped->glyphs.push_back(infos[i].codepoint);
      // HarfBuzz's y grows upwards, the Canvas's downwards.
      shaped->positions.emplace_back(
          *pen + x + (static_cast<float>(positions[i].x_offset) * scale),
          -static_cast<float>(positions[i].y_offset) * scale);
      shaped->clusters.push_back(infos[i].cluster);
      const float advance = static_cast<float>(positions[i].x_advance) * scale;
      x += whole_pixels ? std::round(advance) : advance;
    }
    *pen += x;
    fonts->push_back({piece.font->file.id, shaped->glyphs.size()});
  }
}

// Sets the font runs of \a shaped from \a fonts, a stretch per piece:
// none if all are in its font, else the stretches of one font joined.
void FontTextSystem::set_font_runs(ShapedText* shaped,
                                   std::vector<ShapedFontRun> fonts) {
  if (std::ranges::all_of(fonts, [&](const ShapedFontRun& run) {
        return run.font == shaped->font;
      })) {
    return;
  }
  for (const ShapedFontRun& run : fonts) {
    if (!shaped->font_runs.empty() &&
        shaped->font_runs.back().font == run.font) {
      shaped->font_runs.back().end = run.end;
    } else {
      shaped->font_runs.push_back(run);
    }
  }
}

std::vector<DirectionRun> FontTextSystem::visual_runs(
    std::string_view paragraph, std::size_t line_start,
    std::size_t line_end) const {
  const AnalyzedParagraph* analyzed = last_analyzed(paragraph);
  return analyzed != nullptr ? analyzed->line(line_start, line_end)
                             : left_to_right(line_start, line_end);
}

TextDirection FontTextSystem::paragraph_direction(
    std::string_view paragraph) const {
  const AnalyzedParagraph* analyzed = last_analyzed(paragraph);
  return analyzed != nullptr ? analyzed->direction()
                             : TextDirection::left_to_right;
}

std::unique_ptr<ParagraphOrder> FontTextSystem::order_paragraph(
    std::string_view paragraph) const {
  if (has_right_to_left(paragraph)) {
    return std::make_unique<AnalyzedParagraph>(paragraph);
  }
  return std::make_unique<LeftToRightParagraph>();
}

float FontTextSystem::string_width(std::string_view text, FontRole role) const {
  return do_string_width(text, role_font(role));
}

float FontTextSystem::do_string_width(std::string_view text,
                                      const FontSpec& spec) const {
  return do_shape(text, spec).advance;
}

std::string FontTextSystem::truncate(std::string_view text, float width,
                                     TruncationMode mode, FontRole role) const {
  return do_truncate(text, width, mode, role_font(role));
}

std::string FontTextSystem::do_truncate(std::string_view text, float width,
                                        TruncationMode mode,
                                        const FontSpec& spec) const {
  // As Haiku's ServerFont::TruncateString(): the advance of each single
  // character in the font it comes in, in em, and the width of the
  // ellipsis.
  const Font& primary = font(spec.font);
  // One advance for each character as details::truncate_string() counts them,
  // by the bytes that begin one. HarfBuzz makes a U+FFFD of each ill-formed
  // byte: a stray continuation byte belongs to the character before it.
  std::vector<float> escapements;
  for (const CodePoint& code_point : decoded_code_points(text)) {
    const auto single = std::to_array<char32_t>({code_point.value});
    const Font* font = font_for(primary, single);
    if (font == nullptr) {
      font = &primary;
    }
    hb_codepoint_t glyph = 0;
    (void)hb_font_get_nominal_glyph(font->font.get(), code_point.value, &glyph);
    const float escapement = static_cast<float>(hb_font_get_glyph_h_advance(
                                 font->font.get(), glyph)) /
                             font->units_per_em;
    if ((static_cast<unsigned char>(text[code_point.offset]) & 0xc0) != 0x80) {
      escapements.push_back(escapement);
    } else if (!escapements.empty()) {
      escapements.back() += escapement;
    }
  }
  return details::truncate_string(text, mode, width, escapements, spec.size,
                                  do_string_width("\xE2\x80\xA6", spec));
}

std::vector<TextBoundaryFlags> FontTextSystem::boundaries(
    std::string_view text) const {
  // libunibreak: UAX #14 for lines, UAX #29 for graphemes and words.
  init_unibreak();

  const std::size_t size = text.size();
  std::vector<TextBoundaryFlags> flags(size + 1);
  flags[0] = TextBoundary::grapheme | TextBoundary::word;
  if (size == 0) {
    return flags;
  }

  // Per byte, the break after it; positions libunibreak leaves untouched
  // (it stops at malformed UTF-8) keep unset.
  constexpr char unset = 0x7f;
  std::vector<char> lines(size, unset);
  std::vector<char> graphemes(size, unset);
  std::vector<char> words(size, unset);
  std::string storage;
  const utf8_t* bytes =
      ngui::details::bytes_of<utf8_t>(for_unibreak(text, storage)).data();
  set_linebreaks_utf8(bytes, size, nullptr, lines.data());
  set_graphemebreaks_utf8(bytes, size, nullptr, graphemes.data());
  set_wordbreaks_utf8(bytes, size, nullptr, words.data());

  for (std::size_t k = 0; k < size; k++) {
    const std::size_t boundary = k + 1;
    // never inside a code point
    if (boundary < size &&
        (static_cast<unsigned char>(text[boundary]) & 0xc0) == 0x80) {
      continue;
    }

    // A boundary unless libunibreak says no: a malformed sequence ends
    // where the next code point begins.
    if (graphemes[k] != GRAPHEMEBREAK_NOBREAK) {
      flags[boundary] |= TextBoundary::grapheme;
    }
    if (words[k] != WORDBREAK_NOBREAK) {
      flags[boundary] |= TextBoundary::word;
    }
    if (lines[k] == LINEBREAK_MUSTBREAK) {
      flags[boundary] |= TextBoundary::line | TextBoundary::mandatory_line;
    } else if (lines[k] == LINEBREAK_ALLOWBREAK && boundary < size) {
      flags[boundary] |= TextBoundary::line;
    }
  }
  flags[size] |= TextBoundary::grapheme | TextBoundary::word;
  return flags;
}

}  // namespace ngui::text
