/*
 * Copyright 2021-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku:
 * src/add-ons/control_look/FlatControlLook/FlatControlLook.cpp (commit
 * b1d497bb69), Haiku's flat control look.
 *
 * Changes to the original:
 * - It draws on the canvas: rectangles are half-open, lines name their first
 *   and last pixel.
 * - It is built into the toolkit, not an add-on: no instantiate_control_look().
 * - No parent view: a flat button takes its base color instead of the
 *   parent's low color, as in HaikuControlLook.
 * - ui_color() without a view reads the Palette of the DrawContext.
 * - DrawSliderBar() fills each side of the thumb with its own color, as
 *   HaikuControlLook does; Haiku's flat look swaps them.
 * - Overloads that only pass on to others are those of HaikuControlLook.
 * - What the look Haiku draws alike is in haiku_shapes.hpp and haiku_parts.hpp.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 *      Nahuel Tello, ntello@unarix.com.ar
 */

#include <libngui/look/flat/private/flat_control_look.hpp>

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/flat/private/flat_decorator.hpp>
#include <libngui/look/flat/private/flat_surfaces.hpp>
#include <libngui/look/haiku/private/haiku_shapes.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/look/private/decorator.hpp>
#include <libngui/look/private/shared_parts.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/text/text_system.hpp>

#include <memory>

namespace ngui::look::details {

LookInfo FlatControlLook::info() const {
  return {.id = "flat",
          .display_name = "Flat",
          .version = 1,
          .required = ConformanceLevel::c2,
          .extended_caps = {}};
}

std::unique_ptr<WindowDecorator> FlatControlLook::create_window_decorator(
    const text::TextSystem& text) const {
  return make_decorator<FlatDecorator>(text);
}

void FlatControlLook::draw_border(DrawContext& context, gfx::Rect& rect,
                                  const gfx::Color& base,
                                  BorderStyle border_style,
                                  ControlStateFlags /* flags*/,
                                  BorderFlags borders) const {
  if (border_style != BorderStyle::none) {
    draw_frame(context.canvas, rect, to_8_bits(base), borders);
  }
}

void FlatControlLook::draw_raised_border(DrawContext& context, gfx::Rect& rect,
                                         const gfx::Color& base,
                                         ControlStateFlags /* flags*/,
                                         BorderFlags borders) const {
  draw_frame(context.canvas, rect, to_8_bits(base), borders);
}

void FlatControlLook::draw_text_control_border(DrawContext& context,
                                               gfx::Rect& rect,
                                               const gfx::Color& base,
                                               ControlStateFlags flags,
                                               BorderFlags borders) const {
  // the frame is that of a button in the color of documents
  gfx::Color document = role_color(context, ColorRole::document_background);
  if (!flags.has(ControlState::disabled)) {
    if (flags.has(ControlState::invalid)) {
      document = tint_color(context.palette.get(ColorRole::failure), 0.5F);
    } else if (flags.has(ControlState::focused)) {
      document =
          tint_color(document, perceived_brightness(base) > 127 ? 1.5F : 0.9F);
    }
  }
  // the background of the control is that behind its frame
  // NOLINTNEXTLINE(readability-suspicious-call-argument)
  draw_flat_frame(context, rect, gfx::Radii::uniform(flat_radius), document,
                  base, flags, borders);
}

void FlatControlLook::draw_group_frame(DrawContext& context, gfx::Rect& rect,
                                       const gfx::Color& base,
                                       BorderFlags borders) const {
  draw_frame(context.canvas, rect,
             tint_color(base, perceived_brightness(base) > 127 ? 1.1F : 0.9F),
             borders);
}

}  // namespace ngui::look::details
