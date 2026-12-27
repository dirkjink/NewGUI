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
// (commit b1d497bb69), the part of BeControlLook that draws the scroll bars:
// border, buttons, background, thumb and its knob, the frame of a scroll view
// and the arrow shape.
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
#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace ngui::look::details {

namespace {

// The background of a disabled scroll bar.
gfx::Color disabled_background(const gfx::Color& base) {
  // 239 + 1
  return one_lighter(tint_color(base, lighten2_tint));
}

// The background of a scroll bar, or of its part before or after the thumb:
// a shadow of two pixels at the left and the top, light at the other side of
// the bar. The part \a after the thumb has no shadow at its beginning, but a
// dark border.
void draw_track(gfx::Canvas& canvas, const gfx::Rect& rect,
                const gfx::Color& base, ControlStateFlags flags,
                layout::Orientation orientation, bool after) {
  if (!has_pixels(rect)) {
    return;
  }

  const ClipScope clip(canvas, rect);

  const bool is_enabled = !flags.has(ControlState::disabled);
  const bool is_vertical = orientation == layout::Orientation::vertical;

  // enabled: shadow = 184, background = 200; disabled: 240
  const gfx::Color shadow =
      is_enabled ? tint_color(base, darken1_tint) : disabled_background(base);
  const gfx::Color background =
      is_enabled ? tint_color(base, 1.074F) : disabled_background(base);
  // the outer one of the two pixels, 255 if disabled
  const gfx::Color outer_shadow =
      is_enabled ? shadow : tint_color(base, lighten_max_tint);

  gfx::Rect inside = rect;
  PixelLines lines;
  const auto add_left = [&](const gfx::Color& color) {
    const EdgePixels at = edge_pixels(inside);
    lines.add({at.left, at.top}, {at.left, at.bottom}, color);
    inside.x0++;
  };
  const auto add_top = [&](const gfx::Color& color) {
    const EdgePixels at = edge_pixels(inside);
    lines.add({at.left, at.top}, {at.right, at.top}, color);
    inside.y0++;
  };
  if (is_vertical) {
    add_left(outer_shadow);
    add_left(shadow);
    if (!after) {
      add_top(outer_shadow);
      add_top(shadow);
    }
    const EdgePixels at = edge_pixels(inside);
    lines.add({at.right, at.top}, {at.right, at.bottom}, to_8_bits(base));
    inside.x1--;
  } else {
    if (!after) {
      add_left(shadow);
      add_left(shadow);
    }
    add_top(after ? outer_shadow : shadow);
    add_top(shadow);
    const EdgePixels at = edge_pixels(inside);
    lines.add({at.left, at.bottom}, {at.right, at.bottom}, to_8_bits(base));
    inside.y1--;
  }
  lines.draw(canvas);

  fill_rect(canvas, inside, background);

  // draw the border at both ends last
  const gfx::Color border = tint_color(base, darken2_tint);  // 152
  const gfx::Color first_border =
      after ? tint_color(base, is_enabled ? darken4_tint : darken1_tint)
            : border;
  const auto [left, top, right, bottom] = edge_pixels(rect);
  PixelLines ends;
  if (is_vertical) {
    ends.add({left, top}, {right, top}, first_border);
    ends.add({left, bottom}, {right, bottom}, border);
  } else {
    ends.add({left, top}, {left, bottom}, first_border);
    ends.add({right, top}, {right, bottom}, border);
  }
  ends.draw(canvas);
}

// A dot of a thumb's knob around \a center.
void draw_knob_dot(gfx::Canvas& canvas, gfx::Point center,
                   const gfx::Color& dark, const gfx::Color& light) {
  const auto [x, y] = center;
  PixelLines lines;
  lines.add({x + 2, y - 2}, {x + 2, y + 2}, dark);
  lines.add({x + 2, y + 2}, {x - 2, y + 2}, dark);
  lines.add({x - 2, y + 1}, {x - 2, y - 1}, light);
  lines.add({x - 2, y - 1}, {x - 2, y + 1}, light);
  lines.draw(canvas);
}

// A line of a thumb's knob around \a center, across the bar.
void draw_knob_line(gfx::Canvas& canvas, gfx::Point center,
                    const gfx::Color& dark, const gfx::Color& light,
                    layout::Orientation orientation) {
  const auto [x, y] = center;
  PixelLines lines;
  if (orientation == layout::Orientation::horizontal) {
    lines.add({x, y + 3}, {x + 1, y + 3}, dark);
    lines.add({x + 1, y + 3}, {x + 1, y - 3}, dark);
    lines.add({x, y - 3}, {x - 1, y - 3}, light);
    lines.add({x - 1, y - 3}, {x - 1, y + 3}, light);
  } else {
    lines.add({x + 3, y}, {x + 3, y + 1}, dark);
    lines.add({x + 3, y + 1}, {x - 3, y + 1}, dark);
    lines.add({x - 3, y}, {x - 3, y - 1}, light);
    lines.add({x - 3, y - 1}, {x + 3, y - 1}, light);
  }
  lines.draw(canvas);
}

// The knob of the thumb \a rect: a dot or a line in its middle and, with room,
// one on each side.
void draw_knob(gfx::Canvas& canvas, const gfx::Rect& rect,
               const gfx::Color& base, layout::Orientation orientation,
               KnobStyle style) {
  const gfx::Color dark = tint_color(base, darken1_tint);
  const gfx::Color light = tint_color(base, lighten_max_tint);
  const bool is_horizontal = orientation == layout::Orientation::horizontal;
  const auto draw_at = [&](gfx::Point center) {
    if (style == KnobStyle::dots) {
      draw_knob_dot(canvas, center, dark, light);
    } else {
      draw_knob_line(canvas, center, dark, light, orientation);
    }
  };

  const auto [left, top, right, bottom] = edge_pixels(rect);
  const gfx::Point center{left + ((right - left) / 2),
                          top + ((bottom - top) / 2)};
  draw_at(center);

  // along the bar
  const float step = style == KnobStyle::dots ? 7.0F : 4.0F;
  const float middle = is_horizontal ? center.x : center.y;
  const float spacer = is_horizontal ? bottom - top : right - left;
  const float start = is_horizontal ? left : top;
  const float end = is_horizontal ? right : bottom;
  // Haiku asks for one pixel more below the lines of a vertical bar
  const float end_step =
      style == KnobStyle::lines && !is_horizontal ? step + 1 : step;
  const auto moved = [&](float by) {
    return is_horizontal ? gfx::Point{center.x + by, center.y}
                         : gfx::Point{center.x, center.y + by};
  };
  if (start + step < middle - spacer) {
    draw_at(moved(-step));
  }
  if (end - end_step > middle + spacer) {
    draw_at(moved(step));
  }
}

// The corners of an arrow that points to \a direction, for the arrows of the
// scroll bars and draw_arrow_shape().
using Triangle = std::array<gfx::Point, 3>;

Triangle moved_by(Triangle triangle, gfx::Point delta) {
  for (gfx::Point& corner : triangle) {
    corner = {corner.x + delta.x, corner.y + delta.y};
  }
  return triangle;
}

Triangle button_arrow(ArrowDirection direction) {
  switch (direction) {
    case ArrowDirection::left:
      return {{{3, 7}, {10, 4}, {10, 10}}};
    case ArrowDirection::up:
      return {{{4, 10}, {7, 3}, {10, 10}}};
    case ArrowDirection::down:
      return {{{4, 4}, {10, 4}, {7, 11}}};
    default:
      return {{{4, 10}, {4, 4}, {11, 7}}};
  }
}

Triangle arrow_shape(ArrowDirection direction) {
  switch (direction) {
    case ArrowDirection::left:
      return {{{4, 6}, {8, 2}, {8, 10}}};
    case ArrowDirection::up:
      return {{{6, 4}, {2, 8}, {10, 8}}};
    case ArrowDirection::down:
      return {{{2, 4}, {10, 4}, {6, 8}}};
    default:
      return {{{4, 2}, {4, 10}, {8, 6}}};
  }
}

// The arrow of draw_arrow_shape() in \a rect: where Haiku draws it, or, when
// it would reach out of \a rect there, in the middle and as large as fits;
// none when not even three pixels fit.
std::optional<Triangle> arrow_in(const gfx::Rect& rect,
                                 ArrowDirection direction) {
  const Triangle usual = moved_by(arrow_shape(direction), rect.left_top());
  if (std::ranges::all_of(usual, [&rect](const gfx::Point& corner) {
        return corner.x + 1 <= rect.x1 && corner.y + 1 <= rect.y1;
      })) {
    return usual;
  }

  const bool upright =
      direction == ArrowDirection::up || direction == ArrowDirection::down;
  // the open side is 2 * length + 1 pixels long, the tip length pixels away
  const float along = upright ? rect.width() : rect.height();
  const float across = upright ? rect.height() : rect.width();
  const float length =
      std::floor(std::min({4.0F, (along - 1) / 2, across - 1}));
  if (length < 1) {
    return std::nullopt;
  }
  const float side = std::floor((along - (2 * length) - 1) / 2);
  const float depth = std::floor((across - length - 1) / 2);
  const bool tip_first =
      direction == ArrowDirection::up || direction == ArrowDirection::left;
  const float open_at = tip_first ? depth + length : depth;
  const float tip_at = tip_first ? depth : depth + length;
  const auto corner = [&](float on_side, float on_depth) {
    return upright ? gfx::Point{rect.x0 + on_side, rect.y0 + on_depth}
                   : gfx::Point{rect.x0 + on_depth, rect.y0 + on_side};
  };
  return Triangle{corner(side, open_at), corner(side + (2 * length), open_at),
                  corner(side + length, tip_at)};
}

// The color of the frame around a scroll bar or a scroll view.
gfx::Color frame_color(const DrawContext& context, const gfx::Color& base,
                       ControlStateFlags flags) {
  return !flags.has(ControlState::disabled) && flags.has(ControlState::focused)
             ? role_color(context, ColorRole::keyboard_navigation)
             : tint_color(base, darken2_tint);
}

}  // namespace

