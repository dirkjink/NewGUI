/*
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>
 * Copyright 2012-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/HaikuControlLook.cpp (commit
 * b1d497bb69), the part of HaikuControlLook that draws the menus,
 * their items, the menu bar and the menu fields.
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

#include <optional>

namespace ngui::look::details {

void HaikuControlLook::draw_menu_bar_background(DrawContext& context,
                                                gfx::Rect& rect,
                                                const gfx::Color& base,
                                                ControlStateFlags flags,
                                                BorderFlags borders) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  const bool is_activated = flags.has(ControlState::activated);
  if (is_activated) {
    draw_frame(canvas, rect, tint_color(base, 1.4F), borders & Border::top);
  } else {
    const gfx::Color dark = tint_color(base, 1.08F);
    draw_frame_with_corners(canvas, rect,
                            {.left = tint_color(base, 0.7F),
                             .top = tint_color(base, 0.5F),
                             .right = dark,
                             .bottom = dark},
                            tint_color(base, 0.9F), borders);
  }
  fill_gradient(canvas, rect,
                tinted_gradient(rect, base, is_activated ? 1.25F : 0.69F,
                                is_activated ? 1.2F : 1.03F,
                                layout::Orientation::horizontal));
}

void HaikuControlLook::do_draw_menu_field_frame(
    DrawContext& context, gfx::Rect& rect,
    const std::optional<gfx::Radii>& radii, const gfx::Color& base,
    const gfx::Color& background, ControlStateFlags flags,
    BorderFlags borders) const {
  do_draw_button_frame(context, rect, radii, base, background, flags, borders);
}

void HaikuControlLook::do_draw_menu_field_background(
    DrawContext& context, gfx::Rect& rect,
    const std::optional<gfx::Radii>& radii, const gfx::Color& base,
    bool popup_indicator, ControlStateFlags flags) const {
  if (!has_pixels(rect)) {
    return;
  }

  const gfx::Radii corners = radii.value_or(gfx::Radii::uniform(0));
  if (!popup_indicator) {
    fill_haiku_menu_field(context, rect, corners, base, flags, all_borders);
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  MenuFieldParts parts =
      split_menu_field(rect, default_item_spacing(context.text));
  fill_haiku_menu_field(context, parts.field,
                        {.tl = corners.tl, .tr = 0, .br = 0, .bl = corners.bl},
                        base, flags,
                        Border::left | Border::top | Border::bottom);
  fill_haiku_menu_field(context, parts.indicator,
                        {.tl = 0, .tr = corners.tr, .br = corners.br, .bl = 0},
                        base, flags,
                        Border::top | Border::right | Border::bottom);
  draw_growing_marker(canvas, parts.indicator, base, flags);
  draw_menu_field_separator(canvas, parts.indicator, parts.spacing,
                            rect.width(),
                            bevel_colors(base, flags).right_bottom);
  rect = parts.field;
}

void HaikuControlLook::do_draw_plain_menu_field_background(
    DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
    ControlStateFlags flags, BorderFlags borders) const {
  fill_haiku_menu_field(context, rect, gfx::Radii::uniform(0), base, flags,
                        borders);
}

void HaikuControlLook::draw_menu_background(DrawContext& context,
                                            gfx::Rect& rect,
                                            const gfx::Color& base,
                                            ControlStateFlags flags,
                                            BorderFlags borders) const {
  if (!has_pixels(rect)) {
    return;
  }

  const bool is_disabled = flags.has(ControlState::disabled);
  draw_frame(
      context.canvas, rect,
      LitColors{.left_top = tint_color(base, is_disabled ? 0.8F : 0.6F),
                .right_bottom = tint_color(base, is_disabled ? 1.07F : 1.12F)},
      borders);
  fill_rect(context.canvas, rect, to_8_bits(base));
}

void HaikuControlLook::draw_menu_item_background(DrawContext& context,
                                                 gfx::Rect& rect,
                                                 const gfx::Color& base,
                                                 ControlStateFlags flags,
                                                 BorderFlags borders) const {
  if (!has_pixels(rect)) {
    return;
  }

  float light_tint = 0.6F;
  float dark_tint = 1.12F;
  if (flags.has(ControlState::activated)) {
    light_tint = 0.9F;
    dark_tint = 1.05F;
  } else if (flags.has(ControlState::disabled)) {
    light_tint = 0.8F;
    dark_tint = 1.07F;
  }
  const LitColors colors{.left_top = tint_color(base, light_tint),
                         .right_bottom = tint_color(base, dark_tint)};
  draw_frame(context.canvas, rect, colors, borders);
  // the surface runs the other way round, dark at the top
  fill_gradient(context.canvas, rect,
                gradient_across(rect, colors.right_bottom, colors.left_top,
                                layout::Orientation::horizontal));
}

}  // namespace ngui::look::details
