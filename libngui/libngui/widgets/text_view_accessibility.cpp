/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of TextView that handles the accessible text of the view: its runs,
// positions and actions. The other parts are in text_view.cpp and the other
// text_view_*.cpp files.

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

namespace {

// A text run of a text view: its bytes and where each character begins.
struct TextRunPiece {
  std::size_t start = 0;
  std::size_t end = 0;
  std::vector<std::size_t> characters;
};

// AccessKit's limit: indices of characters in a run are bytes.
constexpr std::size_t run_characters = 255;

// And so is a character's length in bytes.
constexpr std::size_t character_bytes = 255;

bool is_space(char c) { return c == ' ' || c == '\t' || c == '\n'; }

// Where the character of a text run that begins at \a offset of \a text ends:
// at the end of its grapheme, \a next. A grapheme of more bytes than a length
// can say (a letter with a hundred combining marks) is given in pieces of as
// many whole code points as fit, so that the lengths of a run add up to the
// bytes of its value.
std::size_t character_end(std::string_view text, std::size_t offset,
                          std::size_t next) {
  if (next - offset <= character_bytes) {
    return next;
  }
  std::size_t end = offset + character_bytes;
  while (end > offset && end < text.size() &&
         (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) {
    end--;
  }
  // bytes that are no UTF-8 are cut where the length ends
  return end > offset ? end : offset + character_bytes;
}

// The runs of \a text: a piece per line, or per 255 characters of one; an
// empty piece for an empty text or an empty last line.
std::vector<TextRunPiece> run_pieces(const text::TextLayout& layout,
                                     std::string_view text) {
  std::vector<TextRunPiece> pieces;
  for (std::int32_t i = 0; i < layout.count_lines(); i++) {
    const text::TextLayout::Line& line = layout.line_at(i);
    TextRunPiece piece;
    piece.start = line.start;
    for (std::size_t offset = line.start; offset < line.end;) {
      if (piece.characters.size() == run_characters) {
        piece.end = offset;
        pieces.push_back(std::move(piece));
        piece = TextRunPiece{};
        piece.start = offset;
      }
      piece.characters.push_back(offset);
      const std::size_t next = std::min(
          layout.next_boundary(offset, text::TextBoundary::grapheme), line.end);
      offset = character_end(text, offset, next);
    }
    piece.end = line.end;
    if (!piece.characters.empty() || pieces.empty() ||
        line.start == text.size()) {
      pieces.push_back(std::move(piece));
    }
  }
  if (pieces.empty()) {
    pieces.push_back(TextRunPiece{.start = 0, .end = 0, .characters = {}});
  }
  return pieces;
}

// The text run of \a piece for get_accessible_text(): its characters (as
// bullets if \a hidden), where the words begin, and where the characters
// are in \a view.
accessibility::AccessibleItem accessible_run(const TextView& view,
                                             const std::string& text,
                                             const text::TextLayout& layout,
                                             const TextRunPiece& piece,
                                             bool hidden) {
  accessibility::AccessibleItem run;
  run.info.role = accessibility::AccessibleRole::text_run;
  const gfx::Point start =
      view.point_at(static_cast<std::int32_t>(piece.start));
  const float height =
      view.caret_height(static_cast<std::int32_t>(piece.start));
  for (std::size_t k = 0; k < piece.characters.size(); k++) {
    const std::size_t offset = piece.characters[k];
    // the layout describes the text; should it not, no character
    // beyond it
    if (offset >= text.size()) {
      break;
    }
    const std::size_t next = std::min(
        k + 1 < piece.characters.size() ? piece.characters[k + 1] : piece.end,
        text.size());
    if (hidden) {
      run.info.value += "\u2022";
      run.info.character_lengths.push_back(3);
    } else {
      // at most character_bytes long (run_pieces()), so the lengths
      // describe all of the value
      run.info.value.append(text, offset, next - offset);
      run.info.character_lengths.push_back(
          static_cast<std::uint8_t>(next - offset));
      // a word begins after white space, and where the layout
      // sees one begin that is no white space
      if (!is_space(text[offset]) &&
          layout.is_boundary(offset, text::TextBoundary::word)) {
        run.info.word_starts.push_back(static_cast<std::uint8_t>(k));
      }
    }
    const float x = view.point_at(static_cast<std::int32_t>(offset)).x;
    const float after = text[offset] == '\n'
                            ? x
                            : view.point_at(static_cast<std::int32_t>(next)).x;
    run.info.character_positions.push_back(x - start.x);
    run.info.character_widths.push_back(std::max(after - x, 0.0F));
  }
  float right = start.x;
  if (!run.info.character_positions.empty()) {
    right = start.x + run.info.character_positions.back() +
            run.info.character_widths.back();
  }
  run.frame = {start.x, start.y, std::max(right, start.x + 1),
               start.y + height};
  return run;
}

// Where byte offset \a at is in the runs \a pieces.
accessibility::AccessibleTextPosition text_position(
    const std::vector<TextRunPiece>& pieces, std::size_t at) {
  for (std::size_t i = 0; i < pieces.size(); i++) {
    const TextRunPiece& piece = pieces[i];
    const bool last = i + 1 == pieces.size();
    if (at < piece.start || (at >= piece.end && !(last && at == piece.end))) {
      continue;
    }
    const auto before = std::ranges::count_if(
        piece.characters,
        [&](std::size_t character) { return character < at; });
    return accessibility::AccessibleTextPosition{
        .item = static_cast<std::int32_t>(i),
        .character = static_cast<std::int32_t>(before)};
  }
  return accessibility::AccessibleTextPosition{
      .item = static_cast<std::int32_t>(pieces.size() - 1), .character = 0};
}

}  // namespace

void TextView::get_accessible_info(accessibility::AccessibleInfo* info) const {
  View::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }
  if (is_typing_hidden()) {
    info->role = accessibility::AccessibleRole::password_input;
  } else if (!editable_ && !selectable_) {
    info->role = accessibility::AccessibleRole::label;
  } else {
    info->role = accessibility::AccessibleRole::multiline_text_input;
  }
  if (info->role == accessibility::AccessibleRole::label) {
    if (info->name.empty()) {
      info->name = text();
    }
    return;
  }
  if (!is_typing_hidden()) {
    info->value = text();
  }
  get_accessible_text(nullptr, &info->text_selection);
  if (selectable_) {
    info->actions |= accessibility::AccessibleAction::set_text_selection;
  }
  if (!editable_) {
    info->states |= accessibility::AccessibleState::read_only;
  } else {
    info->actions |= accessibility::AccessibleAction::set_value |
                     accessibility::AccessibleAction::replace_selected_text;
  }
}

