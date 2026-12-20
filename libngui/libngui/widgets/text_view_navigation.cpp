/*
 * Copyright 2001-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/TextView.cpp (commit b1d497bb69), the
 * part of TextView that handles the character classes and the grapheme, word
 * and line boundaries.
 *
 * The rest of the class is in text_view.cpp, whose header lists the changes to
 * the original; each is marked with "NewGUI:" in the code.
 *
 * Authors (Haiku):
 *      Hiroshi Lockheimer (BTextView is based on his STEngine)
 *      John Scipione, jscipione@gmail.com
 *      Ingo Weinhold, ingo_weinhold@gmx.de
 *      Stephan Aßmus, superstippi@gmx.de
 *      Axel Dörfler, axeld@pinc-software.de
 *      Oliver Tappe, zooey@hirschkaefer.de
 *      Stefano Ceccherini, stefano.ceccherini@gmail.com
 *      Marc Flerackers, mflerackers@androme.be
 */

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/clipboard.hpp>
#include <libngui/clock.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/insets.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/region.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/byte_view.hpp>
#include <libngui/private/utf8_text.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_layout.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/private/text_style_buffer.hpp>
#include <libngui/widgets/private/text_undo_buffer.hpp>
#include <libngui/widgets/private/text_view_internal.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

// Haiku's character classes: a word (find_word()) is a run of characters of
// one class.
enum class TextView::CharClass : std::uint8_t {
  plain,
  whitespace,
  graphical,
  quote,
  punctuation,
  parens_open,
  parens_close,
  end_of_text
};

TextView::CharClass TextView::char_classification(std::int32_t offset) const {
  // NewGUI: hidden text is one word, without white space or line breaks
  // (as its TextLayout)
  if (hide_typing_ && byte_at(offset) != '\0') {
    return CharClass::plain;
  }

  switch (byte_at(offset)) {
    case '\0':
      return CharClass::end_of_text;

    case keys::space:
    case keys::tab:
    case keys::enter:
      return CharClass::whitespace;

    case '=':
    case '+':
    case '@':
    case '#':
    case '$':
    case '%':
    case '^':
    case '&':
    case '*':
    case '\\':
    case '|':
    case '<':
    case '>':
    case '/':
    case '~':
      return CharClass::graphical;

    case '\'':
    case '"':
      return CharClass::quote;

    case ',':
    case '.':
    case '?':
    case '!':
    case ';':
    case ':':
    case '-':
      return CharClass::punctuation;

    case '(':
    case '[':
    case '{':
      return CharClass::parens_open;

    case ')':
    case ']':
    case '}':
      return CharClass::parens_close;

    default:
      return CharClass::plain;
  }
}

std::int32_t TextView::next_grapheme_start(std::int32_t offset) const {
  // In the text's order (not on the screen: only the arrow keys move
  // visually). Always ahead, so that the loops stepping over the text end.
  if (offset >= text_length()) {
    return offset;
  }
  offset = std::max(offset, 0);
  const auto next = static_cast<std::int32_t>(layout_.next_boundary(
      static_cast<std::size_t>(offset), text::TextBoundary::grapheme));
  return std::clamp(next, offset + 1, text_length());
}

std::int32_t TextView::previous_grapheme_start(std::int32_t offset) const {
  // In the text's order; always back, so that the loops end.
  offset = std::min(offset, text_length());
  if (offset <= 0) {
    return 0;
  }
  const auto previous = static_cast<std::int32_t>(layout_.previous_boundary(
      static_cast<std::size_t>(offset), text::TextBoundary::grapheme));
  return std::clamp(previous, 0, offset - 1);
}

std::int32_t TextView::previous_line_start(std::int32_t offset) {
  if (offset <= 0) {
    return 0;
  }

  while (offset > 0) {
    offset = previous_grapheme_start(offset);
    if (char_classification(offset) == CharClass::whitespace &&
        byte_at(offset) == '\n') {
      return offset + 1;
    }
  }

  return offset;
}

std::int32_t TextView::next_line_end(std::int32_t offset) {
  const std::int32_t text_len = text_length();
  if (offset >= text_len) {
    return text_len;
  }

  while (offset < text_len) {
    if (char_classification(offset) == CharClass::whitespace &&
        byte_at(offset) == '\n') {
      break;
    }
    offset = next_grapheme_start(offset);
  }

  return offset;
}

std::int32_t TextView::previous_word_boundary(std::int32_t offset) {
  const CharClass char_type = char_classification(offset);
  std::int32_t previous = 0;
  while (offset > 0) {
    previous = previous_grapheme_start(offset);
    if (char_classification(previous) != char_type) {
      break;
    }
    offset = previous;
  }

  return offset;
}

std::int32_t TextView::next_word_boundary(std::int32_t offset) {
  const std::int32_t text_len = text_length();
  const CharClass char_type = char_classification(offset);
  while (offset < text_len) {
    offset = next_grapheme_start(offset);
    if (char_classification(offset) != char_type) {
      break;
    }
  }

  return offset;
}

std::int32_t TextView::previous_word_start(std::int32_t offset) {
  if (offset <= 1) {
    return 0;
  }

  --offset;
  // need to look at previous char
  if (char_classification(offset) != CharClass::plain) {
    // skip non-word characters
    while (offset > 0) {
      offset = previous_grapheme_start(offset);
      if (char_classification(offset) == CharClass::plain) {
        break;
      }
    }
  }
  while (offset > 0) {
    // skip to start of word
    const std::int32_t previous = previous_grapheme_start(offset);
    if (char_classification(previous) != CharClass::plain) {
      break;
    }
    offset = previous;
  }

  return offset;
}

std::int32_t TextView::next_word_end(std::int32_t offset) {
  const std::int32_t text_len = text_length();
  if (char_classification(offset) != CharClass::plain) {
    // skip non-word characters
    while (offset < text_len) {
      offset = next_grapheme_start(offset);
      if (char_classification(offset) == CharClass::plain) {
        break;
      }
    }
  }
  while (offset < text_len) {
    // skip to end of word
    offset = next_grapheme_start(offset);
    if (char_classification(offset) != CharClass::plain) {
      break;
    }
  }

  return offset;
}

}  // namespace ngui::widgets
