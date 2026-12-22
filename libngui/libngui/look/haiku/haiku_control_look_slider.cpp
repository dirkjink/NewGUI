/*
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>
 * Copyright 2012-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/HaikuControlLook.cpp (commit
 * b1d497bb69), the part of HaikuControlLook that draws the sliders:
 * their bar, thumb, triangle and hash marks.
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
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/haiku/private/haiku_control_look.hpp>
#include <libngui/look/haiku/private/haiku_parts.hpp>
#include <libngui/look/haiku/private/haiku_shapes.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/pixel_drawing.hpp>
#include <libngui/look/private/shared_parts.hpp>

#include <array>
#include <cmath>
#include <cstdint>

namespace ngui::look::details {

namespace {

// The frame of a slider's thumb or triangle and the shadow it casts.
struct ThumbColors {
  LitColors frame;
  gfx::Color shadow;
};

ThumbColors thumb_colors(const DrawContext& context, const gfx::Color& base,
                         ControlStateFlags flags) {
  if (flags.has(ControlState::focused)) {
    const gfx::Color focus =
        role_color(context, ColorRole::keyboard_navigation);
    return {.frame = {.left_top = focus, .right_bottom = focus},
            .shadow = gfx::Color::from_rgba8(0, 0, 0, 60)};
  }
  const bool is_disabled = flags.has(ControlState::disabled);
  return {
      .frame = {.left_top = tint_color(base, is_disabled ? 1.3F : 1.6F),
                .right_bottom = tint_color(base, is_disabled ? 1.35F : 1.65F)},
      .shadow = gfx::Color::from_rgba8(
          0, 0, 0, is_disabled ? std::uint8_t{30} : std::uint8_t{60})};
}

// The hash marks of a slider, five pixels long from \a side on: \a count of
// them, the first at \a start and each \a step after the one before.
void draw_hash_marks(gfx::Canvas& canvas, float side, float start, float step,
                     std::int32_t count, const gfx::Color& light,
                     const gfx::Color& dark, layout::Orientation orientation) {
  PixelLines lines;
  const auto add = [&](float at, const gfx::Color& color) {
    if (orientation == layout::Orientation::horizontal) {
      lines.add({at, side}, {at, side + 4}, color);
    } else {
      lines.add({side, at}, {side + 4, at}, color);
    }
  };
  float at = start;
  for (std::int32_t i = 0; i < count; i++) {
    add(at, dark);
    add(at + 1, light);
    at += step;
  }
  lines.draw(canvas);
}

}  // namespace

gfx::Color HaikuControlLook::slider_bar_color(
    const Palette& palette, const gfx::Color& /* base*/) const {
  return tint_color(palette.get(ColorRole::panel_background), darken1_tint);
}

void HaikuControlLook::draw_slider_bar(
    DrawContext& context, gfx::Rect rect, const gfx::Color& base,
    gfx::Color left_fill_color, gfx::Color right_fill_color, float slider_scale,
    ControlStateFlags flags, layout::Orientation orientation) const {
  draw_slider_bar_in_two(*this, context, rect, base, left_fill_color,
                         right_fill_color, slider_scale, flags, orientation);
}

void HaikuControlLook::draw_slider_bar(DrawContext& context, gfx::Rect rect,
                                       const gfx::Color& base,
                                       gfx::Color fill_color,
                                       ControlStateFlags flags,
                                       layout::Orientation orientation) const {
  const bool is_disabled = flags.has(ControlState::disabled);
  draw_round_slider_bar(
      context.canvas, rect, base, fill_color,
      {.blended_frame =
           {.left_top = gfx::Color::from_rgba8(
                0, 0, 0, is_disabled ? std::uint8_t{45} : std::uint8_t{107}),
            .right_bottom = gfx::Color::from_rgba8(
                0, 0, 0, is_disabled ? std::uint8_t{40} : std::uint8_t{92})},
       .edge_light = is_disabled ? 1.0F : 0.65F,
       .edge_shadow = is_disabled ? 1.0F : 1.07F,
       .frame_light = is_disabled ? 1.2F : 1.4F,
       .frame_shadow = is_disabled ? 1.25F : 1.5F,
       .fill_light = is_disabled ? 0.9F : 0.8F,
       .fill_shadow = is_disabled ? 1.05F : 1.1F},
      flags, orientation);
}

void HaikuControlLook::draw_slider_thumb(
    DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
    ControlStateFlags flags, layout::Orientation orientation) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  const ThumbColors colors = thumb_colors(context, base, flags);

  // make room for the shadow
  const EdgePixels outer = edge_pixels(rect);
  rect.x1--;
  rect.y1--;
  draw_frame(canvas, rect, colors.frame, all_borders);
  draw_button_background(context, rect, base,
                         flags & ~ControlStateFlags(ControlState::activated),
                         all_borders, layout::Orientation::horizontal);
  stroke_line(canvas, {outer.left + 1, outer.bottom},
              {outer.right, outer.bottom}, colors.shadow);
  stroke_line(canvas, {outer.right, outer.top + 1},
              {outer.right, outer.bottom - 1}, colors.shadow);

  // an engraved line in the middle
  gfx::Color dark = tint_color(base, darken2_tint);
  gfx::Color light = tint_color(base, lighten2_tint);
  dark.a = 128 / 255.0F;
  light.a = dark.a;
  if (orientation == layout::Orientation::horizontal) {
    rect.inset_by(0, std::floor((rect.height() - 1) / 4));
    rect.x0 = std::floor((rect.x0 + (rect.x1 - 1)) / 2);
    rect.x1 = rect.x0 + 2;
    const auto [left, top, right, bottom] = edge_pixels(rect);
    stroke_line(canvas, {left, top}, {left, bottom}, dark);
    stroke_line(canvas, {right, top}, {right, bottom}, light);
  } else {
    rect.inset_by(std::floor((rect.width() - 1) / 4), 0);
    rect.y0 = std::floor((rect.y0 + (rect.y1 - 1)) / 2);
    rect.y1 = rect.y0 + 2;
    const auto [left, top, right, bottom] = edge_pixels(rect);
    stroke_line(canvas, {left, top}, {right, top}, dark);
    stroke_line(canvas, {left, bottom}, {right, bottom}, light);
  }
}

