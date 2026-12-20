/*
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>
 * Copyright 2012-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/HaikuControlLook.cpp (commit
 * b1d497bb69), the part of HaikuControlLook that draws the sliders: bar, thumb,
 * triangle and hash marks.
 *
 * The rest of the class is in haiku_control_look.cpp, whose header lists the
 * changes to the original; each is marked with "NewGUI:" in the code.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/compat/private/bitmap.hpp>
#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/font.hpp>
#include <libngui/compat/private/gradient.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/layout_utils.hpp>
#include <libngui/compat/private/point.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/compat/private/region.hpp>
#include <libngui/compat/private/shape.hpp>
#include <libngui/compat/private/string.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/haiku/private/haiku_control_look.hpp>
#include <libngui/look/haiku/private/haiku_control_look_constants.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace ngui::compat {

namespace {

// Draws the hash marks of a slider along its top or left edge.
void draw_top_or_left_hash_marks(CompatView* view, const Rect& rect,
                                 std::int32_t hash_mark_count, float start_pos,
                                 float factor, layout::Orientation orientation,
                                 const RgbColor& light_color,
                                 const RgbColor& dark_color) {
  view->begin_line_array(hash_mark_count * 2);

  if (orientation == layout::Orientation::horizontal) {
    float pos = start_pos;
    for (std::int32_t i = 0; i < hash_mark_count; i++) {
      view->add_line(Point(pos, rect.top), Point(pos, rect.top + 4),
                     dark_color);
      view->add_line(Point(pos + 1, rect.top), Point(pos + 1, rect.top + 4),
                     light_color);

      pos += factor;
    }
  } else {
    float pos = start_pos;
    for (std::int32_t i = 0; i < hash_mark_count; i++) {
      view->add_line(Point(rect.left, pos), Point(rect.left + 4, pos),
                     dark_color);
      view->add_line(Point(rect.left, pos + 1), Point(rect.left + 4, pos + 1),
                     light_color);

      pos += factor;
    }
  }

  view->end_line_array();
}

// Draws the hash marks of a slider along its bottom or right edge.
void draw_bottom_or_right_hash_marks(CompatView* view, const Rect& rect,
                                     std::int32_t hash_mark_count,
                                     float start_pos, float factor,
                                     layout::Orientation orientation,
                                     const RgbColor& light_color,
                                     const RgbColor& dark_color) {
  view->begin_line_array(hash_mark_count * 2);

  if (orientation == layout::Orientation::horizontal) {
    float pos = start_pos;
    for (std::int32_t i = 0; i < hash_mark_count; i++) {
      view->add_line(Point(pos, rect.bottom - 4), Point(pos, rect.bottom),
                     dark_color);
      view->add_line(Point(pos + 1, rect.bottom - 4),
                     Point(pos + 1, rect.bottom), light_color);

      pos += factor;
    }
  } else {
    float pos = start_pos;
    for (std::int32_t i = 0; i < hash_mark_count; i++) {
      view->add_line(Point(rect.right - 4, pos), Point(rect.right, pos),
                     dark_color);
      view->add_line(Point(rect.right - 4, pos + 1), Point(rect.right, pos + 1),
                     light_color);

      pos += factor;
    }
  }

  view->end_line_array();
}

}  // namespace

RgbColor HaikuControlLook::slider_bar_color(const RgbColor& /* base*/) {
  return tint_color(ui_color(look::ColorRole::panel_background),
                    look::darken1_tint);
}

