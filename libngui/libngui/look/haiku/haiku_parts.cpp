/*
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>
 * Copyright 2012-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/HaikuControlLook.cpp (commit
 * b1d497bb69), see haiku_parts.hpp.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/look/haiku/private/haiku_parts.hpp>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/haiku/private/haiku_shapes.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/look/private/pixel_drawing.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace ngui::look::details {

namespace {

// One round end of a slider's bar in the box \a rect: three ovals, each within
// the one before by \a insets.
void draw_bar_end(gfx::Canvas& canvas, gfx::Rect rect, const Insets& insets,
                  const std::array<LitColors, 3>& rings,
                  layout::Orientation orientation) {
  if (!has_pixels(rect)) {
    return;
  }
  for (const LitColors& ring : rings) {
    fill_oval(
        canvas, rect,
        gradient_across(rect, ring.left_top, ring.right_bottom, orientation));
    rect.x0 += insets.left;
    rect.y0 += insets.top;
    rect.x1 -= insets.right;
    rect.y1 -= insets.bottom;
  }
}

// A line at each long side of a slider's bar; \a bar is what is left.
void add_long_sides(PixelLines& lines, gfx::Rect& bar, const LitColors& colors,
                    layout::Orientation orientation) {
  const auto [left, top, right, bottom] = edge_pixels(bar);
  if (orientation == layout::Orientation::horizontal) {
    lines.add({left, top}, {right, top}, colors.left_top);
    lines.add({left, bottom}, {right, bottom}, colors.right_bottom);
    bar.inset_by(0, 1);
  } else {
    lines.add({left, top}, {left, bottom}, colors.left_top);
    lines.add({right, top}, {right, bottom}, colors.right_bottom);
    bar.inset_by(1, 0);
  }
}

// The corners of a tab that are away from the view, whose \a side it stands at;
// none for a value that is no side.
std::vector<Corner> outer_corners(Border side) {
  switch (side) {
    case Border::top:
      return {Corner::left_top, Corner::right_top};
    case Border::bottom:
      return {Corner::left_bottom, Corner::right_bottom};
    case Border::left:
      return {Corner::left_top, Corner::left_bottom};
    case Border::right:
      return {Corner::right_top, Corner::right_bottom};
  }
  return {};
}

// The sides of a tab that have a frame: all but the one open to the view, whose
// \a side it stands at; none for a value that is no side.
BorderFlags framed_sides(Border side) {
  switch (side) {
    case Border::top:
      return Border::left | Border::top | Border::right;
    case Border::bottom:
      return Border::left | Border::bottom | Border::right;
    case Border::left:
      return Border::left | Border::top | Border::bottom;
    case Border::right:
      return Border::right | Border::top | Border::bottom;
  }
  return {};
}

}  // namespace

void fill_button_corners(gfx::Canvas& canvas, const gfx::Rect& rect,
                         const gfx::Radii& radii, const LitColors& bevel,
                         const PixelGradient& gradient, BorderFlags borders) {
  for (const RoundCorner& corner : round_corners(rect, radii, borders, 2)) {
    fill_corner(canvas, corner, bevel, gradient);
    canvas.clip_out_rect(corner.box);
  }
}

gfx::Rect split_off_indicator(gfx::Rect& rect, float width) {
  gfx::Rect indicator = rect;
  rect.x1 -= width;
  // 2 pixels for the separator
  indicator.x0 = rect.x1 + 2;
  return indicator;
}

void draw_indicator_separator(gfx::Canvas& canvas, const gfx::Rect& indicator,
                              const gfx::Color& left, const gfx::Color& right) {
  const EdgePixels at = edge_pixels(indicator);
  PixelLines lines;
  lines.add({at.left - 2, at.top}, {at.left - 2, at.bottom}, left);
  lines.add({at.left - 1, at.top}, {at.left - 1, at.bottom}, right);
  lines.draw(canvas);
}

void draw_flat_button(gfx::Canvas& canvas, gfx::Rect& rect,
                      const gfx::Color& base, float indicator_width,
                      ControlStateFlags flags, BorderFlags borders) {
  const gfx::Color color = to_8_bits(base);
  // not an actual frame, but it insets the rect as needed
  draw_frame(canvas, rect, color, borders);
  fill_rect(canvas, rect, color);
  if (indicator_width > 0) {
    const gfx::Rect indicator = split_off_indicator(rect, indicator_width);
    fill_rect(canvas, indicator, color);
    draw_growing_marker(canvas, indicator, base, flags);
  }
}

void draw_pop_up_marker(gfx::Canvas& canvas, const gfx::Rect& indicator,
                        const MarkerSize& size, const gfx::Color& color) {
  const auto [left, top, right, bottom] = edge_pixels(indicator);
  const gfx::Point center{std::round((left + right) / 2) + 0.5F,
                          std::round((top + bottom) / 2) + 0.5F};
  const std::array<gfx::Point, 3> triangle = {
      {{center.x - size.half_width, center.y - size.above},
       {center.x + size.half_width, center.y - size.above},
       {center.x, center.y + size.below}}};
  canvas.fill_convex_polygon(triangle, gfx::Paint{.color = color});
}

void draw_growing_marker(gfx::Canvas& canvas, const gfx::Rect& indicator,
                         const gfx::Color& base, ControlStateFlags flags) {
  const float metric = std::round((indicator.width() - 1) * 3.125F) / 10;
  draw_pop_up_marker(
      canvas, indicator,
      {.half_width = metric,
       .above = std::ceil((metric * 0.2F) * 10) / 10,
       .below = metric * 0.8F},
      tint_color(base, flags.has(ControlState::disabled) ? 1.35F : 1.65F));
}

void fill_menu_field(gfx::Canvas& canvas, gfx::Rect& rect,
                     const gfx::Radii& radii, const MenuFieldColors& colors,
                     const PixelGradient& gradient, BorderFlags borders) {
  if (!has_pixels(rect)) {
    return;
  }

  const ClipScope clip(canvas, rect);
  for (const RoundCorner& corner : round_corners(rect, radii, borders, 2)) {
    draw_corner_outline(canvas, corner, colors.outline);
    fill_corner(
        canvas, corner,
        {.left_top = corner.corner == Corner::left_bottom ? colors.bevel.left
                                                          : colors.bevel.top,
         .right_bottom = colors.bevel.right},
        gradient);
    canvas.clip_out_rect(corner.box);
  }
  draw_frame_with_corners(canvas, rect, colors.bevel, colors.corners, borders);
  fill_gradient(canvas, rect, gradient);
}

gfx::Color menu_field_base(const gfx::Color& base, ControlStateFlags flags,
                           BorderFlags borders) {
  if (borders.has(Border::left)) {
    return to_8_bits(base);
  }
  return tint_color(base, flags.has(ControlState::disabled) ? 1.05F : 1.12F);
}

MenuFieldParts split_menu_field(const gfx::Rect& rect, float indicator_width) {
  MenuFieldParts parts = {.field = rect,
                          .indicator = rect,
                          .spacing = indicator_width <= 11
                                         ? 1.0F
                                         : std::round(indicator_width / 11)};
  parts.field.x1 -= indicator_width - parts.spacing;
  parts.indicator.x0 =
      edge_pixels(rect).right - (indicator_width - (parts.spacing * 2));
  return parts;
}

void draw_menu_field_separator(gfx::Canvas& canvas, const gfx::Rect& indicator,
                               float spacing, float most,
                               const gfx::Color& color) {
  const EdgePixels at = edge_pixels(indicator);
  // no more lines than the field has columns, however large the font is that
  // the spacing comes from
  const float lines = std::min(spacing, most);
  for (int i = 0; static_cast<float>(i) < lines; i++) {
    const float x = std::floor(at.left - spacing) + static_cast<float>(i);
    stroke_line(canvas, {x, at.top - spacing}, {x, at.bottom + spacing}, color);
  }
}

void draw_scroll_bar_frame(gfx::Canvas& canvas, const gfx::Rect& rect,
                           const gfx::Color& color, const gfx::Color& highlight,
                           ControlStateFlags flags,
                           layout::Orientation orientation) {
  if (!has_pixels(rect)) {
    return;
  }

  const ClipScope clip(canvas, rect);
  if (flags.has(ControlState::disabled) || !flags.has(ControlState::focused)) {
    stroke_rect(canvas, rect, color);
    return;
  }

  // the scroll target is the focused view
  const auto [left, top, right, bottom] = edge_pixels(rect);
  PixelLines lines;
  lines.add({left + 1, bottom}, {right, bottom}, color);
  lines.add({right, top + 1}, {right, bottom - 1}, color);
  if (orientation == layout::Orientation::horizontal) {
    lines.add({left, top + 1}, {left, bottom}, color);
    lines.add({left, top}, {right, top}, highlight);
  } else {
    lines.add({left, top}, {left, bottom}, highlight);
    lines.add({left + 1, top}, {right, top}, color);
  }
  lines.draw(canvas);
}

void draw_knob_lines(gfx::Canvas& canvas, const gfx::Rect& rect,
                     const gfx::Color& light, const gfx::Color& dark,
                     layout::Orientation orientation) {
  const auto [left, top, right, bottom] = edge_pixels(rect);
  const bool is_horizontal = orientation == layout::Orientation::horizontal;
  const float middle =
      is_horizontal ? left + ((right - left) / 2) : top + ((bottom - top) / 2);
  PixelLines lines;
  const auto add = [&, left = left, top = top, right = right, bottom = bottom](
                       float at, const gfx::Color& color) {
    if (is_horizontal) {
      lines.add({at, top + 2}, {at, bottom - 2}, color);
    } else {
      lines.add({left + 2, at}, {right - 2, at}, color);
    }
  };
  for (const float at : {middle - 3, middle, middle + 3}) {
    add(at, dark);
  }
  for (const float at : {middle - 2, middle + 1, middle + 4}) {
    add(at, light);
  }
  lines.draw(canvas);
}

void draw_frames_of_scroll_view(gfx::Canvas& canvas, gfx::Rect& rect,
                                gfx::Rect vertical_scroll_bar_frame,
                                gfx::Rect horizontal_scroll_bar_frame,
                                const ScrollViewColors& colors,
                                BorderStyle border_style, BorderFlags borders) {
  gfx::Rect& vertical = vertical_scroll_bar_frame;
  gfx::Rect& horizontal = horizontal_scroll_bar_frame;
  const bool has_vertical = has_pixels(vertical);
  const bool has_horizontal = has_pixels(horizontal);

  // the corner between the scroll bars
  const EdgePixels last = edge_pixels(rect);
  gfx::Rect corner{has_horizontal ? horizontal.x1 : last.right,
                   has_vertical ? vertical.y1 : last.bottom, rect.x1, rect.y1};

  if (border_style != BorderStyle::none) {
    const bool is_fancy = border_style == BorderStyle::fancy;
    const auto draw = [&](gfx::Rect& frame, const gfx::Color& color,
                          BorderFlags sides) {
      if (is_fancy) {
        draw_frame(canvas, frame, colors.groove, sides);
      }
      draw_frame(canvas, frame, color, sides);
    };
    if (is_fancy && has_horizontal && has_vertical) {
      // each scroll bar has its own frame, and the corner none
      rect.y1 = horizontal.y0 + 1;
      rect.x1 = vertical.x0 + 1;
      draw(rect, colors.view_frame,
           borders & ~BorderFlags(Border::right | Border::bottom));

      horizontal.inset_by(-1, -1);
      horizontal.y0 += 2;  // do not overdraw the top edge
      draw(horizontal, colors.bar_frame, borders & ~BorderFlags(Border::top));

      vertical.inset_by(-1, -1);
      vertical.x0 += 2;  // do not overdraw the left edge
      draw(vertical, colors.bar_frame, borders & ~BorderFlags(Border::left));

      corner.y0++;
      corner.x0++;
    } else {
      draw(rect, colors.view_frame, borders);
    }
  }

  if (has_pixels(corner)) {
    fill_rect(canvas, corner, to_8_bits(colors.base));
  }
}

void draw_round_slider_bar(gfx::Canvas& canvas, const gfx::Rect& rect,
                           const gfx::Color& base, gfx::Color fill_color,
                           const SliderBarTints& tints, ControlStateFlags flags,
                           layout::Orientation orientation) {
  if (!has_pixels(rect)) {
    return;
  }

  const bool is_horizontal = orientation == layout::Orientation::horizontal;
  const bool is_blended = flags.has(ControlState::blend_frame);
  const bool is_disabled = flags.has(ControlState::disabled);

  if (is_disabled) {
    const auto mix = [](float fill, float background) {
      return static_cast<std::uint8_t>((to_byte(fill) * 0.4) +
                                       (to_byte(background) * 0.6));
    };
    fill_color = gfx::Color::from_rgba8(
        mix(fill_color.r, base.r), mix(fill_color.g, base.g),
        mix(fill_color.b, base.b), to_byte(fill_color.a));
  }

  const std::uint8_t edge_alpha =
      is_disabled ? std::uint8_t{12} : std::uint8_t{15};
  const LitColors edge =
      is_blended
          ? LitColors{.left_top = gfx::Color::from_rgba8(0, 0, 0, edge_alpha),
                      .right_bottom =
                          gfx::Color::from_rgba8(255, 255, 255, edge_alpha)}
          : LitColors{.left_top = tint_color(base, tints.edge_shadow),
                      .right_bottom = tint_color(base, tints.edge_light)};
  const LitColors frame =
      is_blended
          ? tints.blended_frame
          : LitColors{
                .left_top = tint_color(fill_color, tints.frame_shadow),
                .right_bottom = tint_color(fill_color, tints.frame_light)};
  const LitColors fill{
      .left_top = tint_color(fill_color, tints.fill_shadow),
      .right_bottom = tint_color(fill_color, tints.fill_light)};

  // separate the ends, as long as the bar is thick, from the middle
  gfx::Rect start = rect;
  gfx::Rect end = rect;
  gfx::Rect bar = rect;
  if (is_horizontal) {
    start.x1 = start.x0 + rect.height();
    end.x0 = end.x1 - rect.height();
    bar.inset_by(std::ceil((rect.height() - 1) / 2), 0);
  } else {
    start.y1 = start.y0 + rect.width();
    end.y0 = end.y1 - rect.width();
    bar.inset_by(0, std::ceil((rect.width() - 1) / 2));
  }

  {
    const ClipScope clip(canvas, rect);
    canvas.clip_out_rect(bar);
    if (!is_blended) {
      fill_rect(canvas, rect, to_8_bits(base));
    }
    const std::array<LitColors, 3> rings = {edge, frame, fill};
    Insets insets{.left = 1, .top = 1, .right = 1, .bottom = 1};
    (is_horizontal ? insets.right : insets.bottom) = 0;
    draw_bar_end(canvas, start, insets, rings, orientation);
    insets = {.left = 1, .top = 1, .right = 1, .bottom = 1};
    (is_horizontal ? insets.left : insets.top) = 0;
    draw_bar_end(canvas, end, insets, rings, orientation);
  }

  PixelLines lines;
  add_long_sides(lines, bar, edge, orientation);
  add_long_sides(lines, bar, frame, orientation);
  lines.draw(canvas);
  fill_gradient(
      canvas, bar,
      gradient_across(bar, fill.left_top, fill.right_bottom, orientation));
}

PixelGradient tab_gradient(const gfx::Rect& rect,
                           std::vector<gfx::GradientStop> stops) {
  const EdgePixels at = edge_pixels(rect);
  return {.first = {at.left + 3, at.top + 3},
          .last = {at.left + 3, at.bottom - 3},
          .stops = std::move(stops)};
}

void draw_round_tab(gfx::Canvas& canvas, gfx::Rect& rect,
                    const gfx::Color& base, const TabColors& colors,
                    float radius, BorderFlags borders, Border side) {
  const ClipScope clip(canvas, rect);
  const PixelGradient gradient = tab_gradient(rect, colors.fill);

  std::vector<RoundCorner> corners;
  for (const Corner corner : outer_corners(side)) {
    corners.push_back(round_corner(rect, corner, radius));
  }
  for (const RoundCorner& corner : corners) {
    draw_corner_frame(canvas, corner, to_8_bits(base), colors.edge,
                      colors.frame);
    fill_corner(canvas, within(corner, 2), colors.bevel, gradient);
  }
  for (const RoundCorner& corner : corners) {
    canvas.clip_out_rect(corner.box);
  }

  // the rest of the frame, one pixel in where a side has no edge
  draw_frame(canvas, rect, colors.edge, borders);
  if (side == Border::top || side == Border::bottom) {
    rect.x0 += borders.has(Border::left) ? 0.0F : 1.0F;
    rect.x1 -= borders.has(Border::right) ? 0.0F : 1.0F;
  } else if (side == Border::left || side == Border::right) {
    rect.y0 += borders.has(Border::top) ? 0.0F : 1.0F;
    rect.y1 -= borders.has(Border::bottom) ? 0.0F : 1.0F;
  }
  draw_frame(canvas, rect, colors.frame, framed_sides(side));
  draw_frame(canvas, rect, colors.bevel, all_borders);
  fill_gradient(canvas, rect, gradient);
}

}  // namespace ngui::look::details
