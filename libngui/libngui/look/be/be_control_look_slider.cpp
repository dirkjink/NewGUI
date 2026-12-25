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
// (commit b1d497bb69), the part of BeControlLook that draws the sliders: bar,
// thumb, triangle and hash marks.
//
// The rest of the class is in be_control_look.cpp, whose header lists the
// changes to the original.

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/be/private/be_control_look.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/look/private/pixel_drawing.hpp>
#include <libngui/look/private/shared_parts.hpp>

#include <cstdint>

namespace ngui::look::details {

gfx::Color BeControlLook::slider_bar_color(const Palette& palette,
                                           const gfx::Color& /* base*/) const {
  return tint_color(palette.get(ColorRole::panel_background), darken1_tint);
}

void BeControlLook::draw_slider_bar(DrawContext& context, gfx::Rect rect,
                                    const gfx::Color& base,
                                    gfx::Color left_fill_color,
                                    gfx::Color right_fill_color,
                                    float slider_scale, ControlStateFlags flags,
                                    layout::Orientation orientation) const {
  draw_slider_bar_in_two(*this, context, rect, base, left_fill_color,
                         right_fill_color, slider_scale, flags, orientation);
}

void BeControlLook::draw_slider_bar(
    DrawContext& context, gfx::Rect rect, const gfx::Color& base,
    gfx::Color fill_color, ControlStateFlags /* flags*/,
    layout::Orientation /* orientation*/) const {
  if (!has_pixels(rect)) {
    return;
  }

  fill_rect(context.canvas, rect, to_8_bits(fill_color));

  const gfx::Color light = tint_color(base, lighten_max_tint);
  const gfx::Color corner = tint_color(base, darken1_tint);
  const gfx::Color dark = tint_color(base, darken2_tint);
  const gfx::Color darkest = tint_color(base, darken_max_tint);

  const auto [left, top, right, bottom] = edge_pixels(rect);
  PixelLines lines;
  lines.add({left, top}, {left + 1, top}, corner);
  lines.add({left, bottom}, {left + 1, bottom}, corner);
  lines.add({right - 1, top}, {right, top}, corner);

  lines.add({left + 1, top}, {right - 1, top}, dark);
  lines.add({left, bottom - 1}, {left, top + 1}, dark);

  lines.add({left + 1, bottom}, {right, bottom}, light);
  lines.add({right, top + 1}, {right, bottom}, light);

  lines.add({left + 1, top + 1}, {left + 1, bottom - 1}, darkest);
  lines.add({left + 1, top + 1}, {right - 1, top + 1}, darkest);
  lines.draw(context.canvas);
}

void BeControlLook::draw_slider_thumb(DrawContext& context, gfx::Rect& rect,
                                      const gfx::Color& base,
                                      ControlStateFlags /* flags*/,
                                      layout::Orientation orientation) const {
  if (!has_pixels(rect)) {
    return;
  }

  const gfx::Color dark = tint_color(base, 1.333F);    // 144
  const gfx::Color darker = tint_color(base, 1.444F);  // 120
  const gfx::Color darkest = tint_color(base, darken_max_tint);

  // the pixels of the outline
  const auto [left, top, right, bottom] = edge_pixels(rect);
  PixelLines lines;

  // outline
  lines.add({left, bottom - 2}, {left, top + 1}, darker);
  lines.add({left + 1, top}, {right - 2, top}, darker);
  lines.add({right, top + 2}, {right, bottom - 1}, darker);
  lines.add({left + 2, bottom}, {right - 1, bottom}, darker);

  // first bevel
  fill_rect(context.canvas, rect.inset_by_copy(1, 1),
            tint_color(base, lighten2_tint));
  lines.add({left + 1, bottom - 1}, {right - 2, bottom - 1}, darkest);
  lines.add({right - 1, bottom - 2}, {right - 1, top + 1}, darkest);

  // second bevel
  lines.add({left + 2, bottom - 2}, {right - 2, bottom - 2}, dark);
  lines.add({right - 2, top + 2}, {right - 2, bottom - 2}, dark);

  // center dots
  const gfx::Point center{left + 2 + ((right - left - 4) / 2),
                          top + 2 + ((bottom - top - 4) / 2)};
  if (orientation == layout::Orientation::horizontal) {
    lines.add_pixel({center.x, top + 3}, dark);
    lines.add_pixel({center.x, top + 5}, dark);
    lines.add_pixel({center.x, top + 7}, dark);
  } else {
    lines.add_pixel({left + 3, center.y}, dark);
    lines.add_pixel({left + 5, center.y}, dark);
    lines.add({left + 7, center.y - 1}, {left + 7, center.y}, dark);
  }

  lines.add_pixel({right - 1, bottom - 1}, dark);

  // third bevel
  lines.add({left + 3, bottom - 3}, {right - 3, bottom - 3}, to_8_bits(base));
  lines.add({right - 3, top + 3}, {right - 3, bottom - 3}, to_8_bits(base));
  lines.draw(context.canvas);

  rect.inset_by(3, 3);
}

void BeControlLook::draw_slider_triangle(
    DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
    ControlStateFlags flags, layout::Orientation orientation) const {
  draw_slider_triangle(context, rect, base, base, flags, orientation);
}

void BeControlLook::draw_slider_triangle(
    DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
    const gfx::Color& /* fill*/, ControlStateFlags /* flags*/,
    layout::Orientation orientation) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  const gfx::Color light = tint_color(base, lighten1_tint);
  const gfx::Color dark = tint_color(base, darken2_tint);
  const gfx::Color darkest = tint_color(base, darken_max_tint);
  const gfx::Color inner = to_8_bits(base);

