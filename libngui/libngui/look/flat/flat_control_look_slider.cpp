/*
 * Copyright 2021-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku:
 * src/add-ons/control_look/FlatControlLook/FlatControlLook.cpp (commit
 * b1d497bb69), the part of FlatControlLook that draws the sliders: bar and
 * thumb.
 *
 * The rest of the class is in flat_control_look.cpp, whose header lists the
 * changes to the original; each is marked with "NewGUI:" in the code.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 *      Nahuel Tello, ntello@unarix.com.ar
 */

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/gradient.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/compat/private/region.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/flat/private/flat_control_look.hpp>
#include <libngui/look/flat/private/flat_control_look_constants.hpp>
#include <libngui/look/haiku/private/haiku_control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace ngui::compat {

RgbColor FlatControlLook::slider_bar_color(const RgbColor& base) {
  return base.is_light()
             ? tint_color(ui_color(look::ColorRole::panel_background), 1.05F)
             : tint_color(ui_color(look::ColorRole::panel_background), 0.95F);
}

void FlatControlLook::draw_slider_bar(
    CompatView* view, Rect rect, const Rect& update_rect, const RgbColor& base,
    RgbColor left_fill_color, RgbColor right_fill_color, float slider_scale,
    look::ControlStateFlags flags, layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // separate the bar in two sides
  float slider_position = 0.0F;
  Rect left_bar_side = rect;
  Rect right_bar_side = rect;

  if (orientation == layout::Orientation::horizontal) {
    slider_position =
        std::floor(rect.left + 2 + ((rect.width() - 2) * slider_scale));
    left_bar_side.right = slider_position - 1;
    right_bar_side.left = slider_position;
  } else {
    // NOTE: position is reverse of coords
    slider_position = std::floor(rect.top + 2 +
                                 ((rect.height() - 2) * (1.0F - slider_scale)));
    left_bar_side.top = slider_position;
    right_bar_side.bottom = slider_position - 1;
  }

  // fill the background for the corners, exclude the middle bar for now
  // NewGUI: each side in its own fill color, as HaikuControlLook does;
  // Haiku's flat look swaps them (the fill color right of the thumb).
  view->push_state();
  view->clip_to_rect(left_bar_side);

  draw_slider_bar(view, rect, update_rect, base, left_fill_color, flags,
                  orientation);

  view->pop_state();

  view->push_state();
  view->clip_to_rect(right_bar_side);

  draw_slider_bar(view, rect, update_rect, base, right_fill_color, flags,
                  orientation);

  // restore the clipping constraints of the view
  view->pop_state();
}

