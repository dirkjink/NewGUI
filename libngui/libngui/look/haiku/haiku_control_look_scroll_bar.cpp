/*
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>
 * Copyright 2012-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/HaikuControlLook.cpp (commit
 * b1d497bb69), the part of HaikuControlLook that draws the scroll
 * bars, their buttons, thumbs and arrows, and the frame of a scroll view.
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
#include <libngui/text/text_system.hpp>

#include <array>
#include <cmath>

namespace ngui::look::details {

namespace {

// The knob of the thumb \a rect as engraved dots: one in its middle and, with
// room, one on each side.
void draw_knob_dots(gfx::Canvas& canvas, const gfx::Rect& rect,
                    const gfx::Color& light, const gfx::Color& dark,
                    layout::Orientation orientation) {
  const auto [left, top, right, bottom] = edge_pixels(rect);
  const bool is_horizontal = orientation == layout::Orientation::horizontal;
  const gfx::Point center{left + std::round((right - left) / 2),
                          top + std::round((bottom - top) / 2)};
  const gfx::Rect dot{center.x - 1, center.y - 1, center.x + 1, center.y + 1};
  const auto draw_at = [&](float along) {
    const gfx::Rect at = dot.offset_by_copy(is_horizontal ? along : 0.0F,
                                            is_horizontal ? 0.0F : along);
    fill_rect(canvas, at, dark);
    fill_rect(canvas, at.offset_by_copy(1, 1), light);
  };

  draw_at(0);
  const float middle = is_horizontal ? center.x : center.y;
  const float spacer = is_horizontal ? bottom - top : right - left;
  if ((is_horizontal ? left : top) + 3 < middle - spacer) {
    draw_at(-spacer);
  }
  if ((is_horizontal ? right : bottom) - 3 > middle + spacer) {
    draw_at(spacer);
  }
}

}  // namespace

void HaikuControlLook::draw_scroll_bar_border(
    DrawContext& context, gfx::Rect rect, const gfx::Color& base,
    ControlStateFlags flags, layout::Orientation orientation) const {
  draw_scroll_bar_frame(context.canvas, rect, tint_color(base, darken2_tint),
                        role_color(context, ColorRole::keyboard_navigation),
                        flags, orientation);
}

void HaikuControlLook::draw_scroll_bar_button(
    DrawContext& context, gfx::Rect rect, const gfx::Color& base,
    const gfx::Color& text, ControlStateFlags flags, ArrowDirection direction,
    layout::Orientation orientation, bool /* down*/) const {
  if (!has_pixels(rect)) {
    return;
  }

  const ClipScope clip(context.canvas, rect);
  const bool is_enabled = !flags.has(ControlState::disabled);
  draw_button_background(context, rect,
                         is_enabled ? base : tint_color(base, lighten1_tint),
                         flags, all_borders, orientation);
  rect.inset_by(-1, -1);
  draw_arrow_shape(context, rect,
                   is_enabled ? text : tint_color(text, lighten1_tint),
                   direction, flags, 1);
}

void HaikuControlLook::draw_scroll_bar_background(
    DrawContext& context, gfx::Rect& rect1, gfx::Rect& rect2,
    const gfx::Color& base, ControlStateFlags flags,
    layout::Orientation orientation) const {
  draw_scroll_bar_background(context, rect1, base, flags, orientation);
  draw_scroll_bar_background(context, rect2, base, flags, orientation);
}

void HaikuControlLook::draw_scroll_bar_background(
    DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
    ControlStateFlags flags, layout::Orientation orientation) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  const ClipScope clip(canvas, rect);

  const bool is_enabled = !flags.has(ControlState::disabled);
  const bool is_horizontal = orientation == layout::Orientation::horizontal;
  float& start = is_horizontal ? rect.x0 : rect.y0;
  float& end = is_horizontal ? rect.x1 : rect.y1;
  const auto draw_line = [&](bool at_start, const gfx::Color& color) {
    const auto [left, top, right, bottom] = edge_pixels(rect);
    if (is_horizontal) {
      const float x = at_start ? left : right;
      stroke_line(canvas, {x, top}, {x, bottom}, color);
    } else {
      const float y = at_start ? top : bottom;
      stroke_line(canvas, {left, y}, {right, y}, color);
    }
  };

  // dark lines at both ends, then a shadow after the first
  const float first_tint = is_enabled ? 1.1F : 0.9F;
  if (end - start > 1) {
    draw_line(true, tint_color(base, is_enabled ? darken3_tint : darken2_tint));
    start++;
  }
  if (end - start >= 1) {
    draw_line(false, tint_color(base, darken2_tint));
    end--;
  }
  if (end - start >= 1) {
    draw_line(true, tint_color(base, first_tint));
    start++;
  }
  // the arrows and the thumb come on top
  if (end - start >= 1) {
    fill_gradient(canvas, rect,
                  tinted_gradient(rect, base, first_tint,
                                  is_enabled ? 1.05F : 0.8F, orientation));
  }
}

