/*
 * Copyright 2021-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku:
 * src/add-ons/control_look/FlatControlLook/FlatControlLook.cpp (commit
 * b1d497bb69), the part of FlatControlLook that draws the tabs and the
 * splitters.
 *
 * The rest of the class is in flat_control_look.cpp, whose header lists the
 * changes to the original.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 *      Nahuel Tello, ntello@unarix.com.ar
 */

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/private/pixel_line.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/flat/private/flat_control_look.hpp>
#include <libngui/look/flat/private/flat_surfaces.hpp>
#include <libngui/look/haiku/private/haiku_parts.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/look/private/pixel_drawing.hpp>
#include <libngui/look/private/shared_parts.hpp>

#include <cstdint>

namespace ngui::look::details {

namespace {

TabColors tab_colors(const gfx::Color& base, ControlStateFlags flags) {
  const gfx::Color color = to_8_bits(base);
  if (flags.has(ControlState::disabled)) {
    return {
        .edge = {.left_top = color, .right_bottom = color},
        .frame = {.left_top = color, .right_bottom = tint_color(base, 1.3F)},
        .bevel = {.left_top = tint_color(base, 0.8F),
                  .right_bottom = tint_color(base, 1.07F)},
        .fill = {{.offset = 0, .color = tint_color(base, 0.85F)},
                 {.offset = 1, .color = color}}};
  }
  const gfx::Color frame =
      tint_color(base, perceived_brightness(base) > 127 ? 1.3F : 0.8F);
  return {
      .edge = {.left_top = tint_color(base, 1.03F),
               .right_bottom = tint_color(base, 0.95F)},
      .frame = {.left_top = frame, .right_bottom = frame},
      .bevel = {.left_top = color, .right_bottom = color},
      .fill = {{.offset = 0, .color = tint_color(base, 0.95F)},
               {.offset = gfx::haiku_gradient_offset(155), .color = color}}};
}

}  // namespace

void FlatControlLook::draw_active_tab(
    DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
    ControlStateFlags flags, BorderFlags borders, Border side,
    std::int32_t /* index*/, std::int32_t /* selected*/,
    std::int32_t /* first*/, std::int32_t /* last*/) const {
  if (!has_pixels(rect)) {
    return;
  }

  // Snap the rectangle to pixels to avoid rounding errors.
  rect = gfx::details::pixel_rect(rect);
  draw_round_tab(context.canvas, rect, base, tab_colors(base, flags),
                 flat_radius, borders, side);
}

void FlatControlLook::draw_splitter(DrawContext& context, gfx::Rect& rect,
                                    const gfx::Color& base,
                                    layout::Orientation orientation,
                                    ControlStateFlags flags,
                                    BorderFlags borders) const {
  // Haiku calculates colors for the dots but draws them in the low color, which
  // a BSplitView takes from its parent: the panel's. So they do not show, and
  // the middle of a splitter being dragged stays as light as the panel.
  const gfx::Color middle = to_8_bits(base);
  draw_dotted_splitter(
      *this, context, rect, splitter_background(base, flags),
      {.background = middle, .shadow = middle, .light = middle}, orientation,
      flags, borders);
}

}  // namespace ngui::look::details
