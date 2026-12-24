/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/text/text_layout.hpp>

#include "fuzz_target.hpp"
#include <libngui/gfx/point.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/private/foundation/byte_view.hpp>
#include <libngui/private/foundation/utf8_text.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_system.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

LIBNGUI_FUZZ_TARGET(TextLayout) {
  // What is tested: A TextLayout of arbitrary bytes in the bundled fonts:
  // the first byte chooses wrapping, alignment and the role and size of
  // a second style run, the second the width, the third where that run begins
  // and, by its top bit, whether the text is hidden (as bullets);
  // then points and offsets at every byte and some points.
  // Success criteria: No crash or sanitizer report; the lines cover the
  // text from 0 to its end without gaps, each but an empty last line
  // longer than zero, their tops increasing; offset_at() gives an offset
  // within the text; caret_left() and caret_right() from every offset stay
  // in the text and never stop before a UTF-8 continuation byte; in text
  // without right-to-left runs, moving the caret right from 0 reaches the
  // end in increasing steps (with them, the caret moves visually, so
  // right may go back).
  // Why it matters: Text views lay out whatever users type or paste,
  // including broken UTF-8 and very narrow widths.
  //
  // Given
  static const std::unique_ptr<ngui::text::FontTextSystem> text_system =
      std::move(*ngui::text::FontTextSystem::create_bundled());
  if (data.size() < 3) {
    return;
  }
  ngui::text::TextLayoutOptions options;
  options.wrap = (data[0] & 1) != 0;
  options.alignment =
      static_cast<ngui::layout::HorizontalAlignment>((data[0] >> 1) % 3);
  options.width = static_cast<float>(data[1]);
  options.hide_text = (data[2] & 0x80) != 0;
  const std::string text(ngui::details::byte_pointer<char>(data.data() + 3),
                         data.size() - 3);
  // the second run in another role, at 6 to 34 pixels
  const ngui::text::FontSpec second = {
      .font =
          text_system
              ->role_font(static_cast<ngui::text::FontRole>((data[0] >> 3) % 3))
              .font,
      .size = 6.0F + (static_cast<float>(data[0] >> 5) * 4.0F)};
  const std::vector<ngui::text::TextStyleRun> runs = {
      {.start = 0, .font = text_system->role_font(ngui::text::FontRole::plain)},
      {.start = text.empty() ? 0 : data[2] % (text.size() + 1),
       .font = second}};

  // When
  const ngui::text::TextLayout layout(*text_system, text, runs, options);

  // Then
  LIBNGUI_FUZZ_CHECK(layout.count_lines() >= 1);
  std::size_t expected = 0;
  float top = -1;
  for (std::int32_t i = 0; i < layout.count_lines(); i++) {
    const ngui::text::TextLayout::Line& line = layout.line_at(i);
    LIBNGUI_FUZZ_CHECK(line.start == expected);
    LIBNGUI_FUZZ_CHECK(line.end > line.start || i == layout.count_lines() - 1);
    LIBNGUI_FUZZ_CHECK(line.top > top);
    expected = line.end;
    top = line.top;
  }
  LIBNGUI_FUZZ_CHECK(expected == text.size());

  for (std::size_t offset = 0; offset <= text.size(); offset++) {
    const ngui::gfx::Point point = layout.point_at(offset);
    LIBNGUI_FUZZ_CHECK(layout.offset_at(point) <= text.size());
    LIBNGUI_FUZZ_CHECK(layout.offset_at({point.x + 3, point.y + 1}) <=
                       text.size());
  }
  // the start and end of the text, or before a byte that begins a code
  // point (a stray continuation byte at the start is not one)
  const auto on_boundary = [&](std::size_t offset) {
    return offset == 0 || offset == text.size() ||
           !ngui::details::is_utf8_continuation(text[offset]);
  };
  for (std::size_t offset = 0; offset <= text.size(); offset++) {
    const std::size_t right = layout.caret_right(offset);
    const std::size_t left = layout.caret_left(offset);
    LIBNGUI_FUZZ_CHECK(right <= text.size() && on_boundary(right));
    LIBNGUI_FUZZ_CHECK(left <= text.size() && on_boundary(left));
  }
  if (!layout.has_right_to_left()) {
    std::size_t caret = 0;
    while (caret < text.size()) {
      const std::size_t next = layout.caret_right(caret);
      LIBNGUI_FUZZ_CHECK(next > caret);
      if (next <= caret) {
        break;
      }
      caret = next;
    }
  }
  (void)layout.selection_rects(0, text.size());
}
