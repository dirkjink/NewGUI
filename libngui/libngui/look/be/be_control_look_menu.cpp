/*
 * Copyright 2003-2023 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/add-ons/control_look/BeControlLook/BeControlLook.cpp
 * (commit b1d497bb69), the part of BeControlLook that draws the menus: the menu
 * bar, the menu field with its background inside and outside, the menu and the
 * menu item.
 *
 * The rest of the class is in be_control_look.cpp, whose header lists the
 * changes to the original.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      DarkWyrm, bpmagic@columbus.rr.com
 *      Marc Flerackers, mflerackers@androme.be
 *      François Revol, revol@free.fr
 *      John Scipione, jscipione@gmail.com
 *      Clemens Zeidler, haiku@clemens-zeidler.de
 */

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/look/be/private/be_control_look.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/look/private/pixel_drawing.hpp>
#include <libngui/look/private/shared_parts.hpp>

#include <array>

namespace ngui::look::details {

namespace {

// The marker of a menu field with a pop-up menu, in the right bottom corner of
// \a rect; not aligned to pixels.
void draw_pop_up_marker(gfx::Canvas& canvas, const gfx::Rect& rect,
                        const gfx::Color& base, ControlStateFlags flags) {
  const float x = rect.x1 - 8.5F;
  const float y = rect.y1 - 9;
  const std::array<gfx::Point, 3> triangle = {
      {{x - 2.5F, y}, {x + 2.5F, y}, {x, y + 2.5F}}};
  canvas.fill_convex_polygon(
      triangle,
      gfx::Paint{.color = tint_color(base, flags.has(ControlState::disabled)
                                               ? darken2_tint
                                               : darken4_tint)});
}

}  // namespace

void BeControlLook::draw_menu_bar_background(DrawContext& context,
                                             gfx::Rect& rect,
                                             const gfx::Color& base,
                                             ControlStateFlags /* flags*/,
                                             BorderFlags /* borders*/) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;

  // restore the background color in case a menu item was selected
  fill_rect(canvas, rect, to_8_bits(base));

  const gfx::Color light = tint_color(base, lighten2_tint);
  const auto [left, top, right, bottom] = edge_pixels(rect);
  PixelLines lines;
  lines.add({left, top}, {right, top}, light);
  // left bottom pixel is base color
  lines.add({left, top}, {left, bottom - 1}, light);
  lines.add({left + 1, bottom}, {right, bottom},
            tint_color(base, darken1_tint));
  lines.draw(canvas);
}

void BeControlLook::draw_menu_field_frame(DrawContext& context, gfx::Rect& rect,
                                          const gfx::Color& base,
                                          const gfx::Color& /* background*/,
                                          ControlStateFlags flags,
                                          BorderFlags /* borders*/) const {
  if (!has_pixels(rect)) {
    return;
  }

  // inset the frame by 2 and draw the outer border
  rect.inset_by(2, 2);

  // draw left and top side and top right corner
  const gfx::Color dark = tint_color(base, darken2_tint);
  const auto [left, top, right, bottom] = edge_pixels(rect);
  PixelLines lines;
  lines.add({left - 1, top - 1}, {left - 1, bottom - 1}, dark);
  lines.add({left - 1, top - 1}, {right - 1, top - 1}, dark);
  lines.add_pixel({right, top - 1}, dark);
  lines.draw(context.canvas);

  if (!flags.has(ControlState::disabled) && flags.has(ControlState::focused)) {
    // draw the focus ring on top of the frame
    // Note that this is an intentional deviation from BeOS R5
    // which draws the frame around the outside of the frame
    // but that doesn't look as good.
    stroke_rect(context.canvas, rect.inset_by_copy(-1, -1),
                role_color(context, ColorRole::keyboard_navigation));
  }
}

void BeControlLook::draw_menu_field_frame(DrawContext& context, gfx::Rect& rect,
                                          float /* radius*/,
                                          const gfx::Color& base,
                                          const gfx::Color& background,
                                          ControlStateFlags flags,
                                          BorderFlags borders) const {
  draw_menu_field_frame(context, rect, base, background, flags, borders);
}

