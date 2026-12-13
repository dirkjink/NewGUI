/*
 * Copyright 2001-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The window frame of the look "haiku": Haiku's DefaultDecorator of the
// app_server (the tab with its gradient and the blended buttons), ported
// line by line (K3); the buttons' bitmaps are drawn directly.

#include <libngui/look/private/decorator.hpp>

namespace ngui::look::details {

class HaikuDecorator : public Decorator {
 public:
  explicit HaikuDecorator(const text::TextSystem& text);

 protected:
  void draw_frame(compat::CompatView& view, compat::BRect rect) override;
  void draw_tab(compat::CompatView& view, Tab* tab,
                compat::BRect invalid) override;
  void draw_title(compat::CompatView& view, Tab* tab,
                  compat::BRect rect) override;
  void draw_close(compat::CompatView& view, Tab* tab,
                  compat::BRect frame) override;
  void draw_zoom(compat::CompatView& view, Tab* tab,
                 compat::BRect frame) override;

 private:
  void get_component_colors(Component component, ComponentColors& colors,
                            const Tab* tab) const;
  static void draw_blended_rect(compat::CompatView& view, compat::BRect rect,
                                bool down, const ComponentColors& colors);
};

}  // namespace ngui::look::details