void HaikuControlLook::draw_slider_bar(
    CompatView* view, Rect rect, const Rect& update_rect, const RgbColor& base,
    RgbColor left_fill_color, RgbColor right_fill_color, float slider_scale,
    look::ControlStateFlags flags, layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // separate the bar in two sides
  float slider_position = 0.0F;
  Rect left_bar_side = rect;
  Rect right_bar_side = rect;

  if (orientation == layout::Orientation::horizontal) {
    slider_position =
        std::floor(rect.left + 2 + ((rect.width() - 2) * slider_scale));
    left_bar_side.right = slider_position - 1;
    right_bar_side.left = slider_position;
  } else {
    // NOTE: position is reverse of coords
    slider_position = std::floor(static_cast<float>(
        rect.top + 2 + ((rect.height() - 2) * (1.0 - slider_scale))));
    left_bar_side.top = slider_position;
    right_bar_side.bottom = slider_position - 1;
  }

  view->push_state();
  view->clip_to_rect(left_bar_side);
  draw_slider_bar(view, rect, update_rect, base, left_fill_color, flags,
                  orientation);
  view->pop_state();

  view->push_state();
  view->clip_to_rect(right_bar_side);
  draw_slider_bar(view, rect, update_rect, base, right_fill_color, flags,
                  orientation);
  view->pop_state();
}

