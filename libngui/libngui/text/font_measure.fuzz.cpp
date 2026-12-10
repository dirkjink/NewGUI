/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <libngui/gfx/shape.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/font_text_system.hpp>

namespace {

// The characters BFont measures in \a text: a lead byte and its
// continuation bytes, the first byte always starting one.
std::size_t CountCharacters(std::string_view text) {
  std::size_t count = text.empty() ? 0 : 1;
  for (std::size_t i = 1; i < text.size(); i++) {
    if ((static_cast<unsigned char>(text[i]) & 0xc0) != 0x80) {
      count++;
    }
  }
  return count;
}

bool IsFinite(const ngui::gfx::Rect& rect) {
  return std::isfinite(rect.x0) && std::isfinite(rect.y0) &&
         std::isfinite(rect.x1) && std::isfinite(rect.y1);
}

}  // namespace

NGUI_FUZZ_TARGET(FontMeasure) {
  // What is tested: The measuring of BFont (escapements with and without
  // a delta, edges, bounding boxes as glyphs, as a string and for the
  // string, glyph shapes, has-glyphs with and without fallbacks) with the
  // bundled text system on arbitrary bytes: the first byte chooses the
  // role, the size (1 to 64 px) and the spacing, the rest is the text (at
  // most 64 bytes).
  // Success criteria: No crash or sanitizer report; every function gives
  // one value per character (a lead byte and its continuation bytes),
  // all finite; the string's box is one.
  // Why it matters: Ported code measures text from users and files
  // character by character; broken UTF-8 must not throw it off.
  //
  // Given
  static const std::unique_ptr<ngui::text::FontTextSystem> kText =
      std::move(*ngui::text::FontTextSystem::CreateBundled());
  if (data.empty()) {
    return;
  }
  ngui::TextSystem::SetDefault(kText.get());
  ngui::BFont font =
      ngui::BFont::OfRole(static_cast<ngui::FontRole>(data[0] % 3));
  font.SetSize(static_cast<float>(data[0] / 3 % 64 + 1));
  font.SetSpacing(static_cast<ngui::BFontSpacing>(data[0] % 4));
  const std::string text(reinterpret_cast<const char*>(data.data() + 1),
                         std::min<std::size_t>(data.size() - 1, 64));
  const ngui::BEscapementDelta delta{1.5f, -2.5f};
  const std::string_view strings[] = {text};

  // When
  const std::vector<float> escapements = font.GetEscapements(text);
  const std::vector<float> spaced = font.GetEscapements(text, &delta);
  const std::vector<ngui::BEdgeInfo> edges = font.GetEdges(text);
  const std::vector<ngui::gfx::Rect> glyphs =
      font.GetBoundingBoxesAsGlyphs(text);
  const std::vector<ngui::gfx::Rect> string = font.GetBoundingBoxesAsString(
      text, ngui::BFontMetricMode::Screen, &delta);
  const std::vector<ngui::gfx::Rect> whole =
      font.GetBoundingBoxesForStrings(strings);
  const auto shapes = font.GetGlyphShapes(text);
  const std::vector<bool> has = font.GetHasGlyphs(text);
  const std::vector<bool> hasHere = font.GetHasGlyphs(text, false);
  ngui::TextSystem::SetDefault(nullptr);

  // Then
  const std::size_t count = CountCharacters(text);
  NGUI_FUZZ_CHECK(escapements.size() == count && spaced.size() == count);
  NGUI_FUZZ_CHECK(edges.size() == count && glyphs.size() == count);
  NGUI_FUZZ_CHECK(string.size() == count && shapes.size() == count);
  NGUI_FUZZ_CHECK(has.size() == count && hasHere.size() == count);
  NGUI_FUZZ_CHECK(whole.size() == 1 && IsFinite(whole[0]));
  for (std::size_t i = 0; i < count; i++) {
    NGUI_FUZZ_CHECK(std::isfinite(escapements[i]) && std::isfinite(spaced[i]));
    NGUI_FUZZ_CHECK(std::isfinite(edges[i].left) &&
                    std::isfinite(edges[i].right));
    NGUI_FUZZ_CHECK(IsFinite(glyphs[i]) && IsFinite(string[i]));
    NGUI_FUZZ_CHECK(shapes[i] != nullptr);
    NGUI_FUZZ_CHECK(!hasHere[i] || has[i]);
  }
}
