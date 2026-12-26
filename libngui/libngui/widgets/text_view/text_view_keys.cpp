// SPDX-FileCopyrightText: 2001-2020 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Hiroshi Lockheimer
// SPDX-FileContributor: John Scipione <jscipione@gmail.com>
// SPDX-FileContributor: Ingo Weinhold <ingo_weinhold@gmx.de>
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
// SPDX-FileContributor: Axel Dörfler <axeld@pinc-software.de>
// SPDX-FileContributor: Oliver Tappe <zooey@hirschkaefer.de>
// SPDX-FileContributor: Stefano Ceccherini <stefano.ceccherini@gmail.com>
// SPDX-FileContributor: Marc Flerackers <mflerackers@androme.be>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/TextView.cpp (commit b1d497bb69), the
// part of TextView that handles the keyboard: key_down(), Backspace and Delete,
// the arrows, Home, End, the page keys and typed characters, and the navigation
// shortcuts that activate() installs.
//
// The rest of the class is in text_view.cpp, whose header lists the changes to
// the original; each is marked with "NewGUI:" in the code.
//
// Hiroshi Lockheimer: BTextView is based on his STEngine.

#include <libngui/app_defs.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>  // IWYU pragma: keep, destroys a MessageRunner
#include <libngui/messenger.hpp>
#include <libngui/private/current_event.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/private/widget_window_access.hpp>
#include <libngui/sound/private/user_input.hpp>
#include <libngui/sound/sound.hpp>
#include <libngui/text/text_layout.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/private/text_selection.hpp>
#include <libngui/widgets/private/text_style_buffer.hpp>
#include <libngui/widgets/private/text_undo_buffer.hpp>
#include <libngui/widgets/private/text_view_internal.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

namespace {

// The shortcuts activate() installs, in pairs that are installed only if
// the window has neither (Haiku's fInstalled... flags).
struct NavigationShortcut {
  std::uint8_t key;
  ModifierFlags modifiers;
  std::uint32_t what;
};

const auto navigation_shortcuts =
    std::to_array<std::array<NavigationShortcut, 2>>({
        {{{.key = keys::left_arrow,
           .modifiers = Modifier::command,
           .what = details::msg_navigate_arrow},
          {.key = keys::right_arrow,
           .modifiers = Modifier::command,
           .what = details::msg_navigate_arrow}}},
        {{{.key = keys::left_arrow,
           .modifiers = Modifier::command | Modifier::shift,
           .what = details::msg_navigate_arrow},
          {.key = keys::right_arrow,
           .modifiers = Modifier::command | Modifier::shift,
           .what = details::msg_navigate_arrow}}},
        {{{.key = keys::del,
           .modifiers = Modifier::command,
           .what = details::msg_remove_word},
          {.key = keys::backspace,
           .modifiers = Modifier::command,
           .what = details::msg_remove_word}}},
        {{{.key = keys::left_arrow,
           .modifiers = Modifier::option,
           .what = details::msg_navigate_arrow},
          {.key = keys::right_arrow,
           .modifiers = Modifier::option,
           .what = details::msg_navigate_arrow}}},
        {{{.key = keys::left_arrow,
           .modifiers = Modifier::option | Modifier::shift,
           .what = details::msg_navigate_arrow},
          {.key = keys::right_arrow,
           .modifiers = Modifier::option | Modifier::shift,
           .what = details::msg_navigate_arrow}}},
        {{{.key = keys::del,
           .modifiers = Modifier::option,
           .what = details::msg_remove_word},
          {.key = keys::backspace,
           .modifiers = Modifier::option,
           .what = details::msg_remove_word}}},
        {{{.key = keys::up_arrow,
           .modifiers = Modifier::option,
           .what = details::msg_navigate_arrow},
          {.key = keys::down_arrow,
           .modifiers = Modifier::option,
           .what = details::msg_navigate_arrow}}},
        {{{.key = keys::up_arrow,
           .modifiers = Modifier::option | Modifier::shift,
           .what = details::msg_navigate_arrow},
          {.key = keys::down_arrow,
           .modifiers = Modifier::option | Modifier::shift,
           .what = details::msg_navigate_arrow}}},
        {{{.key = keys::home,
           .modifiers = Modifier::command,
           .what = details::msg_navigate_page},
          {.key = keys::end,
           .modifiers = Modifier::command,
           .what = details::msg_navigate_page}}},
        {{{.key = keys::home,
           .modifiers = Modifier::command | Modifier::shift,
           .what = details::msg_navigate_page},
          {.key = keys::end,
           .modifiers = Modifier::command | Modifier::shift,
           .what = details::msg_navigate_page}}},
    });

}  // namespace