void TextView::get_accessible_items(
    std::vector<accessibility::AccessibleItem>* items) const {
  if (items == nullptr || (!editable_ && !selectable_ && !is_typing_hidden())) {
    return;
  }
  get_accessible_text(items, nullptr);
}

void TextView::get_accessible_text(
    std::vector<accessibility::AccessibleItem>* runs,
    std::optional<accessibility::AccessibleTextSelection>* selection) const {
  const std::vector<TextRunPiece> pieces = run_pieces(layout_, text_);
  const bool hidden = is_typing_hidden();
  if (runs != nullptr) {
    for (const TextRunPiece& piece : pieces) {
      runs->push_back(accessible_run(*this, text_, layout_, piece, hidden));
    }
  }
  if (selection != nullptr) {
    // where a byte offset is in the runs
    const auto position = [&](std::int32_t offset) {
      return text_position(pieces, static_cast<std::size_t>(
                                       std::clamp(offset, 0, text_length())));
    };
    const bool caret_at_start =
        caret_offset_ == sel_start_ && sel_start_ != sel_end_;
    *selection = accessibility::AccessibleTextSelection{
        .anchor = position(caret_at_start ? sel_end_ : sel_start_),
        .focus = position(caret_at_start ? sel_start_ : sel_end_)};
  }
}

