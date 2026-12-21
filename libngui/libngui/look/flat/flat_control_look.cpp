/*
 * Copyright 2021-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/add-ons/control_look/FlatControlLook/
 * FlatControlLook.cpp (commit b1d497bb69), the flat control look derived
 * from HaikuControlLook, line by line over the internal compatibility layer
 * (specification 17, 23.2: M13-Flat). The adapter PortedLook makes an
 * ngui::look::ControlLook of it.
 *
 * Changes to the original, each marked with "NewGUI:" in the code:
 * - It is built into the toolkit, not an add-on: no instantiate_control_look().
 * - No parent view: a flat button takes its base color instead of the
 *   parent's low color, as in HaikuControlLook.
 * - ui_color() without a view reads the Palette given to the constructor.
 * - DrawSliderBar() fills each side of the thumb with its own color, as
 *   HaikuControlLook does; Haiku's flat look swaps them.
 * - Overloads that only pass on to others are HaikuControlLook's (using
 *   declarations in the header), which reach Flat's own through virtual
 *   hooks.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 *      Nahuel Tello, ntello@unarix.com.ar
 */

// The flat control look of Haiku.

#include <libngui/look/flat/private/flat_control_look.hpp>

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/gradient.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/flat/private/flat_control_look_constants.hpp>
#include <libngui/look/haiku/private/haiku_control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>

#include <cmath>

namespace ngui::compat {

FlatControlLook::FlatControlLook(const text::TextSystem& text,
                                 const look::Palette& palette)
    : HaikuControlLook(text, palette) {}

FlatControlLook::~FlatControlLook() = default;

void FlatControlLook::draw_border(CompatView* view, Rect& rect,
                                  const Rect& /* updateRect*/,
                                  const RgbColor& base,
                                  BorderStyle border_style,
                                  look::ControlStateFlags /* flags*/,
                                  look::BorderFlags borders) {
  if (border_style == BorderStyle::none) {
    return;
  }

  const RgbColor scrollbar_frame_color = tint_color(base, 1.0F);

  draw_frame(view, rect, scrollbar_frame_color, scrollbar_frame_color,
             scrollbar_frame_color, scrollbar_frame_color, borders);
}

void FlatControlLook::draw_raised_border(CompatView* view, Rect& rect,
                                         const Rect& /* updateRect*/,
                                         const RgbColor& base,
                                         look::ControlStateFlags /* flags*/,
                                         look::BorderFlags borders) {
  draw_frame(view, rect, base, base, base, base, borders);
}

void FlatControlLook::draw_text_control_border(CompatView* view, Rect& rect,
                                               const Rect& update_rect,
                                               const RgbColor& base,
                                               look::ControlStateFlags flags,
                                               look::BorderFlags borders) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  const RgbColor invalid_color = ui_color(look::ColorRole::failure);
  RgbColor document_background = ui_color(look::ColorRole::document_background);

  if (!flags.has(look::ControlState::disabled) &&
      flags.has(look::ControlState::focused)) {
    if (base.is_dark()) {
      document_background = tint_color(document_background, 0.9F);
    } else {
      document_background = tint_color(document_background, 1.5F);
    }
  }

  if (!flags.has(look::ControlState::disabled) &&
      flags.has(look::ControlState::invalid)) {
    document_background = tint_color(invalid_color, 0.5F);
  }

  if (flags.has(look::ControlState::blend_frame)) {
    const DrawingMode old_mode = view->drawing_mode();
    view->set_drawing_mode(DrawingMode::alpha);

    // The document's background is the base, as in Haiku.
    // NOLINTNEXTLINE(readability-suspicious-call-argument)
    draw_button_frame_with_radii(
        view, rect, update_rect, default_radius, default_radius, default_radius,
        default_radius, document_background, base, 0.0F, 0.0F, flags, borders);

    view->set_drawing_mode(old_mode);
  } else {
    // The document's background is the base, as in Haiku.
    // NOLINTNEXTLINE(readability-suspicious-call-argument)
    draw_button_frame_with_radii(
        view, rect, update_rect, default_radius, default_radius, default_radius,
        default_radius, document_background, base, 0.0F, 0.0F, flags, borders);
  }
}