  const auto [left, top, right, bottom] = edge_pixels(rect);
  if (orientation == layout::Orientation::horizontal) {
    fill_triangle(canvas,
                  {{{left, bottom - 1}, {left + 6, top}, {right, bottom - 1}}},
                  light);

    stroke_line(canvas, {right, bottom + 1}, {left, bottom + 1}, darkest);
    stroke_line(canvas, {right, bottom}, {left + 6, top}, darkest);

    stroke_line(canvas, {right - 1, bottom}, {left, bottom}, dark);
    stroke_line(canvas, {left, bottom}, {left + 5, top + 1}, dark);

    stroke_line(canvas, {right - 2, bottom - 1}, {left + 3, bottom - 1}, inner);
    stroke_line(canvas, {right - 3, bottom - 2}, {left + 6, top + 1}, inner);
  } else {
    fill_triangle(canvas,
                  {{{left + 1, top}, {left + 7, top + 6}, {left + 1, bottom}}},
                  light);

    stroke_line(canvas, {left, top + 1}, {left, bottom}, darkest);
    stroke_line(canvas, {left + 1, bottom}, {left + 7, top + 6}, darkest);

    stroke_line(canvas, {left, top}, {left, bottom - 1}, dark);
    stroke_line(canvas, {left + 1, top}, {left + 6, top + 5}, dark);

    stroke_line(canvas, {left + 1, top + 2}, {left + 1, bottom - 1}, inner);
    stroke_line(canvas, {left + 2, bottom - 2}, {left + 6, top + 6}, inner);
  }
}

void BeControlLook::draw_slider_hash_marks(
    DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
    std::int32_t count, HashMarkLocation location, ControlStateFlags flags,
    layout::Orientation orientation) const {
  if (!has_pixels(rect)) {
    return;
  }

  const bool is_enabled = !flags.has(ControlState::disabled);
  const gfx::Color light = tint_color(base, is_enabled ? 0.8F : 0.9F);
  const gfx::Color dark = tint_color(base, is_enabled ? 1.14F : 1.07F);

  const bool is_horizontal = orientation == layout::Orientation::horizontal;
  const std::int32_t mark_count = hash_marks_along(rect, count, orientation);
  const float length = is_horizontal ? rect.width() : rect.height();
  const float step = (length - 3) / static_cast<float>(mark_count - 1);

  // the marks five pixels long from \a from on, across the slider
  const auto draw_marks = [&](float from) {
    PixelLines lines;
    float at = (is_horizontal ? rect.x0 : rect.y0) + 1;
    for (std::int32_t i = 0; i < mark_count; i++) {
      if (is_horizontal) {
        lines.add({at, from}, {at, from + 4}, dark);
        lines.add({at + 1, from}, {at + 1, from + 4}, light);
      } else {
        lines.add({from, at}, {from + 4, at}, dark);
        lines.add({from, at + 1}, {from + 4, at + 1}, light);
      }
      at += step;
    }
    lines.draw(context.canvas);
  };

  if (location == HashMarkLocation::top_or_left ||
      location == HashMarkLocation::both) {
    draw_marks(is_horizontal ? rect.y0 : rect.x0);
  }
  if (location == HashMarkLocation::bottom_or_right ||
      location == HashMarkLocation::both) {
    draw_marks((is_horizontal ? rect.y1 : rect.x1) - 5);
  }
}

}  // namespace ngui::look::details
