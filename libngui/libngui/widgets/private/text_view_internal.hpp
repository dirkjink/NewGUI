/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the translation units of TextView share (text_view.cpp,
// text_view_*.cpp, text_undo_buffer.hpp): the messages a text view sends
// itself, the scroll steps and the clipboard. Included by these files only.

#include <libngui/app_defs.hpp>
#include <libngui/clipboard.hpp>
#include <libngui/message.hpp>
#include <libngui/widgets/text_view.hpp>

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <span>
#include <string_view>

namespace ngui::widgets::details {

inline constexpr float horizontal_scroll_bar_step = 10.0F;
inline constexpr float vertical_scroll_bar_step = 12.0F;

inline constexpr std::uint32_t msg_navigate_arrow = four_char_code("_NVA");
inline constexpr std::uint32_t msg_navigate_page = four_char_code("_NVP");
inline constexpr std::uint32_t msg_remove_word = four_char_code("_RMW");
// NewGUI: the caret's timer (Haiku: pulse())
inline constexpr std::uint32_t msg_caret_blink = four_char_code("_TVB");
// While selecting: scroll towards a mouse outside (Haiku's _PING_ of
// TextTrackState)
inline constexpr std::uint32_t msg_track_ping = four_char_code("_TVP");

// The clipboard's text as bytes.
inline std::span<const std::byte> bytes(std::string_view text) {
  return std::as_bytes(std::span(text.data(), text.size()));
}

// The type of the runs on the clipboard.
inline constexpr std::string_view text_run_array_type =
    "application/x-vnd.Be-text_run_array";

// Puts \a text on \a clipboard in place of its content, with \a runs unless
// nullptr. NewGUI: the runs flattened (Haiku: the text_run_array as it is in
// memory).
// \return Whether the clipboard took the text: false if its content cannot
// be filled or the commit failed (the window system refused it).
inline bool put_on_clipboard(Clipboard* clipboard, std::string_view text,
                             const TextRunArray* runs) {
  // Clipboard::lock() always succeeds
  const std::scoped_lock guard(*clipboard);
  bool taken = false;
  (void)clipboard->clear();
  if (Message* clip = clipboard->data()) {
    taken =
        clip->add_data("text/plain", TypeCode::mime, bytes(text)).has_value();
    if (taken && runs != nullptr) {
      (void)clip->add_data(text_run_array_type, TypeCode::mime,
                           TextView::flatten_run_array(*runs));
    }
    taken = taken && clipboard->commit().has_value();
  }
  return taken;
}

}  // namespace ngui::widgets::details