float BeControlLook::scroll_bar_width(
    const text::TextSystem& text, layout::Orientation /* orientation*/) const {
  return scroll_bar_width_for(default_item_spacing(text));
}

void BeControlLook::draw_scroll_bar_border(
    DrawContext& context, gfx::Rect rect, const gfx::Color& base,
    ControlStateFlags flags, layout::Orientation /* orientation*/) const {
  if (!has_pixels(rect)) {
    return;
  }

  const ClipScope clip(context.canvas, rect);
  stroke_rect(context.canvas, rect, frame_color(context, base, flags));
}

void BeControlLook::draw_scroll_bar_button(DrawContext& context, gfx::Rect rect,
                                           const gfx::Color& base,
                                           const gfx::Color& /* text*/,
                                           ControlStateFlags flags,
                                           ArrowDirection direction,
                                           layout::Orientation /* orientation*/,
                                           bool down) const {
  gfx::Canvas& canvas = context.canvas;
  const bool is_enabled = !flags.has(ControlState::disabled);

  // border = 152, shine = 144/255, shadow = 208/184/192
  const gfx::Color shine = tint_color(base, down ? 1.333F : lighten_max_tint);
  float shadow_tint = 1.111F;
  if (is_enabled) {
    shadow_tint = down ? 1.037F : darken1_tint;
  }
  const gfx::Color shadow = tint_color(base, shadow_tint);

  const auto [left, top, right, bottom] = edge_pixels(rect);
  PixelLines frame;
  frame.add({left, top}, {left, bottom - 1}, shine);
  frame.add({left, top}, {right - 1, top}, shine);
  frame.add({right, top}, {right, bottom - 1}, shadow);
  frame.add({left, bottom}, {right, bottom}, shadow);
  frame.draw(canvas);

  // background = 176/216, disabled 240
  gfx::Color background = disabled_background(base);
  if (is_enabled) {
    background = down ? tint_color(base, 1.185F) : to_8_bits(base);
  }
  fill_rect(canvas, rect.inset_by_copy(1, 1), background);

  // draw button triangle
  // don't use draw_arrow_shape() because we use that to draw arrows differently
  // in menus and outline list view
  const Triangle arrow =
      moved_by(button_arrow(direction), {rect.x0 - 1, rect.y0 - 1});
  const auto draw_arrow = [&canvas](const Triangle& at, const gfx::Color& dark,
                                    const gfx::Color& light) {
    PixelLines lines;
    lines.add(at[1], at[2], dark);
    lines.add(at[0], at[2], dark);
    lines.add(at[0], at[1], light);
    lines.draw(canvas);
  };

  // white triangle offset by 1px, the triangle on top
  const gfx::Color white = tint_color(base, lighten_max_tint);
  draw_arrow(moved_by(arrow, {1, 1}), white, white);
  draw_arrow(arrow, tint_color(base, is_enabled ? darken3_tint : darken1_tint),
             tint_color(base, is_enabled ? darken2_tint : darken1_tint));
}