void FlatControlLook::draw_group_frame(CompatView* view, Rect& rect,
                                       const Rect& /* updateRect*/,
                                       const RgbColor& base,
                                       look::BorderFlags borders) {
  RgbColor frame_color = tint_color(base, 1.1F);

  if (base.is_dark()) {
    frame_color = tint_color(base, 0.9F);
  }

  // Draws only one flat frame:
  draw_frame(view, rect, frame_color, frame_color, frame_color, frame_color,
             borders);
}

RgbColor FlatControlLook::bevel_light_color(
    const RgbColor& base, look::ControlStateFlags /* flags*/) {
  RgbColor bevel_light_color = tint_color(base, 1.0F);
  return bevel_light_color;
}

RgbColor FlatControlLook::bevel_shadow_color(
    const RgbColor& base, look::ControlStateFlags /* flags*/) {
  RgbColor bevel_shadow_color = tint_color(base, 1.0F);
  return bevel_shadow_color;
}

void FlatControlLook::make_gradient(GradientLinear& gradient, const Rect& rect,
                                    const RgbColor& base, float /* topTint*/,
                                    float /* bottomTint*/,
                                    layout::Orientation orientation) {
  gradient.add_color(tint_color(base, 0.97F), 0);
  gradient.add_color(tint_color(base, 1.0F), 255);
  gradient.set_start(rect.left_top());
  if (orientation == layout::Orientation::horizontal) {
    gradient.set_end(rect.left_bottom());
  } else {
    gradient.set_end(rect.right_top());
  }
}

void FlatControlLook::make_glossy_gradient(
    GradientLinear& gradient, const Rect& rect, const RgbColor& base,
    float top_tint, float /* middle1Tint*/, float /* middle2Tint*/,
    float bottom_tint, layout::Orientation orientation) {
  gradient.add_color(tint_color(base, top_tint), 0);
  gradient.add_color(tint_color(base, bottom_tint), 255);
  gradient.set_start(rect.left_top());
  if (orientation == layout::Orientation::horizontal) {
    gradient.set_end(rect.left_bottom());
  } else {
    gradient.set_end(rect.right_top());
  }
}

void FlatControlLook::make_button_gradient(GradientLinear& gradient, Rect& rect,
                                           const RgbColor& base,
                                           look::ControlStateFlags flags,
                                           layout::Orientation orientation) {
  float top_tint = 0.99F;
  float middle_tint1 = 1.0F;
  float middle_tint2 = 1.0F;
  float bottom_tint = 1.1F;

  if (flags.has(look::ControlState::activated)) {
    top_tint = 1.1F;
    bottom_tint = 1.1F;
  }

  if (flags.has(look::ControlState::disabled)) {
    top_tint = (top_tint + look::no_tint) / 2;
    middle_tint1 = (middle_tint1 + look::no_tint) / 2;
    middle_tint2 = (middle_tint2 + look::no_tint) / 2;
    bottom_tint = (bottom_tint + look::no_tint) / 2;
  } else if (flags.has(look::ControlState::hover)) {
    top_tint = 1.0F;
    middle_tint1 = 1.0F;
    middle_tint2 = 1.0F;
    bottom_tint = 1.0F;
  }

  if (flags.has(look::ControlState::activated)) {
    make_gradient(gradient, rect, base, top_tint, bottom_tint, orientation);
  } else {
    make_glossy_gradient(gradient, rect, base, top_tint, middle_tint1,
                         middle_tint2, bottom_tint, orientation);
  }
}

}  // namespace ngui::compat

// NewGUI: built into the toolkit (CreateFlatLook()), so no
// instantiate_control_look() for the add-on loader.