void TextView::key_down(std::string_view bytes) {
  if (bytes.empty()) {
    return;
  }

  const auto key_pressed = static_cast<std::uint8_t>(bytes[0]);

  if (!editable_) {
    // only arrow and page keys are allowed
    // (no need to hide the cursor)
    switch (key_pressed) {
      case keys::left_arrow:
      case keys::right_arrow:
      case keys::up_arrow:
      case keys::down_arrow:
        handle_arrow_key(key_pressed);
        break;

      case keys::home:
      case keys::end:
      case keys::page_up:
      case keys::page_down:
        handle_page_key(key_pressed);
        break;

      default:
        View::key_down(bytes);
        break;
    }

    return;
  }

  // NewGUI: an edit lays the text out, whose hooks may destroy the view
  const ngui::details::ViewWatch watch(this);
  if (is_composing()) {
    // NewGUI: the input method's own keys; typed text ends the
    // composition
    if (key_pressed < 0x20 || key_pressed == 0x7f) {
      return;
    }
    remove_inline_input();
    if (watch.destroyed()) {
      return;
    }
    composition_.reset();
  }

  // hide the caret
  hide_caret();

  switch (key_pressed) {
    case keys::backspace:
      handle_backspace();
      break;

    case keys::left_arrow:
    case keys::right_arrow:
    case keys::up_arrow:
    case keys::down_arrow:
      handle_arrow_key(key_pressed);
      break;

    case keys::del:
      handle_delete();
      break;

    case keys::home:
    case keys::end:
    case keys::page_up:
    case keys::page_down:
      handle_page_key(key_pressed);
      break;

    case keys::escape:
    case keys::insert:
    case keys::function_key:
      // ignore, pass it up to superclass
      View::key_down(bytes);
      break;

    default:
      if (disallowed_chars_.empty()) {
        handle_alpha_key(bytes);
        break;
      }
      {
        // NewGUI: the key's text without the code points disallow_char()
        // names, as a paste (Haiku compared the first byte and bailed out)
        const std::string allowed = filter_disallowed_chars(bytes);
        if (allowed.empty()) {
          sound::details::answer_user(sound::Cue::limit);
          return;
        }
        handle_alpha_key(allowed);
      }
      break;
  }

  // draw the caret
  if (!watch.destroyed() && selection_->is_empty()) {
    show_caret();
  }
}

void TextView::handle_backspace(std::optional<ModifierFlags> modifiers) {
  if (!editable_) {
    return;
  }

  const ModifierFlags flags = modifiers.has_value()
                                  ? *modifiers
                                  : ngui::details::current_modifiers(*this);
  const bool control_key_down = flags.has(Modifier::control);
  const bool option_key_down = flags.has(Modifier::option);
  const bool command_key_down = flags.has(Modifier::command);

  if ((command_key_down || option_key_down) && !control_key_down) {
    selection_->set_range(previous_word_start(selection_->caret()),
                          selection_->caret());
  }

  if (TypingUndoBuffer* undo_buffer = typing_undo()) {
    undo_buffer->backward_erase();
  }

  if (selection_->is_empty() && selection_->start() != 0) {
    selection_->set_range(previous_grapheme_start(selection_->start()),
                          selection_->end());
  }

  if (selection_->is_empty()) {
    sound::details::answer_user(sound::Cue::limit);
  }
  replace_range(selection_->start(), selection_->end(), {}, nullptr,
                CaretAfterEdit::behind_text, true);
}