void FlatControlLook::draw_slider_bar(CompatView* view, Rect rect,
                                      const Rect& update_rect,
                                      const RgbColor& base, RgbColor fill_color,
                                      look::ControlStateFlags flags,
                                      layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // separate the rect into corners
  Rect left_corner(rect);
  Rect right_corner(rect);
  Rect bar_rect(rect);

  if (orientation == layout::Orientation::horizontal) {
    left_corner.right = left_corner.left + left_corner.height();
    right_corner.left = right_corner.right - right_corner.height();
    bar_rect.left += std::ceil(bar_rect.height() / 2);
    bar_rect.right -= std::ceil(bar_rect.height() / 2);
  } else {
    left_corner.bottom = left_corner.top + left_corner.width();
    right_corner.top = right_corner.bottom - right_corner.width();
    bar_rect.top += std::ceil(bar_rect.width() / 2);
    bar_rect.bottom -= std::ceil(bar_rect.width() / 2);
  }

  // fill the background for the corners, exclude the middle bar for now
  view->push_state();
  view->clip_to_rect(rect);
  view->clip_to_inverse_rect(bar_rect);

  if (!flags.has(look::ControlState::blend_frame)) {
    view->set_high_color(base);
    view->fill_rect(rect);
  }

  // figure out the tints to be used
  float edge_light_tint = 0.0F;
  float edge_shadow_tint = 0.0F;
  float frame_light_tint = 0.0F;
  float frame_shadow_tint = 0.0F;
  float fill_light_tint = 0.0F;
  float fill_shadow_tint = 0.0F;
  std::uint8_t edge_light_alpha = 0;
  std::uint8_t edge_shadow_alpha = 0;
  std::uint8_t frame_light_alpha = 0;
  std::uint8_t frame_shadow_alpha = 0;

  if (flags.has(look::ControlState::disabled)) {
    edge_light_tint = 1.0F;
    edge_shadow_tint = 1.0F;
    frame_light_tint = 1.05F;
    frame_shadow_tint = 1.05F;
    fill_light_tint = 0.8F;
    fill_shadow_tint = 0.8F;
    edge_light_alpha = 12;
    edge_shadow_alpha = 12;
    frame_light_alpha = 40;
    frame_shadow_alpha = 45;

    fill_color.red =
        static_cast<std::uint8_t>((static_cast<float>(fill_color.red) * 0.4F) +
                                  (static_cast<float>(base.red) * 0.6F));
    fill_color.green = static_cast<std::uint8_t>(
        (static_cast<float>(fill_color.green) * 0.4F) +
        (static_cast<float>(base.green) * 0.6F));
    fill_color.blue =
        static_cast<std::uint8_t>((static_cast<float>(fill_color.blue) * 0.4F) +
                                  (static_cast<float>(base.blue) * 0.6F));
  } else {
    edge_light_tint = 1.1F;
    edge_shadow_tint = 1.1F;
    if (base.is_dark()) {
      frame_light_tint = 0.8F;
      frame_shadow_tint = 0.8F;
    } else {
      frame_light_tint = 1.2F;
      frame_shadow_tint = 1.2F;
    }
    fill_light_tint = 0.85F;
    fill_shadow_tint = 0.9F;
    edge_light_alpha = 15;
    edge_shadow_alpha = 15;
    frame_light_alpha = 102;
    frame_shadow_alpha = 117;
  }

  RgbColor edge_light_color{};
  RgbColor edge_shadow_color{};
  RgbColor frame_light_color{};
  RgbColor frame_shadow_color{};
  const RgbColor fill_light_color = tint_color(fill_color, fill_light_tint);
  const RgbColor fill_shadow_color = tint_color(fill_color, fill_shadow_tint);

  const DrawingMode old_mode = view->drawing_mode();

  if (flags.has(look::ControlState::blend_frame)) {
    edge_light_color = RgbColor{
        .red = 255, .green = 255, .blue = 255, .alpha = edge_light_alpha};
    edge_shadow_color =
        RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = edge_shadow_alpha};
    frame_light_color =
        RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = frame_light_alpha};
    frame_shadow_color =
        RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = frame_shadow_alpha};

    view->set_drawing_mode(DrawingMode::alpha);
  } else {
    edge_light_color = tint_color(base, edge_light_tint);
    edge_shadow_color = tint_color(base, edge_shadow_tint);
    frame_light_color = tint_color(fill_color, frame_light_tint);
    frame_shadow_color = tint_color(fill_color, frame_shadow_tint);
  }

  if (orientation == layout::Orientation::horizontal) {
    draw_round_bar_corner(
        view, left_corner, update_rect, edge_light_color, edge_shadow_color,
        frame_light_color, frame_shadow_color, fill_light_color,
        fill_shadow_color, 1.0F, 1.0F, 0.0F, -1.0F, orientation);

    draw_round_bar_corner(
        view, right_corner, update_rect, edge_light_color, edge_shadow_color,
        frame_light_color, frame_shadow_color, fill_light_color,
        fill_shadow_color, 0.0F, 1.0F, -1.0F, -1.0F, orientation);
  } else {
    draw_round_bar_corner(
        view, left_corner, update_rect, edge_light_color, edge_shadow_color,
        frame_light_color, frame_shadow_color, fill_light_color,
        fill_shadow_color, 1.0F, 1.0F, -1.0F, 0.0F, orientation);

    draw_round_bar_corner(
        view, right_corner, update_rect, edge_light_color, edge_shadow_color,
        frame_light_color, frame_shadow_color, fill_light_color,
        fill_shadow_color, 1.0F, 0.0F, -1.0F, -1.0F, orientation);
  }

  view->pop_state();

  view->begin_line_array(4);
  if (orientation == layout::Orientation::horizontal) {
    view->add_line(bar_rect.left_top(), bar_rect.right_top(),
                   edge_shadow_color);
    view->add_line(bar_rect.left_bottom(), bar_rect.right_bottom(),
                   edge_light_color);
    bar_rect.inset_by(0, 1);
    view->add_line(bar_rect.left_top(), bar_rect.right_top(),
                   frame_shadow_color);
    view->add_line(bar_rect.left_bottom(), bar_rect.right_bottom(),
                   frame_light_color);
    bar_rect.inset_by(0, 1);
  } else {
    view->add_line(bar_rect.left_top(), bar_rect.left_bottom(),
                   edge_shadow_color);
    view->add_line(bar_rect.right_top(), bar_rect.right_bottom(),
                   edge_light_color);
    bar_rect.inset_by(1, 0);
    view->add_line(bar_rect.left_top(), bar_rect.left_bottom(),
                   frame_shadow_color);
    view->add_line(bar_rect.right_top(), bar_rect.right_bottom(),
                   frame_light_color);
    bar_rect.inset_by(1, 0);
  }
  view->end_line_array();

  view->set_drawing_mode(old_mode);

  fill_gradient(view, bar_rect, fill_color, fill_shadow_tint, fill_light_tint,
                orientation);
}

