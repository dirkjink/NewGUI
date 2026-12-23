/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Text in a view's font (View::set_font(); the controls pass
// View::own_font()): without a font of its own the view's role (plain,
// bold for boxes), as before, so that a view without set_font() measures and
// draws exactly as the look does. While drawing, DrawContext::font is the
// same font.

#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>

#include <string>
#include <string_view>

namespace ngui::widgets::details {

struct ViewText {
  static text::FontHeight height(const text::Font* font,
                                 const text::TextSystem& text,
                                 text::FontRole role = text::FontRole::plain) {
    return font != nullptr ? text.height(font->spec()) : text.height(role);
  }

  static float width(const text::Font* font, const text::TextSystem& text,
                     std::string_view string,
                     text::FontRole role = text::FontRole::plain) {
    return font != nullptr ? text.string_width(string, font->spec())
                           : text.string_width(string, role);
  }

  static std::string truncate(const text::Font* font,
                              const text::TextSystem& text,
                              std::string_view string, float width,
                              text::TruncationMode mode,
                              text::FontRole role = text::FontRole::plain) {
    return font != nullptr ? text.truncate(string, width, mode, font->spec())
                           : text.truncate(string, width, mode, role);
  }

  static text::ShapedText shape(const text::Font* font,
                                const text::TextSystem& text,
                                std::string_view string,
                                text::FontRole role = text::FontRole::plain) {
    return font != nullptr ? text.shape(string, font->spec())
                           : text.shape(string, role);
  }
};

}  // namespace ngui::widgets::details
