/*
 * Copyright 2021-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku:
 * src/add-ons/control_look/FlatControlLook/FlatControlLook.cpp (commit
 * b1d497bb69), the part of FlatControlLook that draws the scroll bars and
 * the frame of a scroll view.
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

void FlatControlLook::draw_scroll_bar_border(
    DrawContext& context, gfx::Rect rect, const gfx::Color& base,
    ControlStateFlags flags, layout::Orientation orientation) const {
  const gfx::Color color = tint_color(base, 1.2F);
  draw_scroll_bar_frame(context.canvas, rect, color, color, flags, orientation);
}

void FlatControlLook::draw_scroll_bar_button(
    DrawContext& context, gfx::Rect rect, const gfx::Color& base,
    const gfx::Color& text, ControlStateFlags flags, ArrowDirection direction,
    layout::Orientation orientation, bool /* down*/) const {
  if (!has_pixels(rect)) {
    return;
  }

  const bool is_disabled = flags.has(ControlState::disabled);
  // an arrow that stands out from a dark base, too
  float tint = is_disabled ? 0.4F : 0.6F;
  if (perceived_brightness(base) <= 127) {
    tint = is_disabled ? 1.5F : 1.3F;
  }

  const ClipScope clip(context.canvas, rect);
  draw_scroll_bar_background(context, rect, base, flags, orientation);
  rect.inset_by(1, 1);
  draw_arrow_shape(context, rect, tint_color(text, tint), direction,
                   flags & ~ControlStateFlags(ControlState::flat), 1);
}

void FlatControlLook::draw_scroll_bar_background(
    DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
    ControlStateFlags /* flags*/, layout::Orientation orientation) const {
  if (!has_pixels(rect)) {
    return;
  }

  const ClipScope clip(context.canvas, rect);
  // the arrows and the thumb come on top
  fill_gradient(context.canvas, rect,
                tinted_gradient(rect, base, 1.08F, 0.95F, orientation));
}

void FlatControlLook::draw_scroll_bar_thumb(DrawContext& context,
                                            gfx::Rect& rect,
                                            const gfx::Color& /* base*/,
                                            ControlStateFlags flags,
                                            layout::Orientation orientation,
                                            KnobStyle /* knob_style*/) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  const ClipScope clip(canvas, rect);

  const gfx::Color panel = role_color(context, ColorRole::panel_background);
  draw_scroll_bar_background(context, rect, panel, flags, orientation);
  if (flags.has(ControlState::disabled)) {
    return;
  }

  if (orientation == layout::Orientation::horizontal) {
    rect.inset_by(0, 2);
  } else {
    rect.inset_by(2, 0);
  }
  fill_rect(canvas, rect, panel);
  const gfx::Color thumb =
      tint_color(context.palette.get(ColorRole::scroll_bar_thumb), 1.09F);
  fill_flat_button(context, rect, gfx::Radii::uniform(flat_radius + 1), thumb,
                   false, flags, all_borders, orientation);
  // lines, whatever knob style is asked for, as in Haiku
  draw_knob_lines(canvas, rect, tint_color(thumb, 0.4F),
                  tint_color(thumb, 1.6F), orientation);
}

void FlatControlLook::draw_scroll_view_frame(
    DrawContext& context, gfx::Rect& rect, gfx::Rect vertical_scroll_bar_frame,
    gfx::Rect horizontal_scroll_bar_frame, const gfx::Color& base,
    BorderStyle border_style, ControlStateFlags /* flags*/,
    BorderFlags borders) const {
  const gfx::Color groove = to_8_bits(base);
  const gfx::Color frame = tint_color(base, 1.2F);
  draw_frames_of_scroll_view(
      context.canvas, rect, vertical_scroll_bar_frame,
      horizontal_scroll_bar_frame,
      {.base = base,
       .groove = {.left_top = groove, .right_bottom = groove},
       .view_frame = frame,
       .bar_frame = frame},
      border_style, borders);
}

}  // namespace ngui::look::details
