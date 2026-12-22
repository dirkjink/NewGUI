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

#include <libngui/look/private/decorator.hpp>

namespace ngui::look::details {

class BeDecorator : public Decorator {
 public:
  explicit BeDecorator(const text::TextSystem& text);

 protected:
  void draw_frame(compat::CompatView& view, compat::Rect invalid) override;
  void draw_tab(compat::CompatView& view, Tab* tab,
                compat::Rect invalid) override;
  void draw_title(compat::CompatView& view, Tab* tab,
                  compat::Rect rect) override;
  void draw_close(compat::CompatView& view, Tab* tab,
                  compat::Rect frame) override;
  void draw_zoom(compat::CompatView& view, Tab* tab,
                 compat::Rect frame) override;
  void get_button_size_and_offset(const compat::Rect& tab_rect, float* offset,
                                  float* size, float* inset) const override;

 private:
  void get_component_colors(Component component, ComponentColors& colors,
                            const Tab* tab) const;
  // Draws the border frame of a titled, document or modal window.
  void draw_titled_border(compat::CompatView& view, compat::Rect invalid,
                          compat::Rect r) const;
  // Draws the border frame of a floating window.
  void draw_floating_border(compat::CompatView& view, compat::Rect invalid,
                            compat::Rect r) const;
  // Draws the resize knob of a document window in the content's corner.
  void draw_resize_knob(compat::CompatView& view) const;
  // Draws the two resize lines in the bottom right corner of the border.
  void draw_resize_corner_lines(compat::CompatView& view,
                                compat::Rect invalid) const;
  static void draw_bevel_rect(compat::CompatView& view, compat::Rect rect,
                              bool down, compat::RgbColor light,
                              compat::RgbColor shadow);
};

}  // namespace ngui::look::details
