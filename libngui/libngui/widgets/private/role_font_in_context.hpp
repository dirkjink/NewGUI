// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// A look draws a label in DrawContext::font, the plain font without one. A
// control whose labels have another role (ControlLook::button_font_role(),
// column_title_font_role()) and no font of its own gives it that role's.

#include <libngui/look/control_look.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>

#include <optional>

namespace ngui::widgets::details {

// While it lives, its context draws in the font of a role, unless the view
// drawn has a font of its own.
class RoleFontInContext {
 public:
  RoleFontInContext(look::DrawContext& context, text::FontRole role)
      : context_(context), before_(context.font) {
    if (before_ != nullptr || role == text::FontRole::plain) {
      return;
    }
    font_ =
        role == text::FontRole::bold ? text::Font::bold() : text::Font::fixed();
    context_.font = &*font_;
  }
  ~RoleFontInContext() { context_.font = before_; }
  RoleFontInContext(const RoleFontInContext&) = delete;
  RoleFontInContext& operator=(const RoleFontInContext&) = delete;
  RoleFontInContext(RoleFontInContext&&) = delete;
  RoleFontInContext& operator=(RoleFontInContext&&) = delete;

 private:
  // the context outlives it, both on the stack of draw()
  look::DrawContext&
      context_;  // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members)
  const text::Font* before_;
  std::optional<text::Font> font_;
};

}  // namespace ngui::widgets::details