void HaikuControlLook::draw_slider_bar(CompatView* view, Rect rect,
                                       const Rect& update_rect,
                                       const RgbColor& base,
                                       RgbColor fill_color,
                                       look::ControlStateFlags flags,
                                       layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // separate the rect into corners
  Rect left_corner(rect);
  Rect right_corner(rect);
  Rect bar_rect(rect);

  if (orientation == layout::Orientation::horizontal) {
    left_corner.right = left_corner.left + left_corner.height();
    right_corner.left = right_corner.right - right_corner.height();
    bar_rect.left += std::ceil(bar_rect.height() / 2);
    bar_rect.right -= std::ceil(bar_rect.height() / 2);
  } else {
    left_corner.bottom = left_corner.top + left_corner.width();
    right_corner.top = right_corner.bottom - right_corner.width();
    bar_rect.top += std::ceil(bar_rect.width() / 2);
    bar_rect.bottom -= std::ceil(bar_rect.width() / 2);
  }

  // fill the background for the corners, exclude the middle bar for now
  view->push_state();
  view->clip_to_rect(rect);
  view->clip_to_inverse_rect(bar_rect);

  if (!flags.has(look::ControlState::blend_frame)) {
    view->set_high_color(base);
    view->fill_rect(rect);
  }

  // figure out the tints to be used
  float edge_light_tint = 0.0F;
  float edge_shadow_tint = 0.0F;
  float frame_light_tint = 0.0F;
  float frame_shadow_tint = 0.0F;
  float fill_light_tint = 0.0F;
  float fill_shadow_tint = 0.0F;
  std::uint8_t edge_light_alpha = 0;
  std::uint8_t edge_shadow_alpha = 0;
  std::uint8_t frame_light_alpha = 0;
  std::uint8_t frame_shadow_alpha = 0;

  if (flags.has(look::ControlState::disabled)) {
    edge_light_tint = 1.0;
    edge_shadow_tint = 1.0;
    frame_light_tint = 1.20F;
    frame_shadow_tint = 1.25;
    fill_light_tint = 0.9F;
    fill_shadow_tint = 1.05F;
    edge_light_alpha = 12;
    edge_shadow_alpha = 12;
    frame_light_alpha = 40;
    frame_shadow_alpha = 45;

    fill_color.red =
        static_cast<std::uint8_t>((fill_color.red * 0.4) + (base.red * 0.6));
    fill_color.green = static_cast<std::uint8_t>((fill_color.green * 0.4) +
                                                 (base.green * 0.6));
    fill_color.blue =
        static_cast<std::uint8_t>((fill_color.blue * 0.4) + (base.blue * 0.6));
  } else {
    edge_light_tint = 0.65F;
    edge_shadow_tint = 1.07F;
    frame_light_tint = 1.40F;
    frame_shadow_tint = 1.50;
    fill_light_tint = 0.8F;
    fill_shadow_tint = 1.1F;
    edge_light_alpha = 15;
    edge_shadow_alpha = 15;
    frame_light_alpha = 92;
    frame_shadow_alpha = 107;
  }

  RgbColor edge_light_color{};
  RgbColor edge_shadow_color{};
  RgbColor frame_light_color{};
  RgbColor frame_shadow_color{};
  const RgbColor fill_light_color = tint_color(fill_color, fill_light_tint);
  const RgbColor fill_shadow_color = tint_color(fill_color, fill_shadow_tint);

  const DrawingMode old_mode = view->drawing_mode();

  if (flags.has(look::ControlState::blend_frame)) {
    edge_light_color = RgbColor{
        .red = 255, .green = 255, .blue = 255, .alpha = edge_light_alpha};
    edge_shadow_color =
        RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = edge_shadow_alpha};
    frame_light_color =
        RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = frame_light_alpha};
    frame_shadow_color =
        RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = frame_shadow_alpha};

    view->set_drawing_mode(DrawingMode::alpha);
  } else {
    edge_light_color = tint_color(base, edge_light_tint);
    edge_shadow_color = tint_color(base, edge_shadow_tint);
    frame_light_color = tint_color(fill_color, frame_light_tint);
    frame_shadow_color = tint_color(fill_color, frame_shadow_tint);
  }

  if (orientation == layout::Orientation::horizontal) {
    draw_round_bar_corner(view, left_corner, update_rect, edge_light_color,
                          edge_shadow_color, frame_light_color,
                          frame_shadow_color, fill_light_color,
                          fill_shadow_color, 1.0, 1.0, 0.0, -1.0, orientation);

    draw_round_bar_corner(view, right_corner, update_rect, edge_light_color,
                          edge_shadow_color, frame_light_color,
                          frame_shadow_color, fill_light_color,
                          fill_shadow_color, 0.0, 1.0, -1.0, -1.0, orientation);
  } else {
    draw_round_bar_corner(view, left_corner, update_rect, edge_light_color,
                          edge_shadow_color, frame_light_color,
                          frame_shadow_color, fill_light_color,
                          fill_shadow_color, 1.0, 1.0, -1.0, 0.0, orientation);

    draw_round_bar_corner(view, right_corner, update_rect, edge_light_color,
                          edge_shadow_color, frame_light_color,
                          frame_shadow_color, fill_light_color,
                          fill_shadow_color, 1.0, 0.0, -1.0, -1.0, orientation);
  }

  view->pop_state();
  if (flags.has(look::ControlState::blend_frame)) {
    view->set_drawing_mode(DrawingMode::alpha);
  }

  view->begin_line_array(4);
  if (orientation == layout::Orientation::horizontal) {
    view->add_line(bar_rect.left_top(), bar_rect.right_top(),
                   edge_shadow_color);
    view->add_line(bar_rect.left_bottom(), bar_rect.right_bottom(),
                   edge_light_color);
    bar_rect.inset_by(0, 1);
    view->add_line(bar_rect.left_top(), bar_rect.right_top(),
                   frame_shadow_color);
    view->add_line(bar_rect.left_bottom(), bar_rect.right_bottom(),
                   frame_light_color);
    bar_rect.inset_by(0, 1);
  } else {
    view->add_line(bar_rect.left_top(), bar_rect.left_bottom(),
                   edge_shadow_color);
    view->add_line(bar_rect.right_top(), bar_rect.right_bottom(),
                   edge_light_color);
    bar_rect.inset_by(1, 0);
    view->add_line(bar_rect.left_top(), bar_rect.left_bottom(),
                   frame_shadow_color);
    view->add_line(bar_rect.right_top(), bar_rect.right_bottom(),
                   frame_light_color);
    bar_rect.inset_by(1, 0);
  }
  view->end_line_array();

  view->set_drawing_mode(old_mode);

  fill_gradient(view, bar_rect, fill_color, fill_shadow_tint, fill_light_tint,
                orientation);
}

