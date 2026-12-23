/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the views with a label before their field share (TextField, MenuField,
// AbstractSpinner): the room the label takes and the divider after it.

#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/private/view_text.hpp>

#include <cmath>
#include <string_view>

namespace ngui::widgets::details {

struct FieldLabel {
  // The pixels \a label takes in \a font (ViewText), 0 × 0 if empty. NewGUI:
  // a pixel count, one more than Haiku's height.
  static gfx::Size size(const text::Font* font, const text::TextSystem& text,
                        std::string_view label) {
    if (label.empty()) {
      return {0, 0};
    }
    const text::FontHeight height = ViewText::height(font, text);
    return {std::ceil(ViewText::width(font, text, label)),
            std::ceil(height.ascent) + std::ceil(height.descent) + 1};
  }

  // Where the field begins at the least behind a label \a label_width wide:
  // at 0 without a label.
  static float minimal_divider(float label_width, const look::ControlLook& look,
                               const text::TextSystem& text) {
    return label_width > 0 ? label_width + look.default_label_spacing(text) : 0;
  }

  // Whether a layout item has been given \a frame (Haiku's IsValid()).
  static bool is_valid_frame(const gfx::Rect& frame) {
    return frame.x1 >= frame.x0 && frame.y1 >= frame.y0;
  }
};

}  // namespace ngui::widgets::details
