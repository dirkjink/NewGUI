// SPDX-FileCopyrightText: 2003-2023 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
// SPDX-FileContributor: DarkWyrm <bpmagic@columbus.rr.com>
// SPDX-FileContributor: Marc Flerackers <mflerackers@androme.be>
// SPDX-FileContributor: François Revol <revol@free.fr>
// SPDX-FileContributor: John Scipione <jscipione@gmail.com>
// SPDX-FileContributor: Clemens Zeidler <haiku@clemens-zeidler.de>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/add-ons/control_look/BeControlLook/BeControlLook.cpp
// (commit b1d497bb69), the part of BeControlLook that draws the buttons: their
// frames and backgrounds, with radii, the border of the default button, and the
// pop-up background and marker.
//
// The rest of the class is in be_control_look.cpp, whose header lists the
// changes to the original.

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/be/private/be_control_look.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/look/private/pixel_drawing.hpp>
#include <libngui/look/private/shared_parts.hpp>

#include <optional>

namespace ngui::look::details {

namespace {

// The dark outer border of a default button in \a color, without the pixel in
// three of its corners; \a rect is what is left.
void draw_default_button_border(gfx::Canvas& canvas, gfx::Rect& rect,
                                const gfx::Color& color, BorderFlags borders) {
  PixelLines lines;
  if (borders.has(Border::left)) {
    const EdgePixels at = edge_pixels(rect);
    lines.add({at.left, at.top + 1}, {at.left, at.bottom - 1}, color);
    rect.x0++;
  }
  if (borders.has(Border::top)) {
    const EdgePixels at = edge_pixels(rect);
    lines.add({at.left, at.top}, {at.right - 1, at.top}, color);
    rect.y0++;
  }
  if (borders.has(Border::right)) {
    const EdgePixels at = edge_pixels(rect);
    lines.add({at.right, at.top}, {at.right, at.bottom - 1}, color);
    rect.x1--;
  }
  if (borders.has(Border::bottom)) {
    const EdgePixels at = edge_pixels(rect);
    lines.add({at.left, at.bottom}, {at.right, at.bottom}, color);
    rect.y1--;
  }
  lines.draw(canvas);
}

// The gloss within a button's bevel, \a light at the left and the top. The
// left line runs one pixel further down; \a rect is what is left.
void add_gloss(PixelLines& lines, gfx::Rect& rect, const gfx::Color& light,
               const gfx::Color& dark) {
  const auto [left, top, right, bottom] = edge_pixels(rect);
  lines.add({left, bottom + 1}, {left, top}, light);
  lines.add({left, top}, {right, top}, light);
  lines.add({right, top}, {right, bottom}, dark);
  lines.add({right, bottom}, {left + 1, bottom}, dark);
  rect.inset_by(1, 1);
}

}  // namespace

void BeControlLook::do_draw_button_frame(
    DrawContext& context, gfx::Rect& rect,
    const std::optional<gfx::Radii>& /*radii*/, const gfx::Color& base,
    const gfx::Color& /*background*/, ControlStateFlags flags,
    BorderFlags borders) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  const ClipScope clip(canvas, rect);

  const bool is_enabled = !flags.has(ControlState::disabled);
  const bool is_default = flags.has(ControlState::default_button);

  // colors
  const gfx::Color face = one_lighter(tint_color(base, lighten1_tint));  // 232
  const gfx::Color light = tint_color(base, lighten_max_tint);
  const gfx::Color darken1 = tint_color(base, darken1_tint);  // 184
  const gfx::Color darken2 = tint_color(base, darken2_tint);  // 158
  gfx::Color border = tint_color(base, darken4_tint);         // 96
  if (!is_enabled) {
    border = is_default ? tint_color(tint_color(darken1, darken1_tint), 1.16F)
                        : darken2;
  }

  if (is_default) {
    draw_default_button_border(canvas, rect, is_enabled ? border : darken1,
                               borders);
    if (is_enabled) {
      // bevel
      stroke_rect(canvas, rect, darken1);
      rect.inset_by(1, 1);
    }
    fill_rect(canvas, rect, face);
    rect.inset_by(is_enabled ? 2.0F : 3.0F, is_enabled ? 2.0F : 3.0F);
  } else {
    // if not default button, inset left and right by 1px
    rect.inset_by(1, 0);
  }

  // stroke frame to draw four corners, then write on top
  stroke_rect(canvas, rect, role_color(context, ColorRole::panel_background));

  PixelLines lines;

  // external border
  const auto side_color = [&](Border side) {
    return borders.has(side) ? border : darken1;
  };
  const EdgePixels outer = edge_pixels(rect);
  lines.add({outer.left, outer.top + 1}, {outer.left, outer.bottom - 1},
            side_color(Border::left));
  lines.add({outer.left + 1, outer.top}, {outer.right - 1, outer.top},
            side_color(Border::top));
  lines.add({outer.right, outer.top + 1}, {outer.right, outer.bottom - 1},
            side_color(Border::right));
  lines.add({outer.left + 1, outer.bottom}, {outer.right - 1, outer.bottom},
            side_color(Border::bottom));
  rect.inset_by(1, 1);

  // internal bevel
  const gfx::Color bevel = is_enabled ? darken2 : to_8_bits(base);
  const auto [left, top, right, bottom] = edge_pixels(rect);
  lines.add({left, bottom}, {left, top}, face);
  lines.add({left, top}, {right, top}, face);
  lines.add({right, top + 1}, {right, bottom}, bevel);
  lines.add({right, bottom}, {left + 1, bottom}, bevel);
  rect.inset_by(1, 1);

  // internal gloss, outside and inside
  add_gloss(lines, rect, light, to_8_bits(base));
  add_gloss(lines, rect, light, face);
  lines.draw(canvas);
}

void BeControlLook::do_draw_button_background(
    DrawContext& context, gfx::Rect& rect,
    const std::optional<gfx::Radii>& /*radii*/, const gfx::Color& base,
    ControlStateFlags flags, BorderFlags /*borders*/,
    layout::Orientation /*orientation*/) const {
  if (!has_pixels(rect)) {
    return;
  }

  // fill the button area
  fill_rect(context.canvas, rect, tint_color(base, lighten1_tint));

  if (!flags.has(ControlState::disabled) &&
      flags.has(ControlState::activated)) {
    // B_OP_INVERT has no counterpart (specification 16); the button is
    // darkened with half transparency instead, over its frame, too.
    gfx::Color pressed = tint_color(base, darken2_tint);
    pressed.a = 128 / 255.0F;
    fill_rect(context.canvas, rect.inset_by_copy(-3, -3), pressed);
  }
}

void BeControlLook::do_draw_button_with_pop_up_background(
    DrawContext& context, gfx::Rect& rect,
    const std::optional<gfx::Radii>& radii, const gfx::Color& base,
    ControlStateFlags flags, BorderFlags borders,
    layout::Orientation orientation) const {
  do_draw_button_background(context, rect, radii, base, flags, borders,
                            orientation);
}

}  // namespace ngui::look::details
