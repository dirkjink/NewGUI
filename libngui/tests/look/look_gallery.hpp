/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// A gallery of controls drawn by a look, for the snapshot tests of the
// looks.

#include <libngui/gfx/canvas.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>

#include "support/fixed_text_system.hpp"

namespace ngui::test {

// Controls of \a look without labels on a panel of 240 × 136: a
// row of buttons (normal, default, pressed, disabled), check boxes and
// radio buttons (off, on, partially on), a slider and a scroll bar, a menu
// field, a text control and a group frame.
inline gfx::DisplayListRef LookGallery(const look::ControlLook& look) {
  const gfx::Color kPanel =
      look::Palette::get_default().get(look::ColorRole::panel_background);
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  gfx::Canvas canvas({0, 0, 240, 136});
  look::DrawContext context{canvas, caps, look::Palette::get_default(), text,
                            1};
  canvas.fill_rect({0, 0, 240, 136}, {.color = kPanel});

  const auto button = [&](gfx::Rect rect, look::ControlStateFlags flags) {
    look.draw_button_frame(context, rect, kPanel, kPanel, flags);
    look.draw_button_background(context, rect, kPanel, flags);
  };
  button({8, 8, 58, 32}, {});
  button({64, 5, 120, 35}, look::ControlState::default_button);
  button({126, 8, 176, 32}, look::ControlState::activated);
  button({182, 8, 232, 32}, look::ControlState::disabled);

  const look::ControlStateFlags marks[] = {
      {},
      look::ControlState::activated,
      look::ControlState::partially_activated};
  float x = 8;
  for (const look::ControlStateFlags flags : marks) {
    gfx::Rect box{x, 42, x + 14, 56};
    look.draw_check_box(context, box, kPanel, flags);
    gfx::Rect radio{x + 20, 42, x + 34, 56};
    look.draw_radio_button(context, radio, kPanel, flags);
    x += 44;
  }
  gfx::Rect focused{140, 42, 154, 56};
  look.draw_check_box(
      context, focused, kPanel,
      look::ControlState::activated | look::ControlState::focused);

  gfx::Rect bar{8, 70, 120, 76};
  look.draw_slider_bar(
      context, bar, kPanel,
      look::Palette::get_default().get(look::ColorRole::control_highlight),
      look.slider_bar_color(look::Palette::get_default(), kPanel), 0.4f, {},
      layout::Orientation::horizontal);
  gfx::Rect thumb{48, 64, 64, 82};
  look.draw_slider_thumb(context, thumb, kPanel, {},
                         layout::Orientation::horizontal);

  gfx::Rect scroll{130, 66, 232, 80};
  gfx::Rect scrollBorder = scroll;
  look.draw_scroll_bar_border(context, scrollBorder, kPanel, {},
                              layout::Orientation::horizontal);
  gfx::Rect track{144, 67, 218, 79};
  look.draw_scroll_bar_background(context, track, kPanel, {},
                                  layout::Orientation::horizontal);
  gfx::Rect knob{160, 67, 190, 79};
  look.draw_scroll_bar_thumb(context, knob, kPanel, {},
                             layout::Orientation::horizontal,
                             look::KnobStyle::lines);
  look.draw_scroll_bar_button(
      context, {131, 67, 144, 79}, kPanel,
      look::Palette::get_default().get(look::ColorRole::control_text), {},
      look::ArrowDirection::left, layout::Orientation::horizontal, false);
  look.draw_scroll_bar_button(
      context, {218, 67, 231, 79}, kPanel,
      look::Palette::get_default().get(look::ColorRole::control_text), {},
      look::ArrowDirection::right, layout::Orientation::horizontal, false);

  gfx::Rect menuField{8, 92, 110, 114};
  look.draw_menu_field_frame(context, menuField, kPanel, kPanel);
  look.draw_menu_field_background(context, menuField, kPanel, true);

  gfx::Rect textControl{118, 92, 232, 114};
  look.draw_text_control_border(context, textControl, kPanel);

  gfx::Rect group{4, 120, 236, 132};
  look.draw_group_frame(context, group, kPanel);
  return canvas.finish();
}

}  // namespace ngui::test
