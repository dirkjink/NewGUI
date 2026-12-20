/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// A gallery of controls drawn by a look, and the states it leaves out, for
// the snapshot tests of the looks; in the colors of the current scheme
// (scheme_palette()).

#include "support/fixed_text_system.hpp"
#include "support/look_variants.hpp"
#include <libngui/gfx/canvas.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>

#include <array>

namespace ngui::test {

// Controls of \a look without labels on a panel of 240 × 136: a
// row of buttons (normal, default, pressed, disabled), check boxes and
// radio buttons (off, on, partially on), a slider and a scroll bar, a menu
// field, a text control and a group frame.
inline gfx::DisplayListRef look_gallery(const look::ControlLook& look) {
  const gfx::Color panel =
      scheme_palette().get(look::ColorRole::panel_background);
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  gfx::Canvas canvas({0, 0, 240, 136});
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = scheme_palette(),
                            .text = text,
                            .scale = 1};
  canvas.fill_rect({0, 0, 240, 136}, {.color = panel});

  const auto button = [&](gfx::Rect rect, look::ControlStateFlags flags) {
    look.draw_button_frame(context, rect, panel, panel, flags);
    look.draw_button_background(context, rect, panel, flags);
  };
  button({8, 8, 58, 32}, {});
  button({64, 5, 120, 35}, look::ControlState::default_button);
  button({126, 8, 176, 32}, look::ControlState::activated);
  button({182, 8, 232, 32}, look::ControlState::disabled);

  const auto marks = std::to_array<look::ControlStateFlags>(
      {{},
       look::ControlState::activated,
       look::ControlState::partially_activated});
  float x = 8;
  for (const look::ControlStateFlags flags : marks) {
    gfx::Rect box{x, 42, x + 14, 56};
    look.draw_check_box(context, box, panel, flags);
    gfx::Rect radio{x + 20, 42, x + 34, 56};
    look.draw_radio_button(context, radio, panel, flags);
    x += 44;
  }
  gfx::Rect focused{140, 42, 154, 56};
  look.draw_check_box(
      context, focused, panel,
      look::ControlState::activated | look::ControlState::focused);

  const gfx::Rect bar{8, 70, 120, 76};
  look.draw_slider_bar(context, bar, panel,
                       scheme_palette().get(look::ColorRole::control_highlight),
                       look.slider_bar_color(scheme_palette(), panel), 0.4F, {},
                       layout::Orientation::horizontal);
  gfx::Rect thumb{48, 64, 64, 82};
  look.draw_slider_thumb(context, thumb, panel, {},
                         layout::Orientation::horizontal);

  const gfx::Rect scroll{130, 66, 232, 80};
  const gfx::Rect scroll_border = scroll;
  look.draw_scroll_bar_border(context, scroll_border, panel, {},
                              layout::Orientation::horizontal);
  gfx::Rect track{144, 67, 218, 79};
  look.draw_scroll_bar_background(context, track, panel, {},
                                  layout::Orientation::horizontal);
  gfx::Rect knob{160, 67, 190, 79};
  look.draw_scroll_bar_thumb(context, knob, panel, {},
                             layout::Orientation::horizontal,
                             look::KnobStyle::lines);
  look.draw_scroll_bar_button(
      context, {131, 67, 144, 79}, panel,
      scheme_palette().get(look::ColorRole::control_text), {},
      look::ArrowDirection::left, layout::Orientation::horizontal, false);
  look.draw_scroll_bar_button(
      context, {218, 67, 231, 79}, panel,
      scheme_palette().get(look::ColorRole::control_text), {},
      look::ArrowDirection::right, layout::Orientation::horizontal, false);

  gfx::Rect menu_field{8, 92, 110, 114};
  look.draw_menu_field_frame(context, menu_field, panel, panel);
  look.draw_menu_field_background(context, menu_field, panel, true);

  gfx::Rect text_control{118, 92, 232, 114};
  look.draw_text_control_border(context, text_control, panel);

  gfx::Rect group{4, 120, 236, 132};
  look.draw_group_frame(context, group, panel);
  return canvas.finish();
}

