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
  static FontHeight Height(const BFont* font, const TextSystem& text,
                           FontRole role = FontRole::Plain) {
    return font != nullptr ? text.Height(font->Spec()) : text.Height(role);
  }

  static float Width(const BFont* font, const TextSystem& text,
                     std::string_view string, FontRole role = FontRole::Plain) {
    return font != nullptr ? text.StringWidth(string, font->Spec())
                           : text.StringWidth(string, role);
  }

  static std::string Truncate(const BFont* font, const TextSystem& text,
                              std::string_view string, float width,
                              TruncationMode mode,
                              FontRole role = FontRole::Plain) {
    return font != nullptr ? text.Truncate(string, width, mode, font->Spec())
                           : text.Truncate(string, width, mode, role);
  }

  static ShapedText Shape(const BFont* font, const TextSystem& text,
                          std::string_view string,
                          FontRole role = FontRole::Plain) {
    return font != nullptr ? text.Shape(string, font->Spec())
                           : text.Shape(string, role);
  }
};

}  // namespace ngui::detail
