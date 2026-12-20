/*
 * Copyright 2003-2023 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/add-ons/control_look/BeControlLook/BeControlLook.cpp
 * (commit b1d497bb69), the part of BeControlLook that draws the sliders: bar,
 * thumb, triangle and hash marks.
 *
 * The rest of the class is in be_control_look.cpp, whose header lists the
 * changes to the original; each is marked with "NewGUI:" in the code.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      DarkWyrm, bpmagic@columbus.rr.com
 *      Marc Flerackers, mflerackers@androme.be
 *      François Revol, revol@free.fr
 *      John Scipione, jscipione@gmail.com
 *      Clemens Zeidler, haiku@clemens-zeidler.de
 */

#include <libngui/compat/private/bitmap.hpp>
#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/font.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/layout_utils.hpp>
#include <libngui/compat/private/point.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/compat/private/region.hpp>
#include <libngui/compat/private/string.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/be/private/be_control_look.hpp>
#include <libngui/look/control_look.hpp>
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

// Positions and colors of a slider's hash marks.
struct HashMarkLines {
  float start_pos;
  float factor;
  std::int32_t count;
  RgbColor dark_color;
  RgbColor light_color;
};

// Draws the hash marks above a horizontal or left of a vertical slider.
void draw_top_or_left_hash_marks(CompatView* view, const Rect& rect,
                                 const HashMarkLines& lines,
                                 layout::Orientation orientation) {
  view->begin_line_array(lines.count * 2);

  if (orientation == layout::Orientation::horizontal) {
    float pos = lines.start_pos;
    for (std::int32_t i = 0; i < lines.count; i++) {
      view->add_line(Point(pos, rect.top), Point(pos, rect.top + 4),
                     lines.dark_color);
      view->add_line(Point(pos + 1, rect.top), Point(pos + 1, rect.top + 4),
                     lines.light_color);

      pos += lines.factor;
    }
  } else {
    float pos = lines.start_pos;
    for (std::int32_t i = 0; i < lines.count; i++) {
      view->add_line(Point(rect.left, pos), Point(rect.left + 4, pos),
                     lines.dark_color);
      view->add_line(Point(rect.left, pos + 1), Point(rect.left + 4, pos + 1),
                     lines.light_color);

      pos += lines.factor;
    }
  }

  view->end_line_array();
}

// Draws the hash marks below a horizontal or right of a vertical slider.
void draw_bottom_or_right_hash_marks(CompatView* view, const Rect& rect,
                                     const HashMarkLines& lines,
                                     layout::Orientation orientation) {
  view->begin_line_array(lines.count * 2);

  if (orientation == layout::Orientation::horizontal) {
    float pos = lines.start_pos;
    for (std::int32_t i = 0; i < lines.count; i++) {
      view->add_line(Point(pos, rect.bottom - 4), Point(pos, rect.bottom),
                     lines.dark_color);
      view->add_line(Point(pos + 1, rect.bottom - 4),
                     Point(pos + 1, rect.bottom), lines.light_color);

      pos += lines.factor;
    }
  } else {
    float pos = lines.start_pos;
    for (std::int32_t i = 0; i < lines.count; i++) {
      view->add_line(Point(rect.right - 4, pos), Point(rect.right, pos),
                     lines.dark_color);
      view->add_line(Point(rect.right - 4, pos + 1), Point(rect.right, pos + 1),
                     lines.light_color);

      pos += lines.factor;
    }
  }

  view->end_line_array();
}

}  // namespace

RgbColor BeControlLook::slider_bar_color(const RgbColor& /* base*/) {
  // NewGUI: ui_color() without a view reads the palette of the caller.
  return tint_color(
      to_rgb_color(palette_.get(look::ColorRole::panel_background)),
      look::darken1_tint);
}