void HaikuControlLook::draw_slider_triangle(
    DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
    ControlStateFlags flags, layout::Orientation orientation) const {
  draw_slider_triangle(context, rect, base, base, flags, orientation);
}

void HaikuControlLook::draw_slider_triangle(
    DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
    const gfx::Color& fill, ControlStateFlags flags,
    layout::Orientation orientation) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  const ThumbColors colors = thumb_colors(context, base, flags);
  const bool is_horizontal = orientation == layout::Orientation::horizontal;

  // make room for the shadow
  rect.x1--;
  rect.y1--;

  // the outline through the middle of the pixels, with a base of two pixels
  const float middle_x = (rect.x0 + rect.x1) / 2;
  const float middle_y = (rect.y0 + rect.y1) / 2;
  const float left = rect.x0 + 0.5F;
  const float top = rect.y0 + 0.5F;
  const float right = rect.x1 - 0.5F;
  const float bottom = rect.y1 - 0.5F;
  std::array<gfx::Point, 5> outline =
      is_horizontal ? std::array<gfx::Point, 5>{{{left, bottom},
                                                 {right, bottom},
                                                 {right, bottom - 1},
                                                 {middle_x, top},
                                                 {left, bottom - 1}}}
                    : std::array<gfx::Point, 5>{{{right, top},
                                                 {right, bottom},
                                                 {right - 1, bottom},
                                                 {left, middle_y},
                                                 {right - 1, top}}};
  const gfx::Paint frame{.color = colors.frame.left_top,
                         .cap = gfx::Paint::Cap::round,
                         .join = gfx::Paint::Join::round};
  gfx::Paint shadow = frame;
  shadow.color = colors.shadow;
  canvas.save();
  canvas.translate(1, 1);
  canvas.stroke_polyline(outline, true, shadow);
  canvas.restore();
  canvas.stroke_polyline(outline, true, frame);

  rect.inset_by(1, 1);
  const std::array<gfx::Point, 3> face =
      is_horizontal
          ? std::array<gfx::Point, 3>{{{rect.x0, rect.y1},
                                       {rect.x1, rect.y1},
                                       {middle_x, rect.y0}}}
          : std::array<gfx::Point, 3>{
                {{rect.x1, rect.y0}, {rect.x1, rect.y1}, {rect.x0, middle_y}}};
  const GlossTints tints = in_state({.first = 0.49F,
                                     .before_middle = 0.62F,
                                     .after_middle = 0.76F,
                                     .last = 0.9F},
                                    flags);
  const PixelGradient gradient =
      flags.has(ControlState::disabled)
          ? tinted_gradient(rect, fill, tints.first, tints.last,
                            layout::Orientation::horizontal)
          : glossy_gradient(rect, fill, tints, layout::Orientation::horizontal);
  if (const auto paint =
          gradient_paint(gradient.first, gradient.last, gradient.stops)) {
    canvas.fill_convex_polygon(face, *paint);
  }
}

void HaikuControlLook::draw_slider_hash_marks(
    DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
    std::int32_t count, HashMarkLocation location, ControlStateFlags flags,
    layout::Orientation orientation) const {
  if (!has_pixels(rect)) {
    return;
  }

  const bool is_disabled = flags.has(ControlState::disabled);
  const gfx::Color light = tint_color(base, is_disabled ? 0.9F : 0.8F);
  const gfx::Color dark = tint_color(base, is_disabled ? 1.07F : 1.14F);

  // at least two hash marks at min/max if there are any
  const bool is_horizontal = orientation == layout::Orientation::horizontal;
  const std::int32_t marks = hash_marks_along(rect, count, orientation);
  const float length = is_horizontal ? rect.width() : rect.height();
  const float start = (is_horizontal ? rect.x0 : rect.y0) + 1;
  const float step = (length - 3) / static_cast<float>(marks - 1);
  if (location == HashMarkLocation::top_or_left ||
      location == HashMarkLocation::both) {
    draw_hash_marks(context.canvas, is_horizontal ? rect.y0 : rect.x0, start,
                    step, marks, light, dark, orientation);
  }
  if (location == HashMarkLocation::bottom_or_right ||
      location == HashMarkLocation::both) {
    draw_hash_marks(context.canvas, (is_horizontal ? rect.y1 : rect.x1) - 5,
                    start, step, marks, light, dark, orientation);
  }
}

}  // namespace ngui::look::details