void FlatControlLook::draw_slider_thumb(CompatView* view, Rect& rect,
                                        const Rect& update_rect,
                                        const RgbColor& base,
                                        look::ControlStateFlags flags,
                                        layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  const RgbColor thumb_color =
      tint_color(ui_color(look::ColorRole::scroll_bar_thumb), 1.0F);

  // figure out frame color
  RgbColor frame_light_color{};
  RgbColor frame_shadow_color{};
  RgbColor shadow_color{};

  if (base.is_light()) {
    shadow_color = tint_color(ui_color(look::ColorRole::control_text), 0.5F);
  } else {
    shadow_color = tint_color(ui_color(look::ColorRole::control_text), 1.55F);
  }

  if (flags.has(look::ControlState::focused)) {
    // focused
    frame_light_color = ui_color(look::ColorRole::keyboard_navigation);
    frame_shadow_color = frame_light_color;
  } else {
    // figure out the tints to be used
    float frame_light_tint = 0.0F;
    float frame_shadow_tint = 0.0F;

    if (flags.has(look::ControlState::disabled)) {
      frame_light_tint = 1.30F;
      frame_shadow_tint = 1.35F;
      shadow_color.alpha = 30;
    } else {
      frame_light_tint = 1.6F;
      frame_shadow_tint = 1.65F;
    }

    frame_light_color = tint_color(base, frame_light_tint);
    frame_shadow_color = tint_color(base, frame_shadow_tint);
  }

  rect.right--;
  rect.bottom--;

  draw_frame(view, rect, shadow_color, shadow_color, shadow_color,
             shadow_color);

  flags &= ~look::ControlStateFlags(look::ControlState::activated);
  flags &= ~look::ControlStateFlags(look::ControlState::flat);
  draw_scroll_bar_background(view, rect, update_rect, base, flags, orientation);

  // thumb edge
  if (orientation == layout::Orientation::horizontal) {
    rect.inset_by(0, std::floor(rect.height() / 4));
    rect.left = std::floor((rect.left + rect.right) / 2);
    rect.right = rect.left;
    shadow_color = tint_color(thumb_color, 1.5F);
    view->set_high_color(shadow_color);
    view->stroke_line(rect.left_top(), rect.left_bottom());
    const RgbColor light_color = tint_color(thumb_color, 1.0F);
    view->set_high_color(light_color);
    view->stroke_line(rect.right_top(), rect.right_bottom());
  } else {
    rect.inset_by(std::floor(rect.width() / 4), 0);
    rect.top = std::floor((rect.top + rect.bottom) / 2);
    rect.bottom = rect.top + 1;
    shadow_color = tint_color(thumb_color, 1.5F);
    view->set_high_color(shadow_color);
    view->stroke_line(rect.left_top(), rect.right_top());
    const RgbColor light_color = tint_color(thumb_color, 1.0F);
    view->set_high_color(light_color);
    view->stroke_line(rect.left_bottom(), rect.right_bottom());
  }

  view->set_drawing_mode(DrawingMode::copy);
}

}  // namespace ngui::compat
