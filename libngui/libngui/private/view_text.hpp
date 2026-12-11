/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Text in a view's font (BView::SetFont(); the controls pass
// BView::_OwnFont()): without a font of its own the view's role (plain,
// bold for boxes), as before, so that a view without SetFont() measures and
// draws exactly as the look does. While drawing, DrawContext::font is the
// same font.

#include <string>
#include <string_view>

#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>

namespace ngui::detail {

struct ViewText {
  static text::FontHeight Height(const text::Font* font,
                                 const text::TextSystem& text,
                                 text::FontRole role = text::FontRole::plain) {
    return font != nullptr ? text.height(font->spec()) : text.height(role);
  }

  static float Width(const text::Font* font, const text::TextSystem& text,
                     std::string_view string,
                     text::FontRole role = text::FontRole::plain) {
    return font != nullptr ? text.string_width(string, font->spec())
                           : text.string_width(string, role);
  }

  static std::string Truncate(const text::Font* font,
                              const text::TextSystem& text,
                              std::string_view string, float width,
                              text::TruncationMode mode,
                              text::FontRole role = text::FontRole::plain) {
    return font != nullptr ? text.truncate(string, width, mode, font->spec())
                           : text.truncate(string, width, mode, role);
  }

  static text::ShapedText Shape(const text::Font* font,
                                const text::TextSystem& text,
                                std::string_view string,
                                text::FontRole role = text::FontRole::plain) {
    return font != nullptr ? text.shape(string, font->spec())
                           : text.shape(string, role);
  }
};

}  // namespace ngui::detail