void HaikuControlLook::draw_slider_thumb(CompatView* view, Rect& rect,
                                         const Rect& update_rect,
                                         const RgbColor& base,
                                         look::ControlStateFlags flags,
                                         layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // figure out frame color
  RgbColor frame_light_color{};
  RgbColor frame_shadow_color{};
  auto shadow_color = RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = 60};

  if (flags.has(look::ControlState::focused)) {
    // focused
    frame_light_color = ui_color(look::ColorRole::keyboard_navigation);
    frame_shadow_color = frame_light_color;
  } else {
    // figure out the tints to be used
    float frame_light_tint = 0.0F;
    float frame_shadow_tint = 0.0F;

    if (flags.has(look::ControlState::disabled)) {
      frame_light_tint = 1.30F;
      frame_shadow_tint = 1.35F;
      shadow_color.alpha = 30;
    } else {
      frame_light_tint = 1.6F;
      frame_shadow_tint = 1.65F;
    }

    frame_light_color = tint_color(base, frame_light_tint);
    frame_shadow_color = tint_color(base, frame_shadow_tint);
  }

  Rect original_rect(rect);
  rect.right--;
  rect.bottom--;

  view->push_state();

  draw_frame(view, rect, frame_light_color, frame_light_color,
             frame_shadow_color, frame_shadow_color);

  flags &= ~look::ControlStateFlags(look::ControlState::activated);
  draw_button_background(view, rect, update_rect, base, flags);

  // thumb shadow
  view->set_drawing_mode(DrawingMode::alpha);
  view->set_high_color(shadow_color);
  original_rect.left++;
  original_rect.top++;
  view->stroke_line(original_rect.left_bottom(), original_rect.right_bottom());
  original_rect.bottom--;
  view->stroke_line(original_rect.right_top(), original_rect.right_bottom());

  // thumb edge
  if (orientation == layout::Orientation::horizontal) {
    rect.inset_by(0, std::floor(rect.height() / 4));
    rect.left = std::floor((rect.left + rect.right) / 2);
    rect.right = rect.left + 1;
    shadow_color = tint_color(base, look::darken2_tint);
    shadow_color.alpha = 128;
    view->set_high_color(shadow_color);
    view->stroke_line(rect.left_top(), rect.left_bottom());
    RgbColor light_color = tint_color(base, look::lighten2_tint);
    light_color.alpha = 128;
    view->set_high_color(light_color);
    view->stroke_line(rect.right_top(), rect.right_bottom());
  } else {
    rect.inset_by(std::floor(rect.width() / 4), 0);
    rect.top = std::floor((rect.top + rect.bottom) / 2);
    rect.bottom = rect.top + 1;
    shadow_color = tint_color(base, look::darken2_tint);
    shadow_color.alpha = 128;
    view->set_high_color(shadow_color);
    view->stroke_line(rect.left_top(), rect.right_top());
    RgbColor light_color = tint_color(base, look::lighten2_tint);
    light_color.alpha = 128;
    view->set_high_color(light_color);
    view->stroke_line(rect.left_bottom(), rect.right_bottom());
  }

  view->pop_state();
}

void HaikuControlLook::draw_slider_triangle(CompatView* view, Rect& rect,
                                            const Rect& update_rect,
                                            const RgbColor& base,
                                            look::ControlStateFlags flags,
                                            layout::Orientation orientation) {
  draw_slider_triangle(view, rect, update_rect, base, base, flags, orientation);
}

