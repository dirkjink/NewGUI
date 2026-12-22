/*
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>
 * Copyright 2012-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/HaikuControlLook.cpp (commit
 * b1d497bb69), the part of HaikuControlLook that draws the buttons:
 * their frames and backgrounds, and the background with a pop-up indicator.
 *
 * The rest of the class is in haiku_control_look.cpp, whose header lists the
 * changes to the original.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/haiku/private/haiku_control_look.hpp>
#include <libngui/look/haiku/private/haiku_parts.hpp>
#include <libngui/look/haiku/private/haiku_shapes.hpp>
#include <libngui/look/haiku/private/haiku_surfaces.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/look/private/pixel_drawing.hpp>
#include <libngui/look/private/shared_parts.hpp>

namespace ngui::look::details {

void HaikuControlLook::draw_button_frame(DrawContext& context, gfx::Rect& rect,
                                         const gfx::Color& base,
                                         const gfx::Color& background,
                                         ControlStateFlags flags,
                                         BorderFlags borders) const {
  draw_button_frame(context, rect, 0, 0, 0, 0, base, background, flags,
                    borders);
}

void HaikuControlLook::draw_button_frame(DrawContext& context, gfx::Rect& rect,
                                         float radius, const gfx::Color& base,
                                         const gfx::Color& background,
                                         ControlStateFlags flags,
                                         BorderFlags borders) const {
  draw_button_frame(context, rect, radius, radius, radius, radius, base,
                    background, flags, borders);
}

void HaikuControlLook::draw_button_frame(
    DrawContext& context, gfx::Rect& rect, float left_top_radius,
    float right_top_radius, float left_bottom_radius, float right_bottom_radius,
    const gfx::Color& base, const gfx::Color& background,
    ControlStateFlags flags, BorderFlags borders) const {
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

  // what the frame lies on: the background or the ring of a default button
  gfx::Color around = behind;
  if (flags.has(ControlState::default_button)) {
    around = role_color(context, ColorRole::control_border);
    if (flags.has(ControlState::disabled)) {
      // the ring is the color to dim, the background what it fades into
      // NOLINTNEXTLINE(readability-suspicious-call-argument)
      around = disable_color(around, behind);
    }
    // a 1-pixel border of the background comes through
    rect.inset_by(1, 1);
    stroke_round_rect(canvas, rect, left_top_radius, around);
    rect.inset_by(1, 1);
    stroke_round_rect(canvas, rect, left_top_radius, around);
    rect.inset_by(1, 1);
  }
  gfx::Color corner_background = around;
  if (flags.has(ControlState::blend_frame) &&
      !flags.has(ControlState::default_button)) {
    // transparent, for a button on the desktop
    corner_background.a = 0;
  }

  const LitColors edge = edge_colors(around, flags);
  const LitColors frame = frame_colors(context, base, flags);
  const gfx::Radii radii{.tl = left_top_radius,
                         .tr = right_top_radius,
                         .br = right_bottom_radius,
                         .bl = left_bottom_radius};
  for (const RoundCorner& corner : round_corners(rect, radii, borders, 0)) {
    draw_corner_frame(canvas, corner, corner_background, edge, frame);
    canvas.clip_out_rect(corner.box);
  }
  draw_frame(canvas, rect, edge, borders);
  draw_frame(canvas, rect, frame, borders);
}

void HaikuControlLook::draw_button_background(
    DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
    ControlStateFlags flags, BorderFlags borders,
    layout::Orientation orientation) const {
  draw_button_face(context, rect, gfx::Radii::uniform(0), base, false, flags,
                   borders, orientation);
}

void HaikuControlLook::draw_button_background(
    DrawContext& context, gfx::Rect& rect, float radius, const gfx::Color& base,
    ControlStateFlags flags, BorderFlags borders,
    layout::Orientation orientation) const {
  draw_button_face(context, rect, gfx::Radii::uniform(radius), base, false,
                   flags, borders, orientation);
}

void HaikuControlLook::draw_button_background(
    DrawContext& context, gfx::Rect& rect, float left_top_radius,
    float right_top_radius, float left_bottom_radius, float right_bottom_radius,
    const gfx::Color& base, ControlStateFlags flags, BorderFlags borders,
    layout::Orientation orientation) const {
  draw_button_face(context, rect,
                   {.tl = left_top_radius,
                    .tr = right_top_radius,
                    .br = right_bottom_radius,
                    .bl = left_bottom_radius},
                   base, false, flags, borders, orientation);
}

void HaikuControlLook::draw_button_with_pop_up_background(
    DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
    ControlStateFlags flags, BorderFlags borders,
    layout::Orientation orientation) const {
  draw_button_face(context, rect, gfx::Radii::uniform(0), base, true, flags,
                   borders, orientation);
}

void HaikuControlLook::draw_button_with_pop_up_background(
    DrawContext& context, gfx::Rect& rect, float radius, const gfx::Color& base,
    ControlStateFlags flags, BorderFlags borders,
    layout::Orientation orientation) const {
  draw_button_face(context, rect, gfx::Radii::uniform(radius), base, true,
                   flags, borders, orientation);
}

void HaikuControlLook::draw_button_with_pop_up_background(
    DrawContext& context, gfx::Rect& rect, float left_top_radius,
    float right_top_radius, float left_bottom_radius, float right_bottom_radius,
    const gfx::Color& base, ControlStateFlags flags, BorderFlags borders,
    layout::Orientation orientation) const {
  draw_button_face(context, rect,
                   {.tl = left_top_radius,
                    .tr = right_top_radius,
                    .br = right_bottom_radius,
                    .bl = left_bottom_radius},
                   base, true, flags, borders, orientation);
}

void HaikuControlLook::draw_button_face(
    DrawContext& context, gfx::Rect& rect, const gfx::Radii& radii,
    const gfx::Color& base, bool popup_indicator, ControlStateFlags flags,
    BorderFlags borders, layout::Orientation orientation) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  const ClipScope clip(canvas, rect);
  const float indicator_width =
      popup_indicator ? default_item_spacing(context.text) : 0;
  if (is_drawn_flat(flags)) {
    draw_flat_button(canvas, rect, base, indicator_width, flags, borders);
    return;
  }

  const bool is_activated = flags.has(ControlState::activated);
  const LitColors bevel = bevel_colors(base, flags);
  const PixelGradient gradient =
      haiku_button_gradient(rect, base, flags, orientation);

  fill_button_corners(canvas, rect, radii, bevel, gradient, borders);
  if (is_activated) {
    draw_pressed_bevel(canvas, rect, bevel, borders);
  } else {
    draw_frame_with_corners(
        canvas, rect,
        {.left = bevel.left_top,
         .top = bevel.left_top,
         .right = bevel.right_bottom,
         .bottom = bevel.right_bottom},
        tint_color(base, flags.has(ControlState::disabled) ? 0.84F : 0.7F),
        borders);
  }

  if (popup_indicator) {
    gfx::Rect indicator = split_off_indicator(rect, indicator_width);
    // Even when depressed the indicator and its separator cover the area up to
    // the top.
    indicator.y0 -= is_activated ? 1.0F : 0.0F;
    const LitColors separator = edge_colors(
        is_activated ? tint_color(base, darken1_tint) : base, flags);
    draw_indicator_separator(canvas, indicator, separator.right_bottom,
                             separator.left_top);
    fill_haiku_menu_field(context, indicator, gfx::Radii::uniform(0), base,
                          flags, {});
    indicator.y0 += is_activated ? 1.0F : 0.0F;
    draw_growing_marker(canvas, indicator, base, flags);
  }

  fill_gradient(canvas, rect, gradient);
}

}  // namespace ngui::look::details