void HaikuControlLook::draw_scroll_bar_thumb(DrawContext& context,
                                             gfx::Rect& rect,
                                             const gfx::Color& base,
                                             ControlStateFlags flags,
                                             layout::Orientation orientation,
                                             KnobStyle knob_style) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  const ClipScope clip(canvas, rect);

  gfx::Color knob_light{};
  gfx::Color knob_dark{};
  if (!flags.has(ControlState::disabled)) {
    const gfx::Color thumb = role_color(context, ColorRole::scroll_bar_thumb);
    knob_light = tint_color(thumb, lighten_max_tint);
    knob_dark = tint_color(thumb, 1.22F);
    draw_button_background(context, rect, thumb, {}, all_borders, orientation);
  } else {
    const gfx::Color light = tint_color(base, lighten_max_tint);
    const gfx::Color dark = tint_color(base, lighten1_tint);
    const gfx::Color face = tint_color(base, lighten2_tint);
    knob_light = tint_color(face, 1.06F);
    knob_dark = tint_color(knob_light, darken1_tint);

    const auto [left, top, right, bottom] = edge_pixels(rect);
    PixelLines lines;
    lines.add({left, bottom}, {left, top}, light);
    lines.add({left + 1, top}, {right, top}, light);
    lines.add({right, top + 1}, {right, bottom}, dark);
    lines.add({right - 1, bottom}, {left + 1, bottom}, dark);
    lines.draw(canvas);
    rect.inset_by(1, 1);
    fill_rect(canvas, rect, face);
  }

  if (knob_style == KnobStyle::dots) {
    draw_knob_dots(canvas, rect, knob_light, knob_dark, orientation);
  } else if (knob_style == KnobStyle::lines) {
    draw_knob_lines(canvas, rect, knob_light, knob_dark, orientation);
  }
}

float HaikuControlLook::scroll_bar_width(
    const text::TextSystem& text, layout::Orientation /* orientation*/) const {
  return scroll_bar_width_for(default_item_spacing(text));
}

void HaikuControlLook::draw_scroll_view_frame(
    DrawContext& context, gfx::Rect& rect, gfx::Rect vertical_scroll_bar_frame,
    gfx::Rect horizontal_scroll_bar_frame, const gfx::Color& base,
    BorderStyle border_style, ControlStateFlags flags,
    BorderFlags borders) const {
  const gfx::Color frame = tint_color(base, darken2_tint);
  draw_frames_of_scroll_view(
      context.canvas, rect, vertical_scroll_bar_frame,
      horizontal_scroll_bar_frame,
      {.base = base,
       .groove = edge_colors(base, flags),
       .view_frame = flags.has(ControlState::focused)
                         ? role_color(context, ColorRole::keyboard_navigation)
                         : frame,
       .bar_frame = frame},
      border_style, borders);
}

void HaikuControlLook::draw_arrow_shape(DrawContext& context, gfx::Rect& rect,
                                        const gfx::Color& base,
                                        ArrowDirection direction,
                                        ControlStateFlags flags,
                                        float tint) const {
  const float inset_x = (rect.width() - 1) / 3;
  const float inset_y = (rect.height() - 1) / 3;
  rect.inset_by(inset_x, inset_y);

  const auto [left, top, right, bottom] = edge_pixels(rect);
  const float middle_x = (left + right + 1) / 2;
  const float middle_y = (top + bottom + 1) / 2;
  // how far the tip lies from the open side
  const auto length_x = static_cast<float>((right - left) / 1.33);
  const auto length_y = static_cast<float>((bottom - top) / 1.33);

  std::array<gfx::Point, 3> arrow{};
  switch (direction) {
    case ArrowDirection::left:
      arrow = {
          {{right, top}, {right - length_x, middle_y}, {right, bottom + 1}}};
      break;
    case ArrowDirection::right:
      arrow = {{{left + 1, bottom + 1},
                {left + 1 + length_x, middle_y},
                {left + 1, top}}};
      break;
    case ArrowDirection::up:
      arrow = {
          {{left, bottom}, {middle_x, bottom - length_y}, {right + 1, bottom}}};
      break;
    case ArrowDirection::down:
      arrow = {{{left, top + 1},
                {middle_x, top + 1 + length_y},
                {right + 1, top + 1}}};
      break;
    case ArrowDirection::left_up:
      arrow = {{{left, bottom}, {left, top}, {right - 1, top}}};
      break;
    case ArrowDirection::right_up:
      arrow = {{{left + 1, top}, {right, top}, {right, bottom}}};
      break;
    case ArrowDirection::right_down:
      arrow = {{{right, top}, {right, bottom}, {left + 1, bottom}}};
      break;
    case ArrowDirection::left_down:
      arrow = {{{right - 1, bottom}, {left, bottom}, {left, top}}};
      break;
  }

  if (flags.has(ControlState::disabled)) {
    tint = (tint + no_tint + no_tint) / 3;
  }
  context.canvas.stroke_polyline(
      arrow, false,
      gfx::Paint{.color = tint_color(base, tint),
                 .stroke_width = std::ceil(inset_x / 2)});
}

}  // namespace ngui::look::details
