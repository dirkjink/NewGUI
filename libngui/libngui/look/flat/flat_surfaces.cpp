/*
 * Copyright 2021-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku:
 * src/add-ons/control_look/FlatControlLook/FlatControlLook.cpp (commit
 * b1d497bb69), see flat_surfaces.hpp.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 *      Nahuel Tello, ntello@unarix.com.ar
 */

#include <libngui/look/flat/private/flat_surfaces.hpp>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/haiku/private/haiku_parts.hpp>
#include <libngui/look/haiku/private/haiku_shapes.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/look/private/pixel_drawing.hpp>
#include <libngui/look/private/shared_parts.hpp>

namespace ngui::look::details {

namespace {

constexpr float indicator_width = 11;

bool is_dark(const gfx::Color& color) {
  return perceived_brightness(color) <= 127;
}

PixelGradient flat_button_gradient(const gfx::Rect& rect,
                                   const gfx::Color& base,
                                   ControlStateFlags flags,
                                   layout::Orientation orientation) {
  if (flags.has(ControlState::activated)) {
    return tinted_gradient(rect, base, 0.97F, no_tint, orientation);
  }
  if (flags.has(ControlState::disabled)) {
    return tinted_gradient(rect, base, (0.99F + no_tint) / 2,
                           (1.1F + no_tint) / 2, orientation);
  }
  if (flags.has(ControlState::hover)) {
    return tinted_gradient(rect, base, no_tint, no_tint, orientation);
  }
  return tinted_gradient(rect, base, 0.99F, 1.1F, orientation);
}

}  // namespace

void draw_flat_frame(DrawContext& context, gfx::Rect& rect,
                     const gfx::Radii& radii, const gfx::Color& base,
                     const gfx::Color& background, ControlStateFlags flags,
                     BorderFlags borders) {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  const ClipScope clip(canvas, rect);

  const gfx::Color behind = to_8_bits(background);
  if (is_drawn_flat(flags)) {
    draw_frame(canvas, rect, behind, borders);
    draw_frame(canvas, rect, behind, borders);
    return;
  }

  const bool is_default = flags.has(ControlState::default_button);
  gfx::Color corner_background = behind;
  if (is_default) {
    corner_background = tint_color(context.palette.get(ColorRole::window_tab),
                                   is_dark(base) ? 1.4F : 0.8F);
    rect.inset_by(2, 2);
    stroke_round_rect(canvas, rect, radii.tl, corner_background);
    rect.inset_by(1, 1);
  } else if (flags.has(ControlState::blend_frame)) {
    // transparent, for a button on the desktop
    corner_background.a = 0;
  }

  gfx::Color frame = tint_color(context.palette.get(ColorRole::control_text),
                                is_dark(background) ? 1.55F : 0.55F);
  if (flags.has(ControlState::disabled)) {
    frame = tint_color(frame, is_dark(base) ? 1.1F : 0.9F);
  }

  for (const RoundCorner& corner : round_corners(rect, radii, borders, 0)) {
    draw_corner_frame(canvas, corner, corner_background,
                      {.left_top = behind, .right_bottom = behind},
                      {.left_top = frame, .right_bottom = frame});
    canvas.clip_out_rect(corner.box);
  }
  if (!is_default && flags.has(ControlState::focused)) {
    draw_frame(canvas, rect, tint_color(background, 1.15F), all_borders);
  } else {
    draw_frame(canvas, rect, behind, borders);
  }
  draw_frame(canvas, rect, frame, borders);
}

void fill_flat_button(DrawContext& context, gfx::Rect& rect,
                      const gfx::Radii& radii, const gfx::Color& base,
                      bool popup_indicator, ControlStateFlags flags,
                      BorderFlags borders, layout::Orientation orientation) {
  gfx::Canvas& canvas = context.canvas;
  const bool is_activated = flags.has(ControlState::activated);
  const gfx::Color face = to_8_bits(base);
  const LitColors bevel{.left_top = face, .right_bottom = face};
  const PixelGradient gradient =
      flat_button_gradient(rect, base, flags, orientation);

  fill_button_corners(canvas, rect, radii, bevel, gradient, borders);
  if (is_activated) {
    draw_pressed_bevel(canvas, rect, bevel, borders);
  } else {
    draw_frame_with_corners(
        canvas, rect,
        {.left = face, .top = face, .right = face, .bottom = face}, face,
        borders);
  }

  if (popup_indicator) {
    gfx::Rect indicator = split_off_indicator(rect, indicator_width);
    // Even when depressed the indicator and its separator cover the area up to
    // the top.
    indicator.y0 -= is_activated ? 1.0F : 0.0F;
    const gfx::Color separator = tint_color(base, darken1_tint);
    draw_indicator_separator(canvas, indicator, separator, separator);
    fill_flat_menu_field(canvas, indicator, gfx::Radii::uniform(0), base, flags,
                         {});
    indicator.y0 += is_activated ? 1.0F : 0.0F;
    draw_flat_marker(context, indicator);
  }

  fill_gradient(canvas, rect, gradient);
}

void fill_flat_menu_field(gfx::Canvas& canvas, gfx::Rect& rect,
                          const gfx::Radii& radii, const gfx::Color& base,
                          ControlStateFlags flags, BorderFlags borders) {
  const gfx::Color outline = to_8_bits(base);
  const gfx::Color surface = menu_field_base(base, flags, borders);
  fill_menu_field(canvas, rect, radii,
                  {.outline = {.left_top = outline, .right_bottom = outline},
                   .bevel = {.left = surface,
                             .top = surface,
                             .right = surface,
                             .bottom = surface},
                   .corners = surface},
                  flat_button_gradient(rect, surface, flags,
                                       layout::Orientation::horizontal),
                  borders);
}

void draw_flat_marker(DrawContext& context, const gfx::Rect& indicator) {
  draw_pop_up_marker(context.canvas, indicator,
                     {.half_width = 2.5F, .above = 0.5F, .below = 2},
                     role_color(context, ColorRole::menu_item_text));
}

}  // namespace ngui::look::details