std::int32_t TextView::accessible_text_offset(
    accessibility::AccessibleTextPosition position) const {
  const std::vector<TextRunPiece> pieces = run_pieces(layout_, text_);
  if (position.item < 0 ||
      static_cast<std::size_t>(position.item) >= pieces.size() ||
      position.character < 0) {
    return -1;
  }
  const TextRunPiece& piece = pieces[static_cast<std::size_t>(position.item)];
  const auto character = static_cast<std::size_t>(position.character);
  if (character > piece.characters.size()) {
    return -1;
  }
  return static_cast<std::int32_t>(character < piece.characters.size()
                                       ? piece.characters[character]
                                       : piece.end);
}

std::expected<void, Error> TextView::perform_accessible_action(
    accessibility::AccessibleAction action, const Message& data) {
  switch (action) {
    case accessibility::AccessibleAction::set_value:
    case accessibility::AccessibleAction::replace_selected_text:
      return replace_accessible_text(action, data);
    case accessibility::AccessibleAction::set_text_selection:
      return select_accessible_text(data);
    default:
      return View::perform_accessible_action(action, data);
  }
}

// perform_accessible_action() for set_value and replace_selected_text.
std::expected<void, Error> TextView::replace_accessible_text(
    accessibility::AccessibleAction action, const Message& data) {
  const auto value = data.find_string("value");
  if (!value.has_value()) {
    return failure(ErrorCode::invalid_argument, "the action needs a \"value\"");
  }
  if (!editable_) {
    return failure(ErrorCode::not_supported, "the text cannot be edited");
  }
  // NewGUI: assistive technology types the text (ADR-006): the code
  // points disallow_char() names are dropped, as from a paste, and what
  // does not fit into max_bytes() is cut at the start of a code point.
  // set_value replaces the whole text, replace_selected_text the
  // selection; the caret is after the new text.
  const bool whole = action == accessibility::AccessibleAction::set_value;
  const std::int32_t from = whole ? 0 : sel_start_;
  const std::int32_t to = whole ? text_length() : sel_end_;
  const std::string text =
      fitting_max_bytes(filter_disallowed_chars(*value), to - from);
  if (from == to && text.empty()) {
    return {};
  }

  // the range as the selection, which the undo records and erase()
  // removes (select() does nothing in a view that cannot select,
  // where the members are the caret)
  if (selectable_) {
    select(from, to);
  } else {
    sel_start_ = from;
    sel_end_ = caret_offset_ = to;
  }
  if (TypingUndoBuffer* undo_buffer = typing_undo()) {
    undo_buffer->input_character(static_cast<std::int32_t>(text.size()));
  }
  erase();
  insert(from, text);
  const std::int32_t after = from + static_cast<std::int32_t>(text.size());
  select(after, after);
  scroll_to_offset(after);
  return {};
}

// perform_accessible_action() for set_text_selection.
std::expected<void, Error> TextView::select_accessible_text(
    const Message& data) {
  if (!selectable_) {
    return failure(ErrorCode::not_supported, "the text cannot be selected");
  }
  const std::int32_t anchor = accessible_text_offset(
      {.item = data.get_int32("anchorItem", -1),
       .character = data.get_int32("anchorCharacter", -1)});
  const std::int32_t focus = accessible_text_offset(
      {.item = data.get_int32("focusItem", -1),
       .character = data.get_int32("focusCharacter", -1)});
  if (anchor < 0 || focus < 0) {
    return failure(ErrorCode::invalid_argument, "no such place in the text");
  }
  select(std::min(anchor, focus), std::max(anchor, focus));
  return {};
}

}  // namespace ngui::widgets