void HaikuControlLook::draw_slider_triangle(CompatView* view, Rect& rect,
                                            const Rect& update_rect,
                                            const RgbColor& base,
                                            const RgbColor& fill,
                                            look::ControlStateFlags flags,
                                            layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // figure out frame color
  RgbColor frame_light_color{};
  RgbColor frame_shadow_color{};
  auto shadow_color = RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = 60};

  float top_tint = 0.49F;
  float middle_tint1 = 0.62F;
  float middle_tint2 = 0.76F;
  float bottom_tint = 0.90F;

  if (flags.has(look::ControlState::disabled)) {
    top_tint = (top_tint + look::no_tint) / 2;
    middle_tint1 = (middle_tint1 + look::no_tint) / 2;
    middle_tint2 = (middle_tint2 + look::no_tint) / 2;
    bottom_tint = (bottom_tint + look::no_tint) / 2;
  } else if (flags.has(look::ControlState::hover)) {
    top_tint *= hover_tint_factor;
    middle_tint1 *= hover_tint_factor;
    middle_tint2 *= hover_tint_factor;
    bottom_tint *= hover_tint_factor;
  }

  if (flags.has(look::ControlState::focused)) {
    // focused
    frame_light_color = ui_color(look::ColorRole::keyboard_navigation);
    frame_shadow_color = frame_light_color;
  } else {
    // figure out the tints to be used
    float frame_light_tint = 0.0F;
    float frame_shadow_tint = 0.0F;

    if (flags.has(look::ControlState::disabled)) {
      frame_light_tint = 1.30F;
      frame_shadow_tint = 1.35F;
      shadow_color.alpha = 30;
    } else {
      frame_light_tint = 1.6F;
      frame_shadow_tint = 1.65F;
    }

    frame_light_color = tint_color(base, frame_light_tint);
    frame_shadow_color = tint_color(base, frame_shadow_tint);
  }

  // make room for the shadow
  rect.right--;
  rect.bottom--;

  view->push_state();

  const CompatViewFlags view_flags = view->flags();
  view->set_flags(view_flags | CompatViewFlag::subpixel_precise);
  view->set_line_mode(gfx::Paint::Cap::round, gfx::Paint::Join::round);

  const float centerh = (rect.left + rect.right) / 2;
  const float centerv = (rect.top + rect.bottom) / 2;

  Shape shape;
  if (orientation == layout::Orientation::horizontal) {
    shape.move_to(Point(rect.left + 0.5F, rect.bottom + 0.5F));
    shape.line_to(Point(rect.right + 0.5F, rect.bottom + 0.5F));
    shape.line_to(Point(rect.right + 0.5F, rect.bottom - 1 + 0.5F));
    shape.line_to(Point(centerh + 0.5F, rect.top + 0.5F));
    shape.line_to(Point(rect.left + 0.5F, rect.bottom - 1 + 0.5F));
  } else {
    shape.move_to(Point(rect.right + 0.5F, rect.top + 0.5F));
    shape.line_to(Point(rect.right + 0.5F, rect.bottom + 0.5F));
    shape.line_to(Point(rect.right - 1 + 0.5F, rect.bottom + 0.5F));
    shape.line_to(Point(rect.left + 0.5F, centerv + 0.5F));
    shape.line_to(Point(rect.right - 1 + 0.5F, rect.top + 0.5F));
  }
  shape.close();

  view->move_pen_to(Point(1, 1));

  view->set_drawing_mode(DrawingMode::alpha);
  view->set_high_color(shadow_color);
  view->stroke_shape(&shape);

  view->move_pen_to(origin);

  view->set_drawing_mode(DrawingMode::copy);
  view->set_high_color(frame_light_color);
  view->stroke_shape(&shape);

  rect.inset_by(1, 1);
  shape.clear();
  if (orientation == layout::Orientation::horizontal) {
    shape.move_to(Point(rect.left, rect.bottom + 1));
    shape.line_to(Point(rect.right + 1, rect.bottom + 1));
    shape.line_to(Point(centerh + 0.5F, rect.top));
  } else {
    shape.move_to(Point(rect.right + 1, rect.top));
    shape.line_to(Point(rect.right + 1, rect.bottom + 1));
    shape.line_to(Point(rect.left, centerv + 0.5F));
  }
  shape.close();

  GradientLinear gradient;
  if (flags.has(look::ControlState::disabled)) {
    make_gradient(gradient, rect, fill, top_tint, bottom_tint);
  } else {
    make_glossy_gradient(gradient, rect, fill, top_tint, middle_tint1,
                         middle_tint2, bottom_tint);
  }

  view->fill_shape(&shape, gradient);

  view->set_flags(view_flags);
  view->pop_state();
}

