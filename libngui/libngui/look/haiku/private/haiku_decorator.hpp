/*
 * Copyright 2001-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/servers/app/decorator/DefaultDecorator.h (commit
 * b1d497bb69)
 */
#pragma once

// The window frame of the look "haiku": Haiku's DefaultDecorator of the
// app_server (the tab with its gradient and the blended buttons), ported
// line by line (K3); the buttons' bitmaps are drawn directly.

#include <libngui/gfx/rect.hpp>
#include <libngui/look/private/decorator.hpp>

namespace ngui::look::details {

class HaikuDecorator : public Decorator {
 public:
  explicit HaikuDecorator(const text::TextSystem& text);

 protected:
  [[nodiscard]] ComponentColors component_colors(
      Component component) const override;
  void draw_titled_border(gfx::Canvas& canvas,
                          const gfx::Rect& border) const override;
  void draw_floating_border(gfx::Canvas& canvas,
                            const gfx::Rect& border) const override;
  void draw_resize_knob(gfx::Canvas& canvas) const override;
  void draw_resize_corner_lines(gfx::Canvas& canvas) const override;
  void draw_tab_background(gfx::Canvas& canvas) const override;
  void draw_close(gfx::Canvas& canvas, const gfx::Rect& rect) const override;
  void draw_zoom(gfx::Canvas& canvas, const gfx::Rect& rect) const override;

 private:
  // How many rows of the border the bottom of the tab covers in the frame's
  // color (Haiku: over the "white" of the frame).
  [[nodiscard]] int tab_bottom_rows() const;
  // One box of a button, sunk if \a down.
  void draw_blended_rect(gfx::Canvas& canvas, const gfx::Rect& rect,
                         bool down) const;
};

}  // namespace ngui::look::details
