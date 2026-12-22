/*
 * Copyright 2021-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku:
 * src/add-ons/control_look/FlatControlLook/FlatControlLook.cpp (commit
 * b1d497bb69), the part of FlatControlLook that draws the menus, their
 * items, the menu bar and the menu fields.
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
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/flat/private/flat_control_look.hpp>
#include <libngui/look/flat/private/flat_surfaces.hpp>
#include <libngui/look/haiku/private/haiku_parts.hpp>
#include <libngui/look/haiku/private/haiku_shapes.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/look/private/pixel_drawing.hpp>
#include <libngui/look/private/shared_parts.hpp>

namespace ngui::look::details {

void FlatControlLook::draw_menu_bar_background(DrawContext& context,
                                               gfx::Rect& rect,
                                               const gfx::Color& base,
                                               ControlStateFlags flags,
                                               BorderFlags borders) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  if (flags.has_any(ControlState::disabled | ControlState::focused)) {
    const gfx::Color color = role_color(context, ColorRole::window_tab);
    draw_frame(canvas, rect, color, borders & Border::top);
    fill_rect(canvas, rect, color);
  } else {
    const gfx::Color color = to_8_bits(base);
    draw_frame(canvas, rect, color, borders);
    fill_rect(canvas, rect, color);
  }
}

void FlatControlLook::draw_menu_field_frame(DrawContext& context,
                                            gfx::Rect& rect,
                                            const gfx::Color& base,
                                            const gfx::Color& background,
                                            ControlStateFlags flags,
                                            BorderFlags borders) const {
  draw_menu_field_frame(context, rect, flat_radius, base, background, flags,
                        borders);
}

void FlatControlLook::draw_menu_field_frame(DrawContext& context,
                                            gfx::Rect& rect, float radius,
                                            const gfx::Color& base,
                                            const gfx::Color& background,
                                            ControlStateFlags flags,
                                            BorderFlags borders) const {
  draw_flat_frame(context, rect, gfx::Radii::uniform(radius), base, background,
                  flags, borders);
}

void FlatControlLook::draw_menu_field_frame(
    DrawContext& context, gfx::Rect& rect, float left_top_radius,
    float right_top_radius, float left_bottom_radius, float right_bottom_radius,
    const gfx::Color& base, const gfx::Color& background,
    ControlStateFlags flags, BorderFlags borders) const {
  draw_flat_frame(context, rect,
                  {.tl = left_top_radius,
                   .tr = right_top_radius,
                   .br = right_bottom_radius,
                   .bl = left_bottom_radius},
                  base, background, flags, borders);
}

void FlatControlLook::draw_menu_field_background(
    DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
    bool popup_indicator, ControlStateFlags flags) const {
  draw_menu_field_face(context, rect, gfx::Radii::uniform(flat_radius), base,
                       popup_indicator, flags);
}

void FlatControlLook::draw_menu_field_background(DrawContext& context,
                                                 gfx::Rect& rect,
                                                 const gfx::Color& base,
                                                 ControlStateFlags flags,
                                                 BorderFlags borders) const {
  fill_flat_menu_field(context.canvas, rect, gfx::Radii::uniform(flat_radius),
                       base, flags, borders);
}

void FlatControlLook::draw_menu_field_face(DrawContext& context,
                                           gfx::Rect& rect,
                                           const gfx::Radii& radii,
                                           const gfx::Color& base,
                                           bool popup_indicator,
                                           ControlStateFlags flags) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  if (!popup_indicator) {
    fill_flat_menu_field(canvas, rect, radii, base, flags,
                         Border::top | Border::right | Border::bottom);
    return;
  }

  const bool is_dark = perceived_brightness(base) <= 127;
  const gfx::Color indicator = tint_color(base, is_dark ? 0.95F : 1.05F);
  MenuFieldParts parts = split_menu_field(rect, 11);
  fill_flat_menu_field(canvas, parts.field,
                       {.tl = radii.tl, .tr = 0, .br = 0, .bl = radii.bl}, base,
                       flags, Border::left | Border::top | Border::bottom);
  fill_flat_menu_field(canvas, parts.indicator,
                       {.tl = 0, .tr = radii.tr, .br = radii.br, .bl = 0},
                       indicator, flags,
                       Border::top | Border::right | Border::bottom);
  draw_flat_marker(context, parts.indicator);
  draw_menu_field_separator(canvas, parts.indicator, parts.spacing,
                            rect.width(),
                            tint_color(indicator, is_dark ? 0.9F : 1.3F));
  rect = parts.field;
}

void FlatControlLook::draw_menu_background(DrawContext& context,
                                           gfx::Rect& rect,
                                           const gfx::Color& base,
                                           ControlStateFlags /* flags*/,
                                           BorderFlags borders) const {
  if (!has_pixels(rect)) {
    return;
  }

  const gfx::Color background = tint_color(base, 1.05F);
  draw_frame(context.canvas, rect, tint_color(background, 1.1F), borders);
  fill_rect(context.canvas, rect, background);
}

void FlatControlLook::draw_menu_item_background(DrawContext& context,
                                                gfx::Rect& rect,
                                                const gfx::Color& base,
                                                ControlStateFlags flags,
                                                BorderFlags borders) const {
  if (!has_pixels(rect)) {
    return;
  }

  const gfx::Color side = to_8_bits(base);
  const gfx::Color edge =
      tint_color(base, perceived_brightness(base) > 127 ? 1.2F : 0.8F);
  draw_frame(
      context.canvas, rect,
      SideColors{.left = side, .top = edge, .right = side, .bottom = edge},
      borders);

  const bool is_plain =
      flags.has(ControlState::disabled) && !flags.has(ControlState::activated);
  fill_gradient(context.canvas, rect,
                tinted_gradient(rect, base, is_plain ? no_tint : 0.9F,
                                is_plain ? no_tint : 0.95F,
                                layout::Orientation::horizontal));
}

}  // namespace ngui::look::details