void HaikuControlLook::draw_slider_hash_marks(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    std::int32_t count, HashMarkLocation location,
    look::ControlStateFlags flags, layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  RgbColor light_color{};
  RgbColor dark_color{};

  if (flags.has(look::ControlState::disabled)) {
    light_color = tint_color(base, 0.9F);
    dark_color = tint_color(base, 1.07F);
  } else {
    light_color = tint_color(base, 0.8F);
    dark_color = tint_color(base, 1.14F);
  }

  const std::int32_t hash_mark_count = std::max<std::int32_t>(count, 2);
  // draw at least two hash marks at min/max if there are any (Haiku: if
  // fHashMarks != B_HASH_MARKS_NONE)
  float factor = 0.0F;
  float start_pos = 0.0F;
  if (orientation == layout::Orientation::horizontal) {
    factor = (rect.width() - 2) / static_cast<float>(hash_mark_count - 1);
    start_pos = rect.left + 1;
  } else {
    factor = (rect.height() - 2) / static_cast<float>(hash_mark_count - 1);
    start_pos = rect.top + 1;
  }

  if (location == HashMarkLocation::top_or_left ||
      location == HashMarkLocation::both) {
    draw_top_or_left_hash_marks(view, rect, hash_mark_count, start_pos, factor,
                                orientation, light_color, dark_color);
  }

  if ((location == HashMarkLocation::bottom_or_right ||
       location == HashMarkLocation::both)) {
    draw_bottom_or_right_hash_marks(view, rect, hash_mark_count, start_pos,
                                    factor, orientation, light_color,
                                    dark_color);
  }
}

void HaikuControlLook::draw_round_bar_corner(
    CompatView* view, Rect& rect, const Rect& update_rect,
    const RgbColor& edge_light_color, const RgbColor& edge_shadow_color,
    const RgbColor& frame_light_color, const RgbColor& frame_shadow_color,
    const RgbColor& fill_light_color, const RgbColor& fill_shadow_color,
    float left_inset, float top_inset, float right_inset, float bottom_inset,
    layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  GradientLinear gradient;
  gradient.add_color(edge_shadow_color, 0);
  gradient.add_color(edge_light_color, 255);
  gradient.set_start(rect.left_top());
  if (orientation == layout::Orientation::horizontal) {
    gradient.set_end(rect.left_bottom());
  } else {
    gradient.set_end(rect.right_top());
  }

  view->fill_ellipse(rect, gradient);

  rect.left += left_inset;
  rect.top += top_inset;
  rect.right += right_inset;
  rect.bottom += bottom_inset;

  gradient.make_empty();
  gradient.add_color(frame_shadow_color, 0);
  gradient.add_color(frame_light_color, 255);
  gradient.set_start(rect.left_top());
  if (orientation == layout::Orientation::horizontal) {
    gradient.set_end(rect.left_bottom());
  } else {
    gradient.set_end(rect.right_top());
  }

  view->fill_ellipse(rect, gradient);

  rect.left += left_inset;
  rect.top += top_inset;
  rect.right += right_inset;
  rect.bottom += bottom_inset;

  gradient.make_empty();
  gradient.add_color(fill_shadow_color, 0);
  gradient.add_color(fill_light_color, 255);
  gradient.set_start(rect.left_top());
  if (orientation == layout::Orientation::horizontal) {
    gradient.set_end(rect.left_bottom());
  } else {
    gradient.set_end(rect.right_top());
  }

  view->fill_ellipse(rect, gradient);
}

}  // namespace ngui::compat
