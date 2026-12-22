/*
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>
 * Copyright 2012-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/HaikuControlLook.cpp (commit
 * b1d497bb69), the part of HaikuControlLook that draws the tabs, the
 * frame of a tab view and the splitters.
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
#include <libngui/gfx/private/pixel_line.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/haiku/private/haiku_control_look.hpp>
#include <libngui/look/haiku/private/haiku_parts.hpp>
#include <libngui/look/haiku/private/haiku_shapes.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/look/private/pixel_drawing.hpp>
#include <libngui/look/private/shared_parts.hpp>

#include <cstdint>
#include <utility>

namespace ngui::look::details {

namespace {

TabColors disabled_tab_colors(const gfx::Color& base) {
  const gfx::Color color = to_8_bits(base);
  return {.edge = {.left_top = color, .right_bottom = color},
          .frame = {.left_top = tint_color(base, 1.25F),
                    .right_bottom = tint_color(base, 1.3F)},
          .bevel = {.left_top = tint_color(base, 0.8F),
                    .right_bottom = tint_color(base, 1.07F)},
          .fill = {{.offset = 0, .color = tint_color(base, 0.85F)},
                   {.offset = 1, .color = color}}};
}

TabColors active_tab_colors(const gfx::Color& base) {
  const gfx::Color frame = tint_color(base, 1.3F);
  return {.edge = {.left_top = tint_color(base, 1.03F),
                   .right_bottom = tint_color(base, 0.8F)},
          .frame = {.left_top = frame, .right_bottom = frame},
          .bevel = {.left_top = tint_color(base, 0.6F),
                    .right_bottom = tint_color(base, 1.07F)},
          .fill = {{.offset = 0, .color = tint_color(base, 0.75F)},
                   {.offset = 1, .color = tint_color(base, 1.03F)}}};
}

TabColors inactive_tab_colors(const gfx::Color& base) {
  if (perceived_brightness(base) > 127) {
    const gfx::Color frame = tint_color(base, 1.3F);
    return {.edge = {.left_top = tint_color(base, 1.03F),
                     .right_bottom = tint_color(base, 0.8F)},
            .frame = {.left_top = frame, .right_bottom = frame},
            .bevel = {.left_top = tint_color(base, 1.1F),
                      .right_bottom = tint_color(base, 1.17F)},
            .fill = {{.offset = 0, .color = tint_color(base, 1.12F)},
                     {.offset = 1, .color = tint_color(base, 1.08F)}}};
  }
  return {.edge = {.left_top = tint_color(base, 0.95F),
                   .right_bottom = tint_color(base, 1.2F)},
          .frame = {.left_top = tint_color(base, 1.08F),
                    .right_bottom = tint_color(base, 0.94F)},
          .bevel = {.left_top = tint_color(base, 1.04F),
                    .right_bottom = tint_color(base, 0.92F)},
          .fill = {{.offset = 0, .color = tint_color(base, 0.89F)},
                   {.offset = 1, .color = tint_color(base, 0.85F)}}};
}

// Takes the strip that an active tab stands out by off the \a side of \a rect;
// it is one pixel wider and covers the first of the tab.
gfx::Rect split_off_overhang(gfx::Rect& rect, Border side) {
  constexpr float overhang = 4;
  gfx::Rect strip = rect;
  switch (side) {
    case Border::top:
      rect.y0 += overhang;
      strip.y1 = rect.y0 + 1;
      break;
    case Border::bottom:
      rect.y1 -= overhang;
      strip.y0 = rect.y1 - 1;
      break;
    case Border::left:
      rect.x0 += overhang;
      strip.x1 = rect.x0 + 1;
      break;
    case Border::right:
      rect.x1 -= overhang;
      strip.x0 = rect.x1 - 1;
      break;
  }
  return strip;
}

}  // namespace

void HaikuControlLook::draw_tab_frame(DrawContext& context, gfx::Rect& rect,
                                      const gfx::Color& base,
                                      ControlStateFlags /* flags*/,
                                      BorderFlags /* borders*/,
                                      BorderStyle border_style,
                                      Border side) const {
  if (!has_pixels(rect)) {
    return;
  }

  // an inactive tab behind all tabs; its border is two pixels wide, so a plain
  // one begins a pixel further out
  const bool is_vertical = side == Border::left || side == Border::right;
  const float outset = border_style == BorderStyle::plain ? -1.0F : 0.0F;
  if (is_vertical) {
    rect.inset_by(0, outset);
  } else {
    rect.inset_by(outset, 0);
  }
  BorderFlags borders = all_borders;
  if (border_style == BorderStyle::none) {
    borders = is_vertical ? Border::left | Border::right
                          : Border::top | Border::bottom;
  }
  draw_inactive_tab(context, rect, base, {}, borders, side, 0, -1, 0, 0);
}

void HaikuControlLook::draw_active_tab(
    DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
    ControlStateFlags flags, BorderFlags borders, Border side,
    std::int32_t /* index*/, std::int32_t /* selected*/,
    std::int32_t /* first*/, std::int32_t /* last*/) const {
  if (!has_pixels(rect)) {
    return;
  }

  // Snap the rectangle to pixels to avoid rounding errors.
  rect = gfx::details::pixel_rect(rect);
  draw_round_tab(context.canvas, rect, base,
                 flags.has(ControlState::disabled) ? disabled_tab_colors(base)
                                                   : active_tab_colors(base),
                 4, borders, side);
}

void HaikuControlLook::draw_inactive_tab(
    DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
    ControlStateFlags flags, BorderFlags borders, Border side,
    std::int32_t /* index*/, std::int32_t /* selected*/,
    std::int32_t /* first*/, std::int32_t /* last*/) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  TabColors colors = flags.has(ControlState::disabled)
                         ? disabled_tab_colors(base)
                         : inactive_tab_colors(base);
  const PixelGradient gradient = tab_gradient(rect, std::move(colors.fill));

  // active tabs stand out at the top, but this is an inactive tab
  fill_rect(canvas, split_off_overhang(rect, side), to_8_bits(base));

  draw_frame(canvas, rect, colors.edge, borders);
  draw_frame(canvas, rect, colors.frame, borders);

  // a side between two tabs has no border, but a shadow
  const bool is_vertical = side == Border::left || side == Border::right;
  if (has_pixels(rect)) {
    draw_frame(
        canvas, rect, colors.bevel.right_bottom,
        BorderFlags(is_vertical ? Border::top : Border::left) & ~borders);
  } else if (is_vertical) {
    rect.x0 += borders.has(Border::left) ? 0.0F : 1.0F;
  } else {
    rect.y0 += borders.has(Border::top) ? 0.0F : 1.0F;
  }
  fill_gradient(canvas, rect, gradient);
}

void HaikuControlLook::draw_splitter(DrawContext& context, gfx::Rect& rect,
                                     const gfx::Color& base,
                                     layout::Orientation orientation,
                                     ControlStateFlags flags,
                                     BorderFlags borders) const {
  const gfx::Color background = splitter_background(base, flags);
  draw_dotted_splitter(*this, context, rect, background,
                       sunken_dots(background), orientation, flags, borders);
}

}  // namespace ngui::look::details
