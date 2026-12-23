/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "support/fixed_text_system.hpp"
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>

namespace ngui::test {

// A Canvas and a DrawContext over it, for a look to draw into: with the
// default palette and the fixed metrics (size 12, ascent 9, descent 3, 7 px
// per byte), or those given.
class LookDrawing {
 public:
  explicit LookDrawing(gfx::Size size,
                       const look::Palette& palette = look::Palette::light(),
                       const text::TextSystem& text = fixed_text())
      : canvas_(gfx::Rect::from_size({0, 0}, size)),
        context_{.canvas = canvas_,
                 .caps = caps_,
                 .palette = palette,
                 .text = text,
                 .scale = 1} {}

  look::DrawContext& context() { return context_; }

  gfx::DisplayListRef finish() { return canvas_.finish(); }

 private:
  static const text::TextSystem& fixed_text() {
    static const FixedTextSystem text;
    return text;
  }

  gfx::Canvas canvas_;
  const gfx::extension::Caps caps_;
  look::DrawContext context_;
};

}  // namespace ngui::test
