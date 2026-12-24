/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/private/foundation/byte_view.hpp>
#include <libngui/private/foundation/utf8_text.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// Whether \a text is valid UTF-8 (no cut code point, no stray byte).
bool is_valid_utf8(std::string_view text) {
  std::size_t i = 0;
  while (i < text.size()) {
    const auto lead = static_cast<unsigned char>(text[i]);
    std::size_t length = 0;
    if (lead < 0x80) {
      length = 1;
    } else if ((lead >> 5) == 0x6) {
      length = 2;
    } else if ((lead >> 4) == 0xe) {
      length = 3;
    } else if ((lead >> 3) == 0x1e) {
      length = 4;
    }
    if (length == 0 || i + length > text.size()) {
      return false;
    }
    for (std::size_t k = 1; k < length; k++) {
      if (!ngui::details::is_utf8_continuation(text[i + k])) {
        return false;
      }
    }
    i += length;
  }
  return true;
}

// Whether \a truncated is \a text with a part replaced by one ellipsis:
// a beginning of the text, "…", an end of it, together shorter than it; for
// end the end is empty, for beginning the beginning.
bool is_truncation_of(std::string_view truncated, std::string_view text,
                      ngui::text::TruncationMode mode) {
  constexpr std::string_view ellipsis = "\xE2\x80\xA6";
  for (std::size_t at = truncated.find(ellipsis); at != std::string_view::npos;
       at = truncated.find(ellipsis, at + 1)) {
    const std::string_view head = truncated.substr(0, at);
    const std::string_view tail = truncated.substr(at + ellipsis.size());
    if (mode == ngui::text::TruncationMode::end && !tail.empty()) {
      continue;
    }
    if (mode == ngui::text::TruncationMode::beginning && !head.empty()) {
      continue;
    }
    if (head.size() + tail.size() < text.size() && text.starts_with(head) &&
        text.ends_with(tail)) {
      return true;
    }
  }
  return false;
}

// The paragraphs of \a text: split at the paragraph separators of UAX #9
// (type B: LF, CR, U+001C to U+001E, U+0085, U+2029), without them.
std::vector<std::string_view> paragraphs(std::string_view text) {
  std::vector<std::string_view> paragraphs;
  std::size_t start = 0;
  std::size_t i = 0;
  while (i < text.size()) {
    std::size_t separator = 0;
    const auto c = static_cast<unsigned char>(text[i]);
    if (c == '\n' || c == '\r' || (c >= 0x1c && c <= 0x1e)) {
      separator = 1;
    } else if (text.substr(i, 2) == "\xC2\x85") {
      separator = 2;
    } else if (text.substr(i, 3) == "\xE2\x80\xA9") {
      separator = 3;
    }
    if (separator == 0) {
      i++;
      continue;
    }
    paragraphs.push_back(text.substr(start, i - start));
    i += separator;
    start = i;
  }
  paragraphs.push_back(text.substr(start));
  return paragraphs;
}

}  // namespace

LIBNGUI_FUZZ_TARGET(Text) {
  // What is tested: shape(), string_width() and truncate() of the bundled
  // text system with arbitrary bytes as text: the first byte chooses the
  // role and the truncation mode, the second the width.
  // Success criteria: No crash or sanitizer report; the clusters are
  // byte offsets inside the text and, in text that is one left-to-right
  // run, never decrease; the visual runs of the bidirectional algorithm
  // cover each paragraph once, each in it; the font runs (the
  // fallback to the other bundled fonts) cover the glyphs in order, and
  // runs() views each glyph once; a truncated valid
  // UTF-8 text is valid UTF-8 again, and the text itself, empty, or a
  // beginning and an end of it joined by "…" (for end only a beginning,
  // for beginning only an end).
  // Why it matters: Labels and text views get text from users and files;
  // truncation cuts it by characters and must never split one.
  //
  // Given
  static const std::unique_ptr<ngui::text::FontTextSystem> text_system =
      std::move(*ngui::text::FontTextSystem::create_bundled());
  static const std::vector<ngui::text::FontFamilyStyle> bundled =
      text_system->styles();
  if (data.size() < 2) {
    return;
  }
  const auto role = static_cast<ngui::text::FontRole>(data[0] % 3);
  const auto mode = static_cast<ngui::text::TruncationMode>((data[0] / 3) % 3);
  const auto width = static_cast<float>(data[1]);
  const std::string text(ngui::details::byte_pointer<char>(data.data() + 2),
                         data.size() - 2);

  // When
  const ngui::text::ShapedText shaped = text_system->shape(text, role);
  const float measured = text_system->string_width(text, role);
  const std::string truncated = text_system->truncate(text, width, mode, role);

  // Then
  bool left_to_right = true;
  for (const std::string_view paragraph : paragraphs(text)) {
    const std::vector<ngui::text::DirectionRun> runs =
        text_system->visual_runs(paragraph, 0, paragraph.size());
    left_to_right =
        left_to_right && runs.size() == 1 &&
        runs[0].direction == ngui::text::TextDirection::left_to_right;
    std::size_t covered = 0;
    for (const ngui::text::DirectionRun& run : runs) {
      LIBNGUI_FUZZ_CHECK(run.start <= run.end && run.end <= paragraph.size());
      covered += run.end - run.start;
    }
    LIBNGUI_FUZZ_CHECK(covered == paragraph.size());
  }
  std::uint32_t previous = 0;
  for (const std::uint32_t cluster : shaped.clusters) {
    LIBNGUI_FUZZ_CHECK(cluster < text.size());
    LIBNGUI_FUZZ_CHECK(!left_to_right || cluster >= previous);
    previous = cluster;
  }
  LIBNGUI_FUZZ_CHECK(shaped.glyphs.size() == shaped.positions.size());
  LIBNGUI_FUZZ_CHECK(measured == shaped.advance);
  std::size_t run_end = 0;
  for (const ngui::text::ShapedFontRun& run : shaped.font_runs) {
    LIBNGUI_FUZZ_CHECK(run.end >= run_end && run.end <= shaped.glyphs.size());
    // one of the bundled fonts: this text system has no source of others
    LIBNGUI_FUZZ_CHECK(std::ranges::any_of(
        bundled, [&](const ngui::text::FontFamilyStyle& style) {
          return style.font == run.font;
        }));
    run_end = run.end;
  }
  LIBNGUI_FUZZ_CHECK(shaped.font_runs.empty() ||
                     run_end == shaped.glyphs.size());
  std::size_t viewed = 0;
  for (const ngui::gfx::GlyphRun& run : shaped.runs()) {
    LIBNGUI_FUZZ_CHECK(run.glyphs.size() == run.positions.size());
    LIBNGUI_FUZZ_CHECK(run.clusters.size() == run.glyphs.size());
    viewed += run.glyphs.size();
  }
  LIBNGUI_FUZZ_CHECK(viewed == shaped.glyphs.size());
  if (is_valid_utf8(text)) {
    LIBNGUI_FUZZ_CHECK(is_valid_utf8(truncated));
    LIBNGUI_FUZZ_CHECK(truncated == text || truncated.empty() ||
                       is_truncation_of(truncated, text, mode));
  }
}