void BeControlLook::draw_slider_bar(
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

void BeControlLook::draw_slider_bar(CompatView* view, Rect rect,
                                    const Rect& update_rect,
                                    const RgbColor& base, RgbColor fill_color,
                                    look::ControlStateFlags /* flags*/,
                                    layout::Orientation /* orientation*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->set_high_color(fill_color);
  view->fill_rect(rect);

  const RgbColor lightenmax = tint_color(base, look::lighten_max_tint);
  const RgbColor darken1 = tint_color(base, look::darken1_tint);
  const RgbColor darken2 = tint_color(base, look::darken2_tint);
  const RgbColor darkenmax = tint_color(base, look::darken_max_tint);

  view->begin_line_array(9);

  view->add_line(Point(rect.left, rect.top), Point(rect.left + 1, rect.top),
                 darken1);
  view->add_line(Point(rect.left, rect.bottom),
                 Point(rect.left + 1, rect.bottom), darken1);
  view->add_line(Point(rect.right - 1, rect.top), Point(rect.right, rect.top),
                 darken1);

  view->add_line(Point(rect.left + 1, rect.top),
                 Point(rect.right - 1, rect.top), darken2);
  view->add_line(Point(rect.left, rect.bottom - 1),
                 Point(rect.left, rect.top + 1), darken2);

  view->add_line(Point(rect.left + 1, rect.bottom),
                 Point(rect.right, rect.bottom), lightenmax);
  view->add_line(Point(rect.right, rect.top + 1),
                 Point(rect.right, rect.bottom), lightenmax);

  rect.inset_by(1, 1);

  view->add_line(Point(rect.left, rect.top), Point(rect.left, rect.bottom),
                 darkenmax);
  view->add_line(Point(rect.left, rect.top), Point(rect.right, rect.top),
                 darkenmax);

  view->end_line_array();
}

void BeControlLook::draw_slider_thumb(CompatView* view, Rect& rect,
                                      const Rect& update_rect,
                                      const RgbColor& base,
                                      look::ControlStateFlags /* flags*/,
                                      layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  const RgbColor lighten2 = tint_color(base, look::lighten2_tint);
  const RgbColor dark = tint_color(base, 1.333F);    // 144
  const RgbColor darker = tint_color(base, 1.444F);  // 120
  const RgbColor darkenmax = tint_color(base, look::darken_max_tint);

  view->begin_line_array(14);

  // outline
  view->add_line(Point(rect.left, rect.bottom - 2),
                 Point(rect.left, rect.top + 1), darker);
  view->add_line(Point(rect.left + 1, rect.top),
                 Point(rect.right - 2, rect.top), darker);
  view->add_line(Point(rect.right, rect.top + 2),
                 Point(rect.right, rect.bottom - 1), darker);
  view->add_line(Point(rect.left + 2, rect.bottom),
                 Point(rect.right - 1, rect.bottom), darker);

  // first bevel
  rect.inset_by(1, 1);

  view->set_high_color(lighten2);
  view->fill_rect(rect);

  view->add_line(Point(rect.left, rect.bottom),
                 Point(rect.right - 1, rect.bottom), darkenmax);
  view->add_line(Point(rect.right, rect.bottom - 1),
                 Point(rect.right, rect.top), darkenmax);

  rect.inset_by(1, 1);

  // second bevel and center dots
  view->set_high_color(dark);
  view->add_line(Point(rect.left, rect.bottom), Point(rect.right, rect.bottom),
                 dark);
  view->add_line(Point(rect.right, rect.top), Point(rect.right, rect.bottom),
                 dark);

  // center dots
  const float h_center = rect.width() / 2;
  const float v_middle = rect.height() / 2;
  if (orientation == layout::Orientation::horizontal) {
    view->add_line(Point(rect.left + h_center, rect.top + 1),
                   Point(rect.left + h_center, rect.top + 1), dark);
    view->add_line(Point(rect.left + h_center, rect.top + 3),
                   Point(rect.left + h_center, rect.top + 3), dark);
    view->add_line(Point(rect.left + h_center, rect.top + 5),
                   Point(rect.left + h_center, rect.top + 5), dark);
  } else {
    view->add_line(Point(rect.left + 1, rect.top + v_middle),
                   Point(rect.left + 1, rect.top + v_middle), dark);
    view->add_line(Point(rect.left + 3, rect.top + v_middle),
                   Point(rect.left + 3, rect.top + v_middle), dark);
    view->add_line(Point(rect.left + 5, rect.top + v_middle - 1),
                   Point(rect.left + 5, rect.top + v_middle), dark);
  }

  view->add_line(Point(rect.right + 1, rect.bottom + 1),
                 Point(rect.right + 1, rect.bottom + 1), dark);

  rect.inset_by(1, 1);

  // third bevel
  view->add_line(Point(rect.left, rect.bottom), Point(rect.right, rect.bottom),
                 base);
  view->add_line(Point(rect.right, rect.top), Point(rect.right, rect.bottom),
                 base);

  view->end_line_array();
}

void BeControlLook::draw_slider_triangle(CompatView* view, Rect& rect,
                                         const Rect& update_rect,
                                         const RgbColor& base,
                                         look::ControlStateFlags flags,
                                         layout::Orientation orientation) {
  draw_slider_triangle(view, rect, update_rect, base, base, flags, orientation);
}

void BeControlLook::draw_slider_triangle(CompatView* view, Rect& rect,
                                         const Rect& update_rect,
                                         const RgbColor& base,
                                         const RgbColor& /* fill*/,
                                         look::ControlStateFlags /* flags*/,
                                         layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  const RgbColor lighten1 = tint_color(base, look::lighten1_tint);
  const RgbColor darken2 = tint_color(base, look::darken2_tint);
  const RgbColor darkenmax = tint_color(base, look::darken_max_tint);

  if (orientation == layout::Orientation::horizontal) {
    view->set_high_color(lighten1);
    view->fill_triangle(Point(rect.left, rect.bottom - 1),
                        Point(rect.left + 6, rect.top),
                        Point(rect.right, rect.bottom - 1));

    view->set_high_color(darkenmax);
    view->stroke_line(Point(rect.right, rect.bottom + 1),
                      Point(rect.left, rect.bottom + 1));
    view->stroke_line(Point(rect.right, rect.bottom),
                      Point(rect.left + 6, rect.top));

    view->set_high_color(darken2);
    view->stroke_line(Point(rect.right - 1, rect.bottom),
                      Point(rect.left, rect.bottom));
    view->stroke_line(Point(rect.left, rect.bottom),
                      Point(rect.left + 5, rect.top + 1));

    view->set_high_color(base);
    view->stroke_line(Point(rect.right - 2, rect.bottom - 1),
                      Point(rect.left + 3, rect.bottom - 1));
    view->stroke_line(Point(rect.right - 3, rect.bottom - 2),
                      Point(rect.left + 6, rect.top + 1));
  } else {
    view->set_high_color(lighten1);
    view->fill_triangle(Point(rect.left + 1, rect.top),
                        Point(rect.left + 7, rect.top + 6),
                        Point(rect.left + 1, rect.bottom));

    view->set_high_color(darkenmax);
    view->stroke_line(Point(rect.left, rect.top + 1),
                      Point(rect.left, rect.bottom));
    view->stroke_line(Point(rect.left + 1, rect.bottom),
                      Point(rect.left + 7, rect.top + 6));

    view->set_high_color(darken2);
    view->stroke_line(Point(rect.left, rect.top),
                      Point(rect.left, rect.bottom - 1));
    view->stroke_line(Point(rect.left + 1, rect.top),
                      Point(rect.left + 6, rect.top + 5));

    view->set_high_color(base);
    view->stroke_line(Point(rect.left + 1, rect.top + 2),
                      Point(rect.left + 1, rect.bottom - 1));
    view->stroke_line(Point(rect.left + 2, rect.bottom - 2),
                      Point(rect.left + 6, rect.top + 6));
  }
}

void BeControlLook::draw_slider_hash_marks(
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

  const HashMarkLines lines{.start_pos = start_pos,
                            .factor = factor,
                            .count = hash_mark_count,
                            .dark_color = dark_color,
                            .light_color = light_color};

  if (location == HashMarkLocation::top_or_left ||
      location == HashMarkLocation::both) {
    draw_top_or_left_hash_marks(view, rect, lines, orientation);
  }

  if ((location == HashMarkLocation::bottom_or_right ||
       location == HashMarkLocation::both)) {
    draw_bottom_or_right_hash_marks(view, rect, lines, orientation);
  }
}

}  // namespace ngui::compat