// NewGUI: the selection between its anchor and the caret, after the caret
// moved visually from \a previous_caret (the anchor is the other end).
void TextView::select_from_anchor(std::int32_t previous_caret,
                                  std::int32_t* sel_start,
                                  std::int32_t* sel_end) const {
  const std::int32_t anchor = previous_caret == selection_->start()
                                  ? selection_->end()
                                  : selection_->start();
  *sel_start = std::min(anchor, selection_->caret());
  *sel_end = std::max(anchor, selection_->caret());
}

void TextView::handle_arrow_key(std::uint8_t arrow_key,
                                std::optional<ModifierFlags> modifiers) {
  // return if there's nothing left to do
  if (text_length() == 0) {
    return;
  }

  std::int32_t sel_start = selection_->start();
  std::int32_t sel_end = selection_->end();

  const ModifierFlags flags = modifiers.has_value()
                                  ? *modifiers
                                  : ngui::details::current_modifiers(*this);
  const bool shift_key_down = flags.has(Modifier::shift);

  switch (arrow_key) {
    case keys::left_arrow:
      move_caret_left(flags, &sel_start, &sel_end);
      break;

    case keys::right_arrow:
      move_caret_right(flags, &sel_start, &sel_end);
      break;

    case keys::up_arrow:
      move_caret_up(flags, &sel_start, &sel_end);
      break;

    case keys::down_arrow:
      move_caret_down(flags, &sel_start, &sel_end);
      break;

    default:
      break;
  }

  styles_->invalidate_null_style();

  if (editable_ || selectable_) {
    if (shift_key_down) {
      select(sel_start, sel_end);
    } else {
      select(selection_->caret(), selection_->caret());
    }

    // scroll if needed
    scroll_to_offset(selection_->caret());
  }
}

// The selection after the caret moved back from \a last_click_offset with
// shift down: extended at its start, or shrunk at its end.
void TextView::extend_selection_backward(std::int32_t last_click_offset,
                                         std::int32_t* sel_start,
                                         std::int32_t* sel_end) const {
  if (selection_->caret() < selection_->start()) {
    // extend selection to the left (or the top)
    *sel_start = selection_->caret();
    if (last_click_offset > selection_->start()) {
      // caret has jumped across "anchor"
      *sel_end = selection_->start();
    }
  } else {
    // shrink selection from the right (or the bottom)
    *sel_end = selection_->caret();
  }
}

// The selection after the caret moved forward from \a last_click_offset
// with shift down: extended at its end, or shrunk at its start.
void TextView::extend_selection_forward(std::int32_t last_click_offset,
                                        std::int32_t* sel_start,
                                        std::int32_t* sel_end) const {
  if (selection_->caret() > selection_->end()) {
    // extend selection to the right (or the bottom)
    *sel_end = selection_->caret();
    if (last_click_offset < selection_->end()) {
      // caret has jumped across "anchor"
      *sel_start = selection_->end();
    }
  } else {
    // shrink selection from the left (or the top)
    *sel_start = selection_->caret();
  }
}

// handle_arrow_key() for the left arrow: the caret and the new selection.
void TextView::move_caret_left(ModifierFlags flags, std::int32_t* sel_start,
                               std::int32_t* sel_end) {
  const bool shift_key_down = flags.has(Modifier::shift);
  const bool control_key_down = flags.has(Modifier::control);
  const bool option_key_down = flags.has(Modifier::option);
  const bool command_key_down = flags.has(Modifier::command);

  const std::int32_t last_click_offset = selection_->caret();

  if (!editable_ && !selectable_) {
    scroll_text_by(-details::horizontal_scroll_bar_step, 0);
  } else if (!selection_->is_empty() && !shift_key_down) {
    selection_->move_caret(selection_->start());
  } else if (layout_.has_right_to_left() && !command_key_down &&
             !option_key_down) {
    // NewGUI: visually over the grapheme left of the caret
    selection_->move_caret(static_cast<std::int32_t>(
        layout_.caret_left(static_cast<std::size_t>(selection_->caret()))));
    if (shift_key_down) {
      select_from_anchor(last_click_offset, sel_start, sel_end);
    }
  } else {
    if ((command_key_down || option_key_down) && !control_key_down) {
      selection_->move_caret(previous_word_start(selection_->caret()));
    } else {
      selection_->move_caret(previous_grapheme_start(selection_->caret()));
    }

    if (shift_key_down && selection_->caret() != last_click_offset) {
      extend_selection_backward(last_click_offset, sel_start, sel_end);
    }
  }
}