void BeControlLook::draw_menu_field_frame(
    DrawContext& context, gfx::Rect& rect, float /* left_top_radius*/,
    float /* right_top_radius*/, float /* left_bottom_radius*/,
    float /* right_bottom_radius*/, const gfx::Color& base,
    const gfx::Color& background, ControlStateFlags flags,
    BorderFlags borders) const {
  draw_menu_field_frame(context, rect, base, background, flags, borders);
}

void BeControlLook::draw_menu_field_background(DrawContext& context,
                                               gfx::Rect& rect,
                                               const gfx::Color& base,
                                               bool popup_indicator,
                                               ControlStateFlags flags) const {
  if (!has_pixels(rect)) {
    return;
  }

  const gfx::Rect whole = rect;
  draw_menu_field_background(context, rect, base, flags, all_borders);
  if (popup_indicator) {
    draw_pop_up_marker(context.canvas, whole, base, flags);
  }
}

void BeControlLook::draw_menu_field_background(DrawContext& context,
                                               gfx::Rect& rect,
                                               float /* radius*/,
                                               const gfx::Color& base,
                                               bool popup_indicator,
                                               ControlStateFlags flags) const {
  draw_menu_field_background(context, rect, base, popup_indicator, flags);
}

void BeControlLook::draw_menu_field_background(
    DrawContext& context, gfx::Rect& rect, float /* left_top_radius*/,
    float /* right_top_radius*/, float /* left_bottom_radius*/,
    float /* right_bottom_radius*/, const gfx::Color& base,
    bool popup_indicator, ControlStateFlags flags) const {
  draw_menu_field_background(context, rect, base, popup_indicator, flags);
}

void BeControlLook::draw_menu_field_background(DrawContext& context,
                                               gfx::Rect& rect,
                                               const gfx::Color& base,
                                               ControlStateFlags flags,
                                               BorderFlags /* borders*/) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  const ClipScope clip(canvas, rect);

  const bool is_enabled = !flags.has(ControlState::disabled);
  const gfx::Color background = to_8_bits(base);
  const gfx::Color dark =
      tint_color(base, is_enabled ? darken4_tint : darken2_tint);
  const gfx::Color shadow = tint_color(
      base, is_enabled ? darken1_tint : (no_tint + darken1_tint) / 2);
  const gfx::Color light =
      tint_color(base, is_enabled ? lighten2_tint : lighten1_tint);

  fill_rect(canvas, rect, background);

  // draw shadow lines around bottom and right sides
  const auto [left, top, right, bottom] = edge_pixels(rect);
  PixelLines lines;
  // bottom below item text, darker then BMenuBar would normally draw it
  lines.add({left, bottom}, {left - 1, bottom}, dark);
  // bottom below popup marker
  lines.add({left, bottom}, {right, bottom}, dark);
  // right of popup marker
  lines.add({right, bottom - 1}, {right, top}, dark);
  // top above popup marker
  lines.add({left, top}, {right - 2, top}, light);
  // the same one pixel inside
  lines.add({left, bottom - 1}, {right - 1, bottom - 1}, shadow);
  lines.add({right - 1, bottom - 2}, {right - 1, top + 1}, shadow);
  lines.draw(canvas);

  rect.y0 += 1;
  rect.x1 -= 2;
  rect.y1 -= 2;
  fill_rect(canvas, rect, background);
}

void BeControlLook::draw_menu_background(DrawContext& context, gfx::Rect& rect,
                                         const gfx::Color& base,
                                         ControlStateFlags /* flags*/,
                                         BorderFlags /* borders*/) const {
  if (has_pixels(rect)) {
    fill_rect(context.canvas, rect, to_8_bits(base));
  }
}

void BeControlLook::draw_menu_item_background(DrawContext& context,
                                              gfx::Rect& rect,
                                              const gfx::Color& base,
                                              ControlStateFlags /* flags*/,
                                              BorderFlags /* borders*/) const {
  if (has_pixels(rect)) {
    fill_rect(context.canvas, rect, to_8_bits(base));
  }
}

}  // namespace ngui::look::details
