/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "fuzz_target.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include <libngui/clipboard.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/text/font.hpp>
#include <libngui/widgets/text_view.hpp>

LIBNGUI_FUZZ_TARGET(TextStyle) {
  // What is tested: A stylable text view (not in a window), changed by
  // arbitrary bytes taken in triples: an operation and two arguments,
  // which insert and delete text, style ranges and the caret
  // (set_font_and_color() with three fonts, sizes, colors and modes), set
  // run arrays, select, cut, copy, paste and undo (a clipboard of its
  // own, emptied first), and switch the view between stylable and not; at
  // most 2048 bytes of text.
  // Success criteria: No crash or sanitizer report; after every operation
  // the run array of all of the text begins at 0, its offsets increase
  // and lie within the text, and no two neighboring runs have the same
  // font and color.
  // Why it matters: The runs follow every change of the text; when they
  // drift, text is drawn in the wrong style or read out of range.
  //
  // Given
  // empty at the start of each input, so that inputs do not depend on
  // each other
  static ngui::Clipboard clipboard("fuzz");
  if (clipboard.lock()) {
    (void)clipboard.clear();
    (void)clipboard.commit();
    clipboard.unlock();
  }
  ngui::widgets::TextView view({0, 0, 200, 100}, "fuzz", {0, 0, 200, 100});
  view.set_stylable(true);
  // pasting all of it again and again would double it
  view.set_max_bytes(2048);

  const auto font = [](std::uint8_t byte) {
    ngui::text::Font result = ngui::text::Font::plain();
    if ((byte & 1) != 0) {
      result = ngui::text::Font::bold();
    } else if ((byte & 2) != 0) {
      result = ngui::text::Font::fixed();
    }
    result.set_size(8.0F + (static_cast<float>((byte >> 2) % 4) * 6.0F));
    return result;
  };
  const auto colors = std::to_array<ngui::gfx::Color>(
      {ngui::gfx::Color::from_rgba8(255, 0, 0),
       ngui::gfx::Color::from_rgba8(0, 0, 255)});
  const auto modes = std::to_array<ngui::text::FontModeFlags>(
      {ngui::text::font_all, ngui::text::FontMode::size,
       ngui::text::FontMode::family_and_style, ngui::text::FontModeFlags{}});

  for (std::size_t i = 0; i + 2 < data.size(); i += 3) {
    const std::uint8_t op = data[i];
    const std::uint8_t a = data[i + 1];
    const std::uint8_t b = data[i + 2];
    const std::int32_t length = view.text_length();
    const std::int32_t from = length > 0 ? a % (length + 1) : 0;
    const std::int32_t to = length > 0 ? b % (length + 1) : 0;
    const std::int32_t low = from < to ? from : to;
    const std::int32_t high = from < to ? to : from;

    // When
    switch (op % 10) {
      case 0:
        view.insert(from, std::string(static_cast<std::size_t>((b % 5) + 1),
                                      static_cast<char>('a' + (op % 26))));
        break;
      case 1:
        view.erase(low, high);
        break;
      case 2: {
        const ngui::text::Font the_font = font(a);
        const ngui::gfx::Color* color =
            (op & 0x10) != 0 ? &colors.at(b & 1) : nullptr;
        view.set_font_and_color(low, high, &the_font, modes.at((op >> 5) % 4),
                                color);
        break;
      }
      case 3: {
        // the caret's style, for what is typed next
        view.select(from, from);
        const ngui::text::Font the_font = font(b);
        view.set_font_and_color(&the_font, modes.at((op >> 5) % 4),
                                &colors.at(a & 1));
        break;
      }
      case 4: {
        const ngui::widgets::TextRunArray runs = {
            {.offset = 0, .font = font(a), .color = colors[0]},
            {.offset = b % 4, .font = font(b), .color = colors[1]}};
        view.set_run_array(low, high, runs);
        break;
      }
      case 5:
        view.select(low, high);
        break;
      case 6:
        if ((op & 0x10) != 0) {
          view.cut(&clipboard);
        } else {
          view.copy(&clipboard);
        }
        break;
      case 7:
        view.paste(&clipboard);
        break;
      case 8:
        view.undo(&clipboard);
        break;
      case 9:
        view.set_stylable((op & 0x10) == 0);
        break;
      default:
        break;
    }

    // Then
    const std::int32_t text_length = view.text_length();
    const ngui::widgets::TextRunArray runs = view.run_array(0, text_length);
    LIBNGUI_FUZZ_CHECK(!runs.empty());
    LIBNGUI_FUZZ_CHECK(runs.front().offset == 0);
    for (std::size_t r = 1; r < runs.size(); r++) {
      LIBNGUI_FUZZ_CHECK(runs[r].offset > runs[r - 1].offset);
      LIBNGUI_FUZZ_CHECK(runs[r].offset < text_length);
      LIBNGUI_FUZZ_CHECK(!(runs[r].font == runs[r - 1].font &&
                           runs[r].color == runs[r - 1].color));
    }
  }
}