// handle_arrow_key() for the right arrow: the caret and the new selection.
void TextView::move_caret_right(ModifierFlags flags, std::int32_t* sel_start,
                                std::int32_t* sel_end) {
  const bool shift_key_down = flags.has(Modifier::shift);
  const bool control_key_down = flags.has(Modifier::control);
  const bool option_key_down = flags.has(Modifier::option);
  const bool command_key_down = flags.has(Modifier::command);

  const std::int32_t last_click_offset = selection_->caret();

  if (!editable_ && !selectable_) {
    scroll_text_by(details::horizontal_scroll_bar_step, 0);
  } else if (!selection_->is_empty() && !shift_key_down) {
    selection_->move_caret(selection_->end());
  } else if (layout_.has_right_to_left() && !command_key_down &&
             !option_key_down) {
    // NewGUI: visually over the grapheme right of the caret
    selection_->move_caret(static_cast<std::int32_t>(
        layout_.caret_right(static_cast<std::size_t>(selection_->caret()))));
    if (shift_key_down) {
      select_from_anchor(last_click_offset, sel_start, sel_end);
    }
  } else {
    if ((command_key_down || option_key_down) && !control_key_down) {
      selection_->move_caret(next_word_end(selection_->caret()));
    } else {
      selection_->move_caret(next_grapheme_start(selection_->caret()));
    }

    if (shift_key_down && selection_->caret() != last_click_offset) {
      extend_selection_forward(last_click_offset, sel_start, sel_end);
    }
  }
}

// handle_arrow_key() for the up arrow: the caret and the new selection.
void TextView::move_caret_up(ModifierFlags flags, std::int32_t* sel_start,
                             std::int32_t* sel_end) {
  const bool shift_key_down = flags.has(Modifier::shift);
  const bool control_key_down = flags.has(Modifier::control);
  const bool option_key_down = flags.has(Modifier::option);
  const bool command_key_down = flags.has(Modifier::command);

  const std::int32_t last_click_offset = selection_->caret();

  if (!editable_ && !selectable_) {
    scroll_text_by(0, -details::vertical_scroll_bar_step);
  } else if (!selection_->is_empty() && !shift_key_down) {
    selection_->move_caret(selection_->start());
  } else {
    if (option_key_down && !command_key_down && !control_key_down) {
      selection_->move_caret(previous_line_start(selection_->caret()));
    } else if (command_key_down && !option_key_down && !control_key_down) {
      scroll_text_to(0, 0);
      selection_->move_caret(0);
    } else {
      gfx::Point point = point_at(selection_->caret());
      const float height = caret_height(selection_->caret());
      // find the caret position on the previous
      // line by gradually moving the point up
      for (int i = 1; static_cast<float>(i) <= height; i++) {
        point.y--;
        const std::int32_t offset = offset_at(point);
        if (offset < selection_->caret() || static_cast<float>(i) == height) {
          selection_->move_caret(offset);
          break;
        }
      }
    }

    if (shift_key_down && selection_->caret() != last_click_offset) {
      extend_selection_backward(last_click_offset, sel_start, sel_end);
    }
  }
}

