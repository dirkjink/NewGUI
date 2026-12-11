/*
 * Copyright 2001-2020 Haiku Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/TextInput.cpp (commit
 * b1d497bb69), _BTextInput_, without archiving. NewGUI: make_resizable(true)
 * is set_word_wrap(false) (the text view does not resize itself, as in Haiku
 * without a container view); the modification message is sent with
 * Invoke() (Haiku: InvokeNotify(..., B_CONTROL_MODIFIED)).
 *
 * Authors (Haiku):
 *      Frans van Nispen (xlr8@tref.nl)
 *      Marc Flerackers (mflerackers@androme.be)
 */

#include <libngui/widgets/private/text_input.hpp>

#include <cmath>

#include <libngui/app_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/widgets/text_field.hpp>

namespace ngui::widgets::details {

TextInput::TextInput(gfx::Rect frame, gfx::Rect text_rect,
                     BResizingMode resizing_mode, BViewFlags flags)
    : widgets::TextView(frame, "_input_", text_rect, resizing_mode, flags) {
  set_word_wrap(false);
}

void TextInput::MouseDown(gfx::Point where) {
  in_mouse_down_ = true;
  widgets::TextView::MouseDown(where);
  in_mouse_down_ = false;
}

void TextInput::KeyDown(std::string_view bytes) {
  switch (bytes.empty() ? '\0' : bytes[0]) {
    case keys::kEnter: {
      widgets::TextField* control = text_control();
      if (control == nullptr || !control->is_enabled()) {
        break;
      }

      if (!previous_text_.has_value() || text() != *previous_text_) {
        (void)control->Invoke();
        previous_text_ = std::string(text());
      }

      select_all();
      break;
    }

    case keys::kTab:
      // Past TextView, as in Haiku.
      // NOLINTNEXTLINE(bugprone-parent-virtual-call)
      BView::KeyDown(bytes);
      break;

    default:
      widgets::TextView::KeyDown(bytes);
      break;
  }
}

void TextInput::MakeFocus(bool state) {
  if (state == IsFocus()) {
    return;
  }

  widgets::TextView::MakeFocus(state);

  if (state) {
    set_initial_text();
    if (!in_mouse_down_) {
      select_all();
    }
  } else {
    widgets::TextField* control = text_control();
    if (control != nullptr &&
        (!previous_text_.has_value() || text() != *previous_text_)) {
      (void)control->Invoke();
    }

    previous_text_.reset();
  }

  if (Window() != nullptr) {
    // Invalidate parent to draw or remove the focus mark
    if (widgets::TextField* parent = text_control()) {
      parent->Invalidate();
    }
  }
}

gfx::Size TextInput::MinSize() {
  gfx::Size min;
  min.h = std::ceil(line_height(0) + 2.0f);
  // we always add at least one pixel vertical inset top/bottom for
  // the text rect.
  min.w = min.h * 3;
  return layout::LayoutUtils::compose_size(ExplicitMinSize(), min);
}

void TextInput::set_initial_text() { previous_text_ = std::string(text()); }

void TextInput::paste(BClipboard* clipboard) {
  widgets::TextView::paste(clipboard);
  Invalidate();
}

void TextInput::insert_text(std::string_view text, std::int32_t offset,
                            const widgets::TextRunArray* runs) {
  // Filter all line breaks
  std::string filtered(text);
  for (char& c : filtered) {
    if (c == '\n' || c == '\r') {
      c = ' ';
    }
  }
  widgets::TextView::insert_text(filtered, offset, runs);

  if (widgets::TextField* control = text_control();
      control != nullptr && control->modification_message() != nullptr) {
    (void)control->Invoke(control->modification_message());
  }
}

void TextInput::delete_text(std::int32_t from_offset, std::int32_t to_offset) {
  widgets::TextView::delete_text(from_offset, to_offset);

  if (widgets::TextField* control = text_control();
      control != nullptr && control->modification_message() != nullptr) {
    (void)control->Invoke(control->modification_message());
  }
}

widgets::TextField* TextInput::text_control() {
  // NewGUI: nullptr while not yet a child (Haiku: debugger())
  return dynamic_cast<widgets::TextField*>(Parent());
}

void TextInput::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  if (info != nullptr) {
    info->role = accessibility::AccessibleRole::none;
  }
}

}  // namespace ngui::widgets::details