void BeControlLook::draw_scroll_bar_background(
    DrawContext& context, gfx::Rect& rect1, gfx::Rect& rect2,
    const gfx::Color& base, ControlStateFlags flags,
    layout::Orientation orientation) const {
  draw_track(context.canvas, rect1, base, flags, orientation, false);
  draw_track(context.canvas, rect2, base, flags, orientation, true);
}

void BeControlLook::draw_scroll_bar_background(
    DrawContext& context, gfx::Rect& rect, const gfx::Color& base,
    ControlStateFlags flags, layout::Orientation orientation) const {
  draw_track(context.canvas, rect, base, flags, orientation, false);
}

void BeControlLook::draw_scroll_bar_thumb(DrawContext& context, gfx::Rect& rect,
                                          const gfx::Color& base,
                                          ControlStateFlags flags,
                                          layout::Orientation orientation,
                                          KnobStyle knob_style) const {
  if (!has_pixels(rect)) {
    return;
  }

  gfx::Canvas& canvas = context.canvas;
  const ClipScope clip(canvas, rect);

  // shine = 255, background = 216, disabled 240
  const gfx::Color shine = tint_color(base, lighten_max_tint);
  const gfx::Color background = flags.has(ControlState::disabled)
                                    ? disabled_background(base)
                                    : to_8_bits(base);

  const auto [left, top, right, bottom] = edge_pixels(rect);
  PixelLines lines;
  lines.add({left, top}, {left, bottom}, shine);
  lines.add({left + 1, top}, {right, top}, shine);
  lines.draw(canvas);

  fill_rect(canvas, {rect.x0 + 1, rect.y0 + 1, rect.x1, rect.y1}, background);

  // undraw a pixel at the right top or the left bottom
  const gfx::Point pixel = orientation == layout::Orientation::vertical
                               ? gfx::Point{right - 1, top + 1}
                               : gfx::Point{left + 1, bottom - 1};
  stroke_line(canvas, pixel, pixel, to_8_bits(base));

  if (knob_style != KnobStyle::none) {
    draw_knob(canvas, rect, base, orientation, knob_style);
  }
}