// handle_arrow_key() for the down arrow: the caret and the new selection.
void TextView::move_caret_down(ModifierFlags flags, std::int32_t* sel_start,
                               std::int32_t* sel_end) {
  const bool shift_key_down = flags.has(Modifier::shift);
  const bool control_key_down = flags.has(Modifier::control);
  const bool option_key_down = flags.has(Modifier::option);
  const bool command_key_down = flags.has(Modifier::command);

  const std::int32_t last_click_offset = selection_->caret();

  if (!editable_ && !selectable_) {
    scroll_text_by(0, details::vertical_scroll_bar_step);
  } else if (!selection_->is_empty() && !shift_key_down) {
    selection_->move_caret(selection_->end());
  } else {
    if (option_key_down && !command_key_down && !control_key_down) {
      selection_->move_caret(next_line_end(selection_->caret()));
    } else if (command_key_down && !option_key_down && !control_key_down) {
      scroll_text_to(0, text_rect_.y1 + layout_data_.bottom_inset);
      selection_->move_caret(text_length());
    } else {
      gfx::Point point = point_at(selection_->caret());
      const float height = caret_height(selection_->caret());
      point.y += height;
      selection_->move_caret(offset_at(point));
    }

    if (shift_key_down && selection_->caret() != last_click_offset) {
      extend_selection_forward(last_click_offset, sel_start, sel_end);
    }
  }
}

void TextView::handle_delete(std::optional<ModifierFlags> modifiers) {
  if (!editable_) {
    return;
  }

  const ModifierFlags flags = modifiers.has_value()
                                  ? *modifiers
                                  : ngui::details::current_modifiers(*this);
  const bool control_key_down = flags.has(Modifier::control);
  const bool option_key_down = flags.has(Modifier::option);
  const bool command_key_down = flags.has(Modifier::command);

  if ((command_key_down || option_key_down) && !control_key_down) {
    // NewGUI: the next grapheme (Haiku: + 1)
    selection_->set_range(
        selection_->caret(),
        next_grapheme_start(next_word_end(selection_->caret())));
  }

  if (TypingUndoBuffer* undo_buffer = typing_undo()) {
    undo_buffer->forward_erase();
  }

  if (selection_->is_empty() && selection_->end() != text_length()) {
    selection_->set_range(selection_->start(),
                          next_grapheme_start(selection_->end()));
  }

  if (selection_->is_empty()) {
    sound::details::answer_user(sound::Cue::limit);
  }
  replace_range(selection_->start(), selection_->end(), {}, nullptr,
                CaretAfterEdit::behind_text, true);
}

void TextView::handle_page_key(std::uint8_t page_key,
                               std::optional<ModifierFlags> modifiers) {
  const ModifierFlags flags = modifiers.has_value()
                                  ? *modifiers
                                  : ngui::details::current_modifiers(*this);
  const bool shift_key_down = flags.has(Modifier::shift);

  std::int32_t sel_start = selection_->start();
  std::int32_t sel_end = selection_->end();

  switch (page_key) {
    case keys::home:
      move_caret_home(flags, &sel_start, &sel_end);
      break;

    case keys::end:
      move_caret_end(flags, &sel_start, &sel_end);
      break;

    case keys::page_up:
      move_page_up(shift_key_down, &sel_start, &sel_end);
      break;

    case keys::page_down:
      move_page_down(shift_key_down, &sel_start, &sel_end);
      break;

    default:
      break;
  }

  if (editable_ || selectable_) {
    if (shift_key_down) {
      select(sel_start, sel_end);
    } else {
      select(selection_->caret(), selection_->caret());
    }

    scroll_to_offset(selection_->caret());
  }
}

// handle_page_key() for home: the caret and the new selection.
void TextView::move_caret_home(ModifierFlags flags, std::int32_t* sel_start,
                               std::int32_t* sel_end) {
  const bool shift_key_down = flags.has(Modifier::shift);
  const bool control_key_down = flags.has(Modifier::control);
  const bool option_key_down = flags.has(Modifier::option);
  const bool command_key_down = flags.has(Modifier::command);

  const std::int32_t last_click_offset = selection_->caret();

  if (!editable_ && !selectable_) {
    selection_->move_caret(0);
    scroll_text_to(0, 0);
    return;
  }

  if (command_key_down && !option_key_down && !control_key_down) {
    scroll_text_to(0, 0);
    selection_->move_caret(0);
  } else {
    // move cursor to start of current line
    selection_->move_caret(offset_at(line_at(last_click_offset)));
  }

  if (!shift_key_down) {
    *sel_start = *sel_end = selection_->caret();
  } else if (selection_->caret() != last_click_offset) {
    extend_selection_backward(last_click_offset, sel_start, sel_end);
  }
}