// The states of \a look that the gallery leaves out, without labels, on a
// panel of 240 × 200: a disabled default button, a button with a
// pop-up arrow and a raised border; check boxes pressed (off and on), radio
// buttons focused (off and on) and a focused menu field; a horizontal scroll
// bar with the keyboard focus, its left arrow pressed and a thumb with
// dots, and disabled hash marks under a disabled slider bar; vertical
// scroll bars with lines and dots, a vertical slider with hash marks on
// both sides and a triangle thumb, splitters with borders (one pressed) and
// tabs at the bottom whose first tab is not selected.
inline gfx::DisplayListRef look_states(const look::ControlLook& look) {
  const look::Palette& palette = scheme_palette();
  const gfx::Color panel = palette.get(look::ColorRole::panel_background);
  const gfx::Color arrow = palette.get(look::ColorRole::control_text);
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  gfx::Canvas canvas({0, 0, 240, 200});
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = palette,
                            .text = text,
                            .scale = 1};
  canvas.fill_rect({0, 0, 240, 200}, {.color = panel});
  using look::ControlState;
  constexpr auto horizontal = layout::Orientation::horizontal;
  constexpr auto vertical = layout::Orientation::vertical;

  gfx::Rect default_button{8, 5, 72, 35};
  const look::ControlStateFlags off =
      ControlState::default_button | ControlState::disabled;
  look.draw_button_frame(context, default_button, panel, panel, off);
  look.draw_button_background(context, default_button, panel, off);
  gfx::Rect pop_up{80, 8, 150, 32};
  look.draw_button_frame(context, pop_up, panel, panel);
  look.draw_button_with_pop_up_background(context, pop_up, panel);
  gfx::Rect raised{160, 8, 232, 32};
  look.draw_raised_border(context, raised, panel);

  float x = 8;
  for (const look::ControlStateFlags flags :
       {look::ControlStateFlags(ControlState::clicked),
        ControlState::clicked | ControlState::activated}) {
    gfx::Rect box{x, 44, x + 14, 58};
    look.draw_check_box(context, box, panel, flags);
    x += 20;
  }
  for (const look::ControlStateFlags flags :
       {look::ControlStateFlags(ControlState::focused),
        ControlState::focused | ControlState::activated}) {
    gfx::Rect radio{x, 44, x + 14, 58};
    look.draw_radio_button(context, radio, panel, flags);
    x += 20;
  }
  gfx::Rect menu_field{100, 40, 232, 62};
  look.draw_menu_field_frame(context, menu_field, panel, panel,
                             ControlState::focused);
  look.draw_menu_field_background(context, menu_field, panel, true,
                                  ControlState::focused);

  look.draw_scroll_bar_border(context, {8, 70, 120, 84}, panel,
                              ControlState::focused, horizontal);
  gfx::Rect track{22, 71, 106, 83};
  look.draw_scroll_bar_background(context, track, panel, {}, horizontal);
  gfx::Rect dots{40, 71, 80, 83};
  look.draw_scroll_bar_thumb(context, dots, panel, {}, horizontal,
                             look::KnobStyle::dots);
  look.draw_scroll_bar_button(context, {9, 71, 22, 83}, panel, arrow, {},
                              look::ArrowDirection::left, horizontal, true);
  look.draw_scroll_bar_button(context, {106, 71, 119, 83}, panel, arrow, {},
                              look::ArrowDirection::right, horizontal);

  gfx::Rect marks{130, 66, 232, 88};
  look.draw_slider_hash_marks(context, marks, panel, 6, HashMarkLocation::both,
                              ControlState::disabled, horizontal);
  look.draw_slider_bar(context, {130, 74, 232, 80}, panel,
                       palette.get(look::ColorRole::control_highlight),
                       look.slider_bar_color(palette, panel), 0.5F,
                       ControlState::disabled, horizontal);

  x = 8;
  for (const look::KnobStyle knob :
       {look::KnobStyle::lines, look::KnobStyle::dots}) {
    look.draw_scroll_bar_border(context, {x, 96, x + 14, 196}, panel, {},
                                vertical);
    gfx::Rect column{x + 1, 110, x + 13, 182};
    look.draw_scroll_bar_background(context, column, panel, {}, vertical);
    gfx::Rect thumb{x + 1, 125, x + 13, 165};
    look.draw_scroll_bar_thumb(context, thumb, panel, {}, vertical, knob);
    look.draw_scroll_bar_button(context, {x + 1, 97, x + 13, 110}, panel, arrow,
                                {}, look::ArrowDirection::up, vertical);
    look.draw_scroll_bar_button(context, {x + 1, 182, x + 13, 195}, panel,
                                arrow, {}, look::ArrowDirection::down,
                                vertical);
    x += 20;
  }

  gfx::Rect vertical_marks{52, 100, 76, 190};
  look.draw_slider_hash_marks(context, vertical_marks, panel, 5,
                              HashMarkLocation::both, {}, vertical);
  look.draw_slider_bar(context, {61, 100, 67, 190}, panel,
                       palette.get(look::ColorRole::control_highlight),
                       look.slider_bar_color(palette, panel), 0.3F, {},
                       vertical);
  gfx::Rect triangle{56, 120, 72, 136};
  look.draw_slider_triangle(context, triangle, panel, {}, vertical);

  gfx::Rect side_by_side{90, 96, 98, 160};
  look.draw_splitter(context, side_by_side, panel, horizontal);
  gfx::Rect stacked{106, 96, 232, 104};
  look.draw_splitter(context, stacked, panel, vertical, ControlState::clicked);

  return canvas.finish();
}

}  // namespace ngui::test
