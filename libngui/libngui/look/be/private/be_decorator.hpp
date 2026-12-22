/*
 * Copyright 2001-2013 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/add-ons/decorators/BeDecorator/BeDecorator.h (commit
 * b1d497bb69)
 */
#pragma once

// The window frame of the look "be": Haiku's BeDecorator, the yellow tab of
// BeOS R5, ported line by line (K3). The buttons' bitmaps are drawn directly,
// pixel by pixel, instead of through a cache of bitmaps.

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/look/private/decorator.hpp>

namespace ngui::look::details {

class BeDecorator : public Decorator {
 public:
  explicit BeDecorator(const text::TextSystem& text);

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
  void get_button_size_and_offset(const gfx::Rect& tab_rect, float* offset,
                                  float* size, float* inset) const override;

 private:
  static void draw_bevel_rect(gfx::Canvas& canvas, const gfx::Rect& rect,
                              bool down, const gfx::Color& light,
                              const gfx::Color& shadow);
};

}  // namespace ngui::look::details