// handle_page_key() for end: the caret and the new selection.
void TextView::move_caret_end(ModifierFlags flags, std::int32_t* sel_start,
                              std::int32_t* sel_end) {
  const bool shift_key_down = flags.has(Modifier::shift);
  const bool control_key_down = flags.has(Modifier::control);
  const bool option_key_down = flags.has(Modifier::option);
  const bool command_key_down = flags.has(Modifier::command);

  const std::int32_t last_click_offset = selection_->caret();

  if (!editable_ && !selectable_) {
    selection_->move_caret(text_length());
    scroll_text_to(0, text_rect_.y1 + layout_data_.bottom_inset);
    return;
  }

  if (command_key_down && !option_key_down && !control_key_down) {
    scroll_text_to(0, text_rect_.y1 + layout_data_.bottom_inset);
    selection_->move_caret(text_length());
  } else {
    // If we are on the last line, just go to the last
    // character in the buffer, otherwise get the starting
    // offset of the next line, and go to the previous
    // character
    const std::int32_t current_line = line_at(last_click_offset);
    if (current_line + 1 < count_lines() &&
        !is_on_empty_last_line(offset_at(current_line + 1))) {
      selection_->move_caret(
          previous_grapheme_start(offset_at(current_line + 1)));
    } else {
      if (selection_->caret() != text_length()) {
        // This check is needed to avoid moving the
        // cursor when the cursor is on the last line,
        // and that line is empty
        selection_->move_caret(text_length());
        if (!hide_typing_ && byte_at(selection_->caret() - 1) == '\n') {
          selection_->move_caret(selection_->caret() - 1);
        }
      }
    }
  }

  if (!shift_key_down) {
    *sel_start = *sel_end = selection_->caret();
  } else if (selection_->caret() != last_click_offset) {
    extend_selection_forward(last_click_offset, sel_start, sel_end);
  }
}

// handle_page_key() for page up: the caret a page higher, the text
// scrolled with it, and the new selection.
void TextView::move_page_up(bool shift_key_down, std::int32_t* sel_start,
                            std::int32_t* sel_end) {
  const std::int32_t last_click_offset = selection_->caret();

  const gfx::Point current_pos = point_at(selection_->caret());
  const float line_height = caret_height(selection_->caret());
  gfx::Point next_pos{current_pos.x,
                      current_pos.y + line_height - bounds().height()};
  selection_->move_caret(offset_at(next_pos));
  next_pos = point_at(selection_->caret());
  scroll_text_by(0, next_pos.y - current_pos.y);

  if (!editable_ && !selectable_) {
    return;
  }

  if (!shift_key_down) {
    *sel_start = *sel_end = selection_->caret();
  } else if (selection_->caret() != last_click_offset) {
    extend_selection_backward(last_click_offset, sel_start, sel_end);
  }
}

// handle_page_key() for page down: the caret a page lower, the text
// scrolled with it, and the new selection.
void TextView::move_page_down(bool shift_key_down, std::int32_t* sel_start,
                              std::int32_t* sel_end) {
  const std::int32_t last_click_offset = selection_->caret();

  const gfx::Point current_pos = point_at(selection_->caret());
  gfx::Point next_pos{current_pos.x, current_pos.y + bounds().height()};
  selection_->move_caret(offset_at(next_pos));
  next_pos = point_at(selection_->caret());
  scroll_text_by(0, next_pos.y - current_pos.y);

  if (!editable_ && !selectable_) {
    return;
  }

  if (!shift_key_down) {
    *sel_start = *sel_end = selection_->caret();
  } else if (selection_->caret() != last_click_offset) {
    extend_selection_forward(last_click_offset, sel_start, sel_end);
  }
}