void BeControlLook::draw_scroll_view_frame(
    DrawContext& context, gfx::Rect& rect,
    gfx::Rect /* vertical_scroll_bar_frame*/,
    gfx::Rect /* horizontal_scroll_bar_frame*/, const gfx::Color& base,
    BorderStyle /* border_style*/, ControlStateFlags flags,
    BorderFlags /* borders*/) const {
  const gfx::Color dark = tint_color(base, darken1_tint);
  const gfx::Color light = tint_color(base, lighten_max_tint);

  const auto [left, top, right, bottom] = edge_pixels(rect);
  PixelLines lines;
  lines.add({left, bottom}, {left, top}, dark);
  lines.add({left, top}, {right, top}, dark);
  lines.add({right, top}, {right, bottom}, light);
  lines.add({right, bottom}, {left, bottom}, light);
  lines.draw(context.canvas);

  rect.inset_by(1, 1);
  stroke_rect(context.canvas, rect, frame_color(context, base, flags));
}

void BeControlLook::draw_arrow_shape(DrawContext& context, gfx::Rect& rect,
                                     const gfx::Color& base,
                                     ArrowDirection direction,
                                     ControlStateFlags flags,
                                     float /* tint*/) const {
  if (!has_pixels(rect)) {
    return;
  }

  // NewGUI: within rect, as in the buttons of a low spinner (Haiku: always
  // the same size at the same place)
  const std::optional<Triangle> arrow = arrow_in(rect, direction);
  if (!arrow.has_value()) {
    return;
  }
  gfx::Color fill = tint_color(base, 1.074F);    // 200
  gfx::Color stroke = tint_color(base, 1.629F);  // 80
  if (flags.has(ControlState::disabled)) {
    // NewGUI: mixed with the face of a button, which in dark colors is much
    // lighter than the base (Haiku: the same as an enabled arrow)
    const gfx::Color face = tint_color(base, lighten1_tint);
    fill = disable_color(fill, face);
    stroke = disable_color(stroke, face);
  }
  fill_triangle(context.canvas, *arrow, fill);
  stroke_triangle(context.canvas, *arrow, stroke);
}

}  // namespace ngui::look::details
