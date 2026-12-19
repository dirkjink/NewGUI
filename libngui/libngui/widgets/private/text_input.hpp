/*
 * Copyright 2001-2015, Haiku Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The text view inside a TextField (Haiku's _BTextInput_). Internal.

#include <libngui/widgets/text_view.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace ngui::widgets {
class TextField;
}  // namespace ngui::widgets

namespace ngui::widgets::details {

class TextInput : public widgets::TextView {
 public:
  TextInput(gfx::Rect frame, gfx::Rect text_rect, ResizingMode resizing_mode,
            ViewFlags flags);

  void mouse_down(gfx::Point where) override;
  void key_down(std::string_view bytes) override;
  void make_focus(bool state = true) override;
  gfx::Size min_size() override;

  void set_initial_text();
  // set_text() without the modification message (ADR-140)
  void set_text_quietly(std::string_view text);

  void paste(Clipboard* clipboard) override;

  // part of its text control, which is the accessible node
  void get_accessible_info(accessibility::AccessibleInfo* info) const override;

 protected:
  void insert_text(std::string_view text, std::int32_t offset,
                   const widgets::TextRunArray* runs) override;
  void delete_text(std::int32_t from_offset, std::int32_t to_offset) override;

 private:
  [[nodiscard]] widgets::TextField* text_control();

  std::optional<std::string> previous_text_;
  bool in_mouse_down_ = false;
  bool quiet_ = false;
};

}  // namespace ngui::widgets::details
