/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"
#include "support/scoped_default.hpp"
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/shape.hpp>  // IWYU pragma: keep, deletes a Shape
#include <libngui/private/foundation/byte_view.hpp>
#include <libngui/private/foundation/utf8_text.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// The characters BFont measures in \a text: a lead byte and its
// continuation bytes, the first byte always starting one.
std::size_t count_characters(std::string_view text) {
  std::size_t count = text.empty() ? 0 : 1;
  for (std::size_t i = 1; i < text.size(); i++) {
    if (!ngui::details::is_utf8_continuation(text[i])) {
      count++;
    }
  }
  return count;
}

bool is_finite(const ngui::gfx::Rect& rect) {
  return std::isfinite(rect.x0) && std::isfinite(rect.y0) &&
         std::isfinite(rect.x1) && std::isfinite(rect.y1);
}

}  // namespace

LIBNGUI_FUZZ_TARGET(FontMeasure) {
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
  static const std::unique_ptr<ngui::text::FontTextSystem> text_system =
      std::move(*ngui::text::FontTextSystem::create_bundled());
  if (data.empty()) {
    return;
  }
  const ngui::test::ScopedDefault<ngui::text::TextSystem> scoped_text(
      text_system.get());
  ngui::text::Font font =
      ngui::text::Font::of_role(static_cast<ngui::text::FontRole>(data[0] % 3));
  font.set_size(static_cast<float>((data[0] / 3 % 64) + 1));
  font.set_spacing(static_cast<ngui::text::FontSpacing>(data[0] % 4));
  const std::string text(ngui::details::byte_pointer<char>(data.data() + 1),
                         std::min<std::size_t>(data.size() - 1, 64));
  const ngui::text::EscapementDelta delta{.nonspace = 1.5F, .space = -2.5F};
  const auto strings = std::to_array<std::string_view>({text});

  // When
  const std::vector<float> escapements = font.get_escapements(text);
  const std::vector<float> spaced = font.get_escapements(text, &delta);
  const std::vector<ngui::text::EdgeInfo> edges = font.get_edges(text);
  const std::vector<ngui::gfx::Rect> glyphs =
      font.get_bounding_boxes_as_glyphs(text);
  const std::vector<ngui::gfx::Rect> string = font.get_bounding_boxes_as_string(
      text, ngui::text::FontMetricMode::screen, &delta);
  const std::vector<ngui::gfx::Rect> whole =
      font.get_bounding_boxes_for_strings(strings);
  const auto shapes = font.get_glyph_shapes(text);
  const std::vector<bool> has = font.get_has_glyphs(text);
  const std::vector<bool> has_here = font.get_has_glyphs(text, false);

  // Then
  const std::size_t count = count_characters(text);
  LIBNGUI_FUZZ_CHECK(escapements.size() == count && spaced.size() == count);
  LIBNGUI_FUZZ_CHECK(edges.size() == count && glyphs.size() == count);
  LIBNGUI_FUZZ_CHECK(string.size() == count && shapes.size() == count);
  LIBNGUI_FUZZ_CHECK(has.size() == count && has_here.size() == count);
  LIBNGUI_FUZZ_CHECK(whole.size() == 1 && is_finite(whole[0]));
  for (std::size_t i = 0; i < count; i++) {
    LIBNGUI_FUZZ_CHECK(std::isfinite(escapements[i]) &&
                       std::isfinite(spaced[i]));
    LIBNGUI_FUZZ_CHECK(std::isfinite(edges[i].left) &&
                       std::isfinite(edges[i].right));
    LIBNGUI_FUZZ_CHECK(is_finite(glyphs[i]) && is_finite(string[i]));
    LIBNGUI_FUZZ_CHECK(shapes[i] != nullptr);
    LIBNGUI_FUZZ_CHECK(!has_here[i] || has[i]);
  }
}
