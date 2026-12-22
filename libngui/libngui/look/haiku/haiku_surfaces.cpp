/*
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>
 * Copyright 2012-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/HaikuControlLook.cpp (commit
 * b1d497bb69), see haiku_surfaces.hpp.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/look/haiku/private/haiku_surfaces.hpp>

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

#include <cstdint>

namespace ngui::look::details {

namespace {

gfx::Color light_frame_color(const gfx::Color& base, ControlStateFlags flags) {
  const bool is_default = flags.has(ControlState::default_button);
  if (flags.has(ControlState::disabled)) {
    // a disabled frame is not blended (blend_frame is ignored, as in Haiku)
    const gfx::Color color = tint_color(base, 1.145F);
    return is_default ? tint_color(color, 1.14F) : color;
  }
  const gfx::Color color = flags.has(ControlState::blend_frame)
                               ? gfx::Color::from_rgba8(0, 0, 0, 75)
                               : tint_color(base, 1.35F);
  return is_default ? tint_color(color, 1.35F) : color;
}

gfx::Color shadow_frame_color(const gfx::Color& base, ControlStateFlags flags) {
  const bool is_default = flags.has(ControlState::default_button);
  if (flags.has(ControlState::disabled)) {
    return is_default ? tint_color(tint_color(base, 1.145F), 1.12F)
                      : tint_color(base, 1.26F);
  }
  if (flags.has(ControlState::blend_frame)) {
    return gfx::Color::from_rgba8(
        0, 0, 0, is_default ? std::uint8_t{75} : std::uint8_t{95});
  }
  return is_default ? tint_color(tint_color(base, 1.33F), 1.5F)
                    : tint_color(base, 1.485F);
}

}  // namespace

LitColors frame_colors(const DrawContext& context, const gfx::Color& base,
                       ControlStateFlags flags) {
  if (flags.has(ControlState::focused)) {
    const gfx::Color focus =
        role_color(context, ColorRole::keyboard_navigation);
    return {.left_top = focus, .right_bottom = focus};
  }
  const gfx::Color light = light_frame_color(base, flags);
  const gfx::Color shadow = shadow_frame_color(base, flags);
  if (flags.has(ControlState::activated)) {
    return {.left_top = shadow, .right_bottom = light};
  }
  return {.left_top = light, .right_bottom = shadow};
}

LitColors bevel_colors(const gfx::Color& base, ControlStateFlags flags) {
  if (flags.has(ControlState::activated)) {
    const gfx::Color dark = tint_color(base, 1.17F);
    return {.left_top = dark, .right_bottom = dark};
  }
  if (flags.has(ControlState::disabled)) {
    return {.left_top = tint_color(base, lighten1_tint),
            .right_bottom = to_8_bits(base)};
  }
  return {.left_top = tint_color(base, 0.2F),
          .right_bottom = tint_color(base, 1.105F)};
}

PixelGradient haiku_button_gradient(const gfx::Rect& rect,
                                    const gfx::Color& base,
                                    ControlStateFlags flags,
                                    layout::Orientation orientation) {
  if (flags.has(ControlState::activated)) {
    const GlossTints tints = in_state({.first = 1.135F,
                                       .before_middle = no_tint,
                                       .after_middle = no_tint,
                                       .last = 1.105F},
                                      flags);
    return tinted_gradient(rect, base, tints.first, tints.last, orientation);
  }
  return glossy_gradient(rect, base,
                         in_state({.first = 0.6F,
                                   .before_middle = 0.75F,
                                   .after_middle = 0.9F,
                                   .last = 1.01F},
                                  flags),
                         orientation);
}

void fill_haiku_menu_field(DrawContext& context, gfx::Rect& rect,
                           const gfx::Radii& radii, const gfx::Color& base,
                           ControlStateFlags flags, BorderFlags borders) {
  const bool is_disabled = flags.has(ControlState::disabled);
  const gfx::Color surface = menu_field_base(base, flags, borders);
  const gfx::Color dark = tint_color(surface, is_disabled ? 1.01F : 1.03F);
  fill_menu_field(
      context.canvas, rect, radii,
      {.outline = frame_colors(context, base, flags),
       .bevel = {.left = tint_color(surface, is_disabled ? 0.8F : 0.5F),
                 .top = tint_color(surface, is_disabled ? 0.7F : 0.3F),
                 .right = dark,
                 .bottom = dark},
       .corners = tint_color(surface, is_disabled ? 0.8F : 0.85F)},
      haiku_button_gradient(rect, surface, flags,
                            layout::Orientation::horizontal),
      borders);
}

}  // namespace ngui::look::details
