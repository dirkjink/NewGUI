/*
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>
 * Copyright 2012-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/HaikuControlLook.cpp (commit
 * b1d497bb69), see haiku_shapes.hpp.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/look/haiku/private/haiku_shapes.hpp>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/private/pixel_line.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/pixel_drawing.hpp>

#include <cmath>
#include <cstdint>
#include <vector>

namespace ngui::look::details {

namespace {

// The corner of an oval that is as large as one pixel less than two of
// \a corner's boxes.
gfx::Rect oval_of(const RoundCorner& corner) {
  const gfx::Rect& box = corner.box;
  const float width = (box.width() * 2) - 1;
  const float height = (box.height() * 2) - 1;
  const bool at_left =
      corner.corner == Corner::left_top || corner.corner == Corner::left_bottom;
  const bool at_top =
      corner.corner == Corner::left_top || corner.corner == Corner::right_top;
  return {at_left ? box.x0 : box.x1 - width, at_top ? box.y0 : box.y1 - height,
          at_left ? box.x0 + width : box.x1, at_top ? box.y0 + height : box.y1};
}

// Fills \a oval, which rounds \a corner, in the color that the light gives this
// corner; between the light and the dark side it changes across the box.
void fill_lit(gfx::Canvas& canvas, const gfx::Rect& oval,
              const RoundCorner& corner, const LitColors& colors) {
  switch (corner.corner) {
    case Corner::left_top:
      fill_oval(canvas, oval, colors.left_top);
      break;
    case Corner::right_bottom:
      fill_oval(canvas, oval, colors.right_bottom);
      break;
    case Corner::right_top:
    case Corner::left_bottom: {
      const EdgePixels at = edge_pixels(corner.box);
      fill_oval(canvas, oval,
                PixelGradient{
                    .first = {at.left, at.top},
                    .last = {at.right, at.bottom},
                    .stops = {{.offset = 0, .color = colors.left_top},
                              {.offset = 1, .color = colors.right_bottom}}});
      break;
    }
  }
}

// The edge color of a frame blended over its background.
gfx::Color blended_edge_color(bool shadow, ControlStateFlags flags) {
  int value = shadow ? 0 : 255;
  int alpha = 20;
  const bool is_disabled = flags.has(ControlState::disabled);
  if (flags.has(ControlState::default_button)) {
    alpha = is_disabled ? 6 : 16;
    if (is_disabled) {
      value = value * 9 / 10;
    }
  } else if (is_disabled) {
    alpha = 0;
  }
  const auto component = static_cast<std::uint8_t>(value);
  return gfx::Color::from_rgba8(component, component, component,
                                static_cast<std::uint8_t>(alpha));
}

// The edge color of a frame tinted from its base color.
gfx::Color tinted_edge_color(const gfx::Color& base, bool shadow,
                             ControlStateFlags flags) {
  float tint = shadow ? 1.0735F : 0.59F;
  const bool is_disabled = flags.has(ControlState::disabled);
  if (flags.has(ControlState::default_button)) {
    tint = is_disabled ? static_cast<float>(no_tint + ((tint - no_tint) * 0.3))
                       : (tint + 1.245F) / 2;
  } else if (is_disabled) {
    tint = no_tint;
  }
  return tint_color(base, tint);
}

}  // namespace

void draw_frame(gfx::Canvas& canvas, gfx::Rect& rect, const LitColors& colors,
                BorderFlags borders) {
  draw_frame(canvas, rect,
             SideColors{.left = colors.left_top,
                        .top = colors.left_top,
                        .right = colors.right_bottom,
                        .bottom = colors.right_bottom},
             borders);
}

void draw_frame(gfx::Canvas& canvas, gfx::Rect& rect, const gfx::Color& color,
                BorderFlags borders) {
  draw_frame(canvas, rect, LitColors{.left_top = color, .right_bottom = color},
             borders);
}

void draw_frame(gfx::Canvas& canvas, gfx::Rect& rect, const SideColors& colors,
                BorderFlags borders) {
  PixelLines lines;
  if (borders.has(Border::left)) {
    const EdgePixels at = edge_pixels(rect);
    lines.add({at.left, at.bottom}, {at.left, at.top}, colors.left);
    rect.x0++;
  }
  if (borders.has(Border::top)) {
    const EdgePixels at = edge_pixels(rect);
    lines.add({at.left, at.top}, {at.right, at.top}, colors.top);
    rect.y0++;
  }
  if (borders.has(Border::right)) {
    const EdgePixels at = edge_pixels(rect);
    lines.add({at.right, at.top}, {at.right, at.bottom}, colors.right);
    rect.x1--;
  }
  if (borders.has(Border::bottom)) {
    const EdgePixels at = edge_pixels(rect);
    lines.add({at.left, at.bottom}, {at.right, at.bottom}, colors.bottom);
    rect.y1--;
  }
  lines.draw(canvas);
}

void draw_frame_with_corners(gfx::Canvas& canvas, gfx::Rect& rect,
                             const SideColors& colors,
                             const gfx::Color& corners, BorderFlags borders) {
  PixelLines lines;
  if (borders.has(Border::top)) {
    const EdgePixels at = edge_pixels(rect);
    if (borders.has(Border::right)) {
      lines.add({at.left, at.top}, {at.right - 1, at.top}, colors.top);
      lines.add_pixel({at.right, at.top}, corners);
    } else {
      lines.add({at.left, at.top}, {at.right, at.top}, colors.top);
    }
    rect.y0++;
  }
  if (borders.has(Border::left)) {
    const EdgePixels at = edge_pixels(rect);
    lines.add({at.left, at.top}, {at.left, at.bottom - 1}, colors.left);
    lines.add_pixel({at.left, at.bottom}, corners);
    rect.x0++;
  }
  if (borders.has(Border::bottom)) {
    const EdgePixels at = edge_pixels(rect);
    lines.add({at.left, at.bottom}, {at.right, at.bottom}, colors.bottom);
    rect.y1--;
  }
  if (borders.has(Border::right)) {
    const EdgePixels at = edge_pixels(rect);
    lines.add({at.right, at.bottom}, {at.right, at.top}, colors.right);
    rect.x1--;
  }
  lines.draw(canvas);
}

void draw_pressed_bevel(gfx::Canvas& canvas, gfx::Rect& rect,
                        const LitColors& colors, BorderFlags borders) {
  PixelLines lines;
  for (const gfx::Color& color : {colors.left_top, colors.right_bottom}) {
    if (borders.has(Border::left)) {
      const EdgePixels at = edge_pixels(rect);
      lines.add({at.left, at.top}, {at.left, at.bottom}, color);
      rect.x0++;
    }
    if (borders.has(Border::top)) {
      const EdgePixels at = edge_pixels(rect);
      lines.add({at.left, at.top}, {at.right, at.top}, color);
      rect.y0++;
    }
  }
  lines.draw(canvas);
}

void stroke_round_rect(gfx::Canvas& canvas, const gfx::Rect& rect, float radius,
                       const gfx::Color& color) {
  // Haiku's radius is that of the middle of the line, half a pixel in.
  canvas.stroke_rrect({.rect = gfx::details::pixel_rect(rect),
                       .radii = gfx::Radii::uniform(radius + 0.5F)},
                      gfx::Paint{.color = color});
}

RoundCorner round_corner(const gfx::Rect& rect, Corner corner, float radius) {
  const auto [left, top, right, bottom] = edge_pixels(rect);
  const bool at_left =
      corner == Corner::left_top || corner == Corner::left_bottom;
  const bool at_top = corner == Corner::left_top || corner == Corner::right_top;
  return {.corner = corner,
          .box = {std::floor(at_left ? left : right - radius),
                  std::floor(at_top ? top : bottom - radius),
                  std::floor(at_left ? left + radius : right) + 1,
                  std::floor(at_top ? top + radius : bottom) + 1}};
}

std::vector<RoundCorner> round_corners(const gfx::Rect& rect,
                                       const gfx::Radii& radii,
                                       BorderFlags borders, float inset) {
  std::vector<RoundCorner> corners;
  const auto add = [&](Corner corner, Border side, Border end, float radius) {
    if (borders.has(side) && borders.has(end) && radius > 0) {
      corners.push_back(round_corner(rect, corner, radius - inset));
    }
  };
  add(Corner::left_top, Border::left, Border::top, radii.tl);
  add(Corner::right_top, Border::right, Border::top, radii.tr);
  add(Corner::left_bottom, Border::left, Border::bottom, radii.bl);
  add(Corner::right_bottom, Border::right, Border::bottom, radii.br);
  return corners;
}

RoundCorner within(const RoundCorner& corner, float width) {
  RoundCorner inner = corner;
  if (corner.corner == Corner::left_top ||
      corner.corner == Corner::left_bottom) {
    inner.box.x0 += width;
  } else {
    inner.box.x1 -= width;
  }
  if (corner.corner == Corner::left_top || corner.corner == Corner::right_top) {
    inner.box.y0 += width;
  } else {
    inner.box.y1 -= width;
  }
  return inner;
}

void draw_corner_frame(gfx::Canvas& canvas, const RoundCorner& corner,
                       const gfx::Color& background, const LitColors& edge,
                       const LitColors& frame) {
  const ClipScope clip(canvas, corner.box);
  fill_rect(canvas, corner.box, background);
  fill_lit(canvas, oval_of(corner), corner, edge);
  const RoundCorner inner = within(corner, 1);
  fill_lit(canvas, oval_of(inner), inner, frame);
}

void fill_corner(gfx::Canvas& canvas, const RoundCorner& corner,
                 const LitColors& bevel, const PixelGradient& gradient) {
  const ClipScope clip(canvas, corner.box);
  fill_lit(canvas, oval_of(corner), corner, bevel);
  fill_oval(canvas, oval_of(within(corner, 1)), gradient);
}

void draw_corner_outline(gfx::Canvas& canvas, const RoundCorner& corner,
                         const LitColors& colors) {
  const ClipScope clip(canvas, corner.box);
  fill_lit(canvas,
           oval_of({.corner = corner.corner,
                    .box = corner.box.inset_by_copy(-1, -1)}),
           corner, colors);
}

GlossTints in_state(GlossTints tints, ControlStateFlags flags) {
  constexpr float hover_factor = 0.85F;
  for (float* tint :
       {&tints.first, &tints.before_middle, &tints.after_middle, &tints.last}) {
    if (flags.has(ControlState::disabled)) {
      *tint = (*tint + no_tint) / 2;
    } else if (flags.has(ControlState::hover)) {
      *tint *= hover_factor;
    }
  }
  return tints;
}

PixelGradient gradient_across(const gfx::Rect& rect, const gfx::Color& first,
                              const gfx::Color& last,
                              layout::Orientation orientation) {
  const auto [left, top, right, bottom] = edge_pixels(rect);
  return {
      .first = {left, top},
      .last = orientation == layout::Orientation::horizontal
                  ? gfx::Point{left, bottom}
                  : gfx::Point{right, top},
      .stops = {{.offset = 0, .color = first}, {.offset = 1, .color = last}}};
}

PixelGradient tinted_gradient(const gfx::Rect& rect, const gfx::Color& base,
                              float first_tint, float last_tint,
                              layout::Orientation orientation) {
  return gradient_across(rect, tint_color(base, first_tint),
                         tint_color(base, last_tint), orientation);
}

PixelGradient glossy_gradient(const gfx::Rect& rect, const gfx::Color& base,
                              const GlossTints& tints,
                              layout::Orientation orientation) {
  PixelGradient gradient =
      tinted_gradient(rect, base, tints.first, tints.last, orientation);
  gradient.stops.insert(gradient.stops.begin() + 1,
                        {{.offset = gfx::haiku_gradient_offset(132),
                          .color = tint_color(base, tints.before_middle)},
                         {.offset = gfx::haiku_gradient_offset(136),
                          .color = tint_color(base, tints.after_middle)}});
  return gradient;
}

LitColors edge_colors(const gfx::Color& base, ControlStateFlags flags) {
  if (flags.has(ControlState::blend_frame)) {
    return {.left_top = blended_edge_color(true, flags),
            .right_bottom = blended_edge_color(false, flags)};
  }
  return {.left_top = tinted_edge_color(base, true, flags),
          .right_bottom = tinted_edge_color(base, false, flags)};
}

bool is_drawn_flat(ControlStateFlags flags) {
  return flags.has(ControlState::flat) &&
         !flags.has_any(ControlState::activated |
                        ControlState::partially_activated) &&
         (!flags.has_any(ControlState::hover | ControlState::focused) ||
          flags.has(ControlState::disabled));
}

}  // namespace ngui::look::details