void TextView::handle_alpha_key(std::string_view bytes) {
  if (!editable_) {
    return;
  }

  // NewGUI: a character that does not fit changes nothing (Haiku recorded
  // it for undo and deleted the selection, then its _DoInsertText() refused
  // it)
  if (exceeds_max_bytes(selection_->length(), bytes.size())) {
    sound::details::answer_user(sound::Cue::limit);
    return;
  }

  // NewGUI: not in hidden text, which is one line. The indent is read
  // before anything changes, so that the undo step records all that goes
  // in (Haiku: the typed line break only, and undo left the indent); an
  // indent that does not fit is left out.
  std::string indent;
  if (autoindent_ && !hide_typing_ && bytes.size() == 1 &&
      bytes[0] == keys::enter) {
    std::int32_t start = 0;
    std::int32_t offset = 0;
    start = offset = offset_at(line_at(selection_->start()));

    while (byte_at(offset) != '\0' &&
           (byte_at(offset) == keys::tab || byte_at(offset) == keys::space) &&
           offset < selection_->start()) {
      offset++;
    }

    indent = get_text(start, offset - start);
    if (exceeds_max_bytes(selection_->length(), bytes.size() + indent.size())) {
      indent.clear();
    }
  }

  if (TypingUndoBuffer* undo_buffer = typing_undo()) {
    undo_buffer->input_character(
        static_cast<std::int32_t>(bytes.size() + indent.size()));
  }

  // NewGUI: the key and the indent go in as one text, laid out once (Haiku
  // inserted and laid out each)
  std::string typed(bytes);
  typed += indent;
  replace_range(selection_->start(), selection_->end(), typed, nullptr,
                CaretAfterEdit::behind_text, true);
}

// NewGUI: not limited by max_bytes(). What the user enters is checked
// before it comes here (insert(), handle_alpha_key()); undo and redo put
// back what was there (Haiku refused here, for all of them).
void TextView::do_insert_text(std::string_view text, std::int32_t offset,
                              const TextRunArray* runs, bool refresh) {
  cancel_input_method();

  if (!selection_->is_empty()) {
    select(selection_->start(), selection_->start());
  }

  offset = std::min(offset, text_length());

  // NewGUI: laid out unless the caller does
  replace_range(offset, offset, text, runs, CaretAfterEdit::follows_text, false,
                refresh);
}

void TextView::activate() {
  active_ = true;

  if (!selection_->is_empty()) {
    if (selectable_) {
      highlight(selection_->start(), selection_->end());
    }
  } else {
    show_caret();
  }

  Window* window = this->window();
  if (window == nullptr) {
    return;
  }

  // The window keeps Command keys for its shortcuts: those the text view
  // handles come to it as shortcuts, if the window has none of its own.
  for (const auto& pair : navigation_shortcuts) {
    if (window->has_shortcut(pair[0].key, pair[0].modifiers) ||
        window->has_shortcut(pair[1].key, pair[1].modifiers)) {
      continue;
    }
    for (const NavigationShortcut& shortcut : pair) {
      auto message = std::make_unique<Message>(shortcut.what);
      (void)message->add_int32("key", shortcut.key);
      (void)add_modifiers(*message, shortcut.modifiers);
      window->add_shortcut(shortcut.key, shortcut.modifiers, std::move(message),
                           this);
      installed_shortcuts_.emplace_back(shortcut.key, shortcut.modifiers);
    }
  }
}

void TextView::deactivate() {
  active_ = false;
  cancel_input_method();
  caret_runner_.reset();

  if (!selection_->is_empty()) {
    if (selectable_) {
      highlight(selection_->start(), selection_->end());
    }
  } else {
    hide_caret();
  }

  if (Window* window = this->window()) {
    // Only those still the view's: the application may have replaced one.
    for (const auto& [key, modifiers] : installed_shortcuts_) {
      ngui::details::WidgetWindowAccess::remove_shortcut_to(*window, key,
                                                            modifiers, this);
    }
  }
  installed_shortcuts_.clear();
}

}  // namespace ngui::widgets
