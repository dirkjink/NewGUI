/*
 * Copyright 2001-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/add-ons/decorators/FlatDecorator/FlatDecorator.h
 * (commit b1d497bb69)
 */
#pragma once

// The window frame of the look "flat": Haiku's FlatDecorator (made for the
// dark themes), ported line by line (K3); the buttons' bitmaps are drawn
// directly.

#include <libngui/look/private/decorator.hpp>

namespace ngui::look::details {

class FlatDecorator : public Decorator {
 public:
  explicit FlatDecorator(const text::TextSystem& text);

 protected:
  void draw_frame(compat::CompatView& view, compat::Rect rect) override;
  void draw_tab(compat::CompatView& view, Tab* tab,
                compat::Rect invalid) override;
  void draw_title(compat::CompatView& view, Tab* tab,
                  compat::Rect rect) override;
  void draw_close(compat::CompatView& view, Tab* tab,
                  compat::Rect frame) override;
  void draw_zoom(compat::CompatView& view, Tab* tab,
                 compat::Rect frame) override;

 private:
  void get_component_colors(Component component, ComponentColors& colors,
                            const Tab* tab) const;
  // Draws the border frame of a titled, document or modal window.
  void draw_titled_border(compat::CompatView& view, compat::Rect rect,
                          compat::Rect r) const;
  // Draws the border frame of a floating window.
  void draw_floating_border(compat::CompatView& view, compat::Rect rect,
                            compat::Rect r) const;
  // Draws the resize knob of a document window in the content's corner.
  void draw_resize_knob(compat::CompatView& view) const;
  // Draws the resize lines and the grip in the bottom right corner of the
  // border.
  void draw_resize_corner_lines(compat::CompatView& view,
                                compat::Rect rect) const;
  static void draw_blended_rect(compat::CompatView& view, compat::Rect rect,
                                bool down, const ComponentColors& colors);
};

}  // namespace ngui::look::details
