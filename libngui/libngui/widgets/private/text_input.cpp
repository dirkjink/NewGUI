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
 * invoke() (Haiku: InvokeNotify(..., B_CONTROL_MODIFIED)).
 *
 * Authors (Haiku):
 *      Frans van Nispen (xlr8@tref.nl)
 *      Marc Flerackers (mflerackers@androme.be)
 */

#include <libngui/widgets/private/text_input.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>

#include <cmath>
#include <cstdint>
#include <string>

namespace ngui::widgets::details {

TextInput::TextInput(gfx::Rect frame, gfx::Rect text_rect,
                     ResizingMode resizing_mode, ViewFlags flags)
    : widgets::TextView(frame, "_input_", text_rect, resizing_mode, flags) {
  set_word_wrap(false);
}

void TextInput::mouse_down(gfx::Point where) {
  // the hook of the view that had the focus may destroy this one (ADR-150)
  const ngui::details::ViewWatch watch(this);
  in_mouse_down_ = true;
  widgets::TextView::mouse_down(where);
  if (!watch.destroyed()) {
    in_mouse_down_ = false;
  }
}

void TextInput::key_down(std::string_view bytes) {
  // NewGUI: while an input method composes, Enter and Tab are its keys as
  // the other control keys are (TextView::key_down() leaves them alone).
  // Enter usually confirms the composition: the field would invoke with text
  // that is not entered yet, and Tab would leave the field with it.
  if (is_composing()) {
    widgets::TextView::key_down(bytes);
    return;
  }

  switch (bytes.empty() ? '\0' : bytes[0]) {
    case keys::enter: {
      widgets::TextField* control = text_control();
      if (control == nullptr || !control->is_enabled()) {
        break;
      }

      if (!previous_text_.has_value() || text() != *previous_text_) {
        // an override may destroy the field and this view with it (ADR-150)
        const ngui::details::ViewWatch watch(this);
        (void)control->invoke();
        if (watch.destroyed()) {
          return;
        }
        previous_text_ = std::string(text());
      }

      select_all();
      break;
    }

    case keys::tab:
      // Past TextView, as in Haiku.
      // NOLINTNEXTLINE(bugprone-parent-virtual-call)
      View::key_down(bytes);
      break;

    default:
      widgets::TextView::key_down(bytes);
      break;
  }
}

void TextInput::make_focus(bool state) {
  if (state == is_focus()) {
    return;
  }

  // the hook of the view that had the focus, or the control's invoke(), may
  // destroy this one or take it out (ADR-150)
  const ngui::details::ViewWatch watch(this);
  widgets::TextView::make_focus(state);
  if (watch.left_window()) {
    return;
  }

  if (state) {
    set_initial_text();
    if (!in_mouse_down_) {
      select_all();
    }
  } else {
    widgets::TextField* control = text_control();
    if (control != nullptr &&
        (!previous_text_.has_value() || text() != *previous_text_)) {
      (void)control->invoke();
      if (watch.destroyed()) {
        return;
      }
    }

    previous_text_.reset();
  }

  if (window() != nullptr) {
    // Invalidate parent to draw or remove the focus mark
    if (widgets::TextField* parent = text_control()) {
      parent->invalidate();
    }
  }
}

gfx::Size TextInput::min_size() {
  gfx::Size min{};
  min.h = std::ceil(line_height(0) + 2.0F);
  // we always add at least one pixel vertical inset top/bottom for
  // the text rect.
  min.w = min.h * 3;
  return layout::LayoutUtils::compose_size(explicit_min_size(), min);
}

void TextInput::set_initial_text() { previous_text_ = std::string(text()); }

void TextInput::paste(Clipboard* clipboard) {
  widgets::TextView::paste(clipboard);
  invalidate();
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
      !quiet_ && control != nullptr &&
      control->modification_message() != nullptr) {
    (void)control->invoke(control->modification_message());
  }
}

void TextInput::delete_text(std::int32_t from_offset, std::int32_t to_offset) {
  widgets::TextView::delete_text(from_offset, to_offset);

  if (widgets::TextField* control = text_control();
      !quiet_ && control != nullptr &&
      control->modification_message() != nullptr) {
    (void)control->invoke(control->modification_message());
  }
}

// NewGUI: a text set by the program is no modification by the user, so no
// message (ADR-140); Haiku sent one for the deletion and one for the
// insertion
void TextInput::set_text_quietly(std::string_view text) {
  quiet_ = true;
  set_text(text);
  quiet_ = false;
}

widgets::TextField* TextInput::text_control() {
  // NewGUI: nullptr while not yet a child (Haiku: debugger())
  return dynamic_cast<widgets::TextField*>(parent());
}

void TextInput::get_accessible_info(accessibility::AccessibleInfo* info) const {
  if (info != nullptr) {
    info->role = accessibility::AccessibleRole::none;
  }
}

}  // namespace ngui::widgets::details
