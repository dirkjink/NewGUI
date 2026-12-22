/*
 * Copyright 2021-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku:
 * src/add-ons/control_look/FlatControlLook/FlatControlLook.cpp (commit
 * b1d497bb69), the part of FlatControlLook that draws the sliders.
 *
 * The rest of the class is in flat_control_look.cpp, whose header lists the
 * changes to the original.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 *      Nahuel Tello, ntello@unarix.com.ar
 */

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/flat/private/flat_control_look.hpp>
#include <libngui/look/haiku/private/haiku_parts.hpp>
#include <libngui/look/haiku/private/haiku_shapes.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/look/private/pixel_drawing.hpp>
#include <libngui/look/private/shared_parts.hpp>

#include <cmath>
#include <cstdint>

namespace ngui::look::details {

gfx::Color FlatControlLook::slider_bar_color(const Palette& palette,
                                             const gfx::Color& base) const {
  return tint_color(palette.get(ColorRole::panel_background),
                    perceived_brightness(base) > 127 ? 1.05F : 0.95F);
}

void FlatControlLook::draw_slider_bar(DrawContext& context, gfx::Rect rect,
                                      const gfx::Color& base,
                                      gfx::Color fill_color,
                                      ControlStateFlags flags,
                                      layout::Orientation orientation) const {
  const bool is_disabled = flags.has(ControlState::disabled);
  const float edge = is_disabled ? no_tint : 1.1F;
  float frame = 1.05F;
  if (!is_disabled) {
    frame = perceived_brightness(base) > 127 ? 1.2F : 0.8F;
  }
  draw_round_slider_bar(
      context.canvas, rect, base, fill_color,
      {.blended_frame =
           {.left_top = gfx::Color::from_rgba8(
                0, 0, 0, is_disabled ? std::uint8_t{45} : std::uint8_t{117}),
            .right_bottom = gfx::Color::from_rgba8(
                0, 0, 0, is_disabled ? std::uint8_t{40} : std::uint8_t{102})},
       .edge_light = edge,
       .edge_shadow = edge,
       .frame_light = frame,
       .frame_shadow = frame,
       .fill_light = is_disabled ? 0.8F : 0.85F,
       .fill_shadow = is_disabled ? 0.8F : 0.9F},
      flags, orientation);
}

void FlatControlLook::draw_slider_thumb(DrawContext& context, gfx::Rect& rect,
                                        const gfx::Color& base,
                                        ControlStateFlags flags,
                                        layout::Orientation orientation) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  gfx::Color frame =
      tint_color(context.palette.get(ColorRole::control_text),
                 perceived_brightness(base) > 127 ? 0.5F : 1.55F);
  if (flags.has(ControlState::disabled) && !flags.has(ControlState::focused)) {
    frame.a = 30 / 255.0F;
  }

  rect.x1--;
  rect.y1--;
  draw_frame(canvas, rect, frame, all_borders);
  draw_scroll_bar_background(context, rect, base, flags, orientation);

  // a line in the middle; in a vertical slider with a shadow above it
  const gfx::Color thumb = role_color(context, ColorRole::scroll_bar_thumb);
  const gfx::Color shadow = tint_color(thumb, 1.5F);
  if (orientation == layout::Orientation::horizontal) {
    rect.inset_by(0, std::floor((rect.height() - 1) / 4));
    rect.x0 = std::floor((rect.x0 + (rect.x1 - 1)) / 2);
    rect.x1 = rect.x0 + 1;
    const auto [left, top, right, bottom] = edge_pixels(rect);
    stroke_line(canvas, {left, top}, {left, bottom}, shadow);
    stroke_line(canvas, {right, top}, {right, bottom}, thumb);
  } else {
    rect.inset_by(std::floor((rect.width() - 1) / 4), 0);
    rect.y0 = std::floor((rect.y0 + (rect.y1 - 1)) / 2);
    rect.y1 = rect.y0 + 2;
    const auto [left, top, right, bottom] = edge_pixels(rect);
    stroke_line(canvas, {left, top}, {right, top}, shadow);
    stroke_line(canvas, {left, bottom}, {right, bottom}, thumb);
  }
}

}  // namespace ngui::look::details
