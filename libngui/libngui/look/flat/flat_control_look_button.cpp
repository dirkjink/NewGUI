/*
 * Copyright 2021-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku:
 * src/add-ons/control_look/FlatControlLook/FlatControlLook.cpp (commit
 * b1d497bb69), the part of FlatControlLook that draws the buttons.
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
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/flat/private/flat_control_look.hpp>
#include <libngui/look/flat/private/flat_surfaces.hpp>
#include <libngui/look/haiku/private/haiku_parts.hpp>
#include <libngui/look/haiku/private/haiku_shapes.hpp>
#include <libngui/look/private/pixel_drawing.hpp>

namespace ngui::look::details {

void FlatControlLook::draw_button_frame(DrawContext& context, gfx::Rect& rect,
                                        const gfx::Color& base,
                                        const gfx::Color& background,
                                        ControlStateFlags flags,
                                        BorderFlags borders) const {
  draw_flat_frame(context, rect, gfx::Radii::uniform(flat_radius), base,
                  background, flags, borders);
}

void FlatControlLook::draw_button_frame(DrawContext& context, gfx::Rect& rect,
                                        float /* radius*/,
                                        const gfx::Color& base,
                                        const gfx::Color& background,
                                        ControlStateFlags flags,
                                        BorderFlags borders) const {
  draw_flat_frame(context, rect, gfx::Radii::uniform(flat_radius), base,
                  background, flags, borders);
}

void FlatControlLook::draw_button_frame(
    DrawContext& context, gfx::Rect& rect, float /* left_top_radius*/,
    float /* right_top_radius*/, float /* left_bottom_radius*/,
    float /* right_bottom_radius*/, const gfx::Color& base,
    const gfx::Color& background, ControlStateFlags flags,
    BorderFlags borders) const {
  draw_flat_frame(context, rect, gfx::Radii::uniform(flat_radius), base,
                  background, flags, borders);
}

void FlatControlLook::draw_button_background(
    DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
    ControlStateFlags flags, BorderFlags borders,
    layout::Orientation orientation) const {
  draw_button_face(context, rect, gfx::Radii::uniform(flat_radius), base, false,
                   flags, borders, orientation);
}

void FlatControlLook::draw_button_background(
    DrawContext& context, gfx::Rect& rect, float /* radius*/,
    const gfx::Color& base, ControlStateFlags flags, BorderFlags borders,
    layout::Orientation orientation) const {
  draw_button_face(context, rect, gfx::Radii::uniform(flat_radius), base, false,
                   flags, borders, orientation);
}

void FlatControlLook::draw_button_background(
    DrawContext& context, gfx::Rect& rect, float /* left_top_radius*/,
    float /* right_top_radius*/, float /* left_bottom_radius*/,
    float /* right_bottom_radius*/, const gfx::Color& base,
    ControlStateFlags flags, BorderFlags borders,
    layout::Orientation orientation) const {
  draw_button_face(context, rect, gfx::Radii::uniform(flat_radius), base, false,
                   flags, borders, orientation);
}

void FlatControlLook::draw_button_with_pop_up_background(
    DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
    ControlStateFlags flags, BorderFlags borders,
    layout::Orientation orientation) const {
  draw_button_face(context, rect, gfx::Radii::uniform(flat_radius), base, true,
                   flags, borders, orientation);
}

void FlatControlLook::draw_button_face(
    DrawContext& context, gfx::Rect& rect, const gfx::Radii& radii,
    const gfx::Color& base, bool popup_indicator, ControlStateFlags flags,
    BorderFlags borders, layout::Orientation orientation) const {
  if (!has_pixels(rect)) {
    return;
  }

  const ClipScope clip(context.canvas, rect);
  if (is_drawn_flat(flags)) {
    draw_flat_button(context.canvas, rect, base,
                     popup_indicator ? default_item_spacing(context.text) : 0,
                     flags, borders);
  } else {
    fill_flat_button(context, rect, radii, base, popup_indicator, flags,
                     borders, orientation);
  }
}

}  // namespace ngui::look::details
