/*
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>
 * Copyright 2012-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/HaikuControlLook.cpp (commit
 * b1d497bb69), the part of HaikuControlLook that draws the scroll bars: border,
 * buttons, background, thumb and its knob, the frame of a scroll view and the
 * arrow shape.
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

// Draws the dots of the knob on a scroll bar thumb.
void draw_scroll_bar_knob_dots(CompatView* view, const Rect& rect,
                               layout::Orientation orientation,
                               const RgbColor& knob_light,
                               const RgbColor& knob_dark) {
  const float hcenter = rect.left + std::round(rect.width() / 2);
  const float vmiddle = rect.top + std::round(rect.height() / 2);
  const Rect knob(hcenter - 1, vmiddle - 1, hcenter, vmiddle);

  if (orientation == layout::Orientation::horizontal) {
    view->set_high_color(knob_dark);
    view->fill_rect(knob);
    view->set_high_color(knob_light);
    view->fill_rect(knob.offset_by_copy(1, 1));

    const float spacer = rect.height();

    if (rect.left + 3 < hcenter - spacer) {
      view->set_high_color(knob_dark);
      view->fill_rect(knob.offset_by_copy(-spacer, 0));
      view->set_high_color(knob_light);
      view->fill_rect(knob.offset_by_copy(-spacer + 1, 1));
    }

    if (rect.right - 3 > hcenter + spacer) {
      view->set_high_color(knob_dark);
      view->fill_rect(knob.offset_by_copy(spacer, 0));
      view->set_high_color(knob_light);
      view->fill_rect(knob.offset_by_copy(spacer + 1, 1));
    }
  } else {
    // B_VERTICAL
    view->set_high_color(knob_dark);
    view->fill_rect(knob);
    view->set_high_color(knob_light);
    view->fill_rect(knob.offset_by_copy(1, 1));

    const float spacer = rect.width();

    if (rect.top + 3 < vmiddle - spacer) {
      view->set_high_color(knob_dark);
      view->fill_rect(knob.offset_by_copy(0, -spacer));
      view->set_high_color(knob_light);
      view->fill_rect(knob.offset_by_copy(1, -spacer + 1));
    }

    if (rect.bottom - 3 > vmiddle + spacer) {
      view->set_high_color(knob_dark);
      view->fill_rect(knob.offset_by_copy(0, spacer));
      view->set_high_color(knob_light);
      view->fill_rect(knob.offset_by_copy(1, spacer + 1));
    }
  }
}

// Draws the lines of the knob on a scroll bar thumb.
void draw_scroll_bar_knob_lines(CompatView* view, const Rect& rect,
                                layout::Orientation orientation,
                                const RgbColor& knob_light,
                                const RgbColor& knob_dark) {
  if (orientation == layout::Orientation::horizontal) {
    const float middle = rect.width() / 2;

    view->begin_line_array(6);
    view->add_line(Point(rect.left + middle - 3, rect.top + 2),
                   Point(rect.left + middle - 3, rect.bottom - 2), knob_dark);
    view->add_line(Point(rect.left + middle, rect.top + 2),
                   Point(rect.left + middle, rect.bottom - 2), knob_dark);
    view->add_line(Point(rect.left + middle + 3, rect.top + 2),
                   Point(rect.left + middle + 3, rect.bottom - 2), knob_dark);
    view->add_line(Point(rect.left + middle - 2, rect.top + 2),
                   Point(rect.left + middle - 2, rect.bottom - 2), knob_light);
    view->add_line(Point(rect.left + middle + 1, rect.top + 2),
                   Point(rect.left + middle + 1, rect.bottom - 2), knob_light);
    view->add_line(Point(rect.left + middle + 4, rect.top + 2),
                   Point(rect.left + middle + 4, rect.bottom - 2), knob_light);
    view->end_line_array();
  } else {
    // B_VERTICAL
    const float middle = rect.height() / 2;

    view->begin_line_array(6);
    view->add_line(Point(rect.left + 2, rect.top + middle - 3),
                   Point(rect.right - 2, rect.top + middle - 3), knob_dark);
    view->add_line(Point(rect.left + 2, rect.top + middle),
                   Point(rect.right - 2, rect.top + middle), knob_dark);
    view->add_line(Point(rect.left + 2, rect.top + middle + 3),
                   Point(rect.right - 2, rect.top + middle + 3), knob_dark);
    view->add_line(Point(rect.left + 2, rect.top + middle - 2),
                   Point(rect.right - 2, rect.top + middle - 2), knob_light);
    view->add_line(Point(rect.left + 2, rect.top + middle + 1),
                   Point(rect.right - 2, rect.top + middle + 1), knob_light);
    view->add_line(Point(rect.left + 2, rect.top + middle + 4),
                   Point(rect.right - 2, rect.top + middle + 4), knob_light);
    view->end_line_array();
  }
}

}  // namespace

void HaikuControlLook::draw_scroll_bar_border(CompatView* view, Rect rect,
                                              const Rect& update_rect,
                                              const RgbColor& base,
                                              look::ControlStateFlags flags,
                                              layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->push_state();

  // set clipping constraints to rect
  view->clip_to_rect(rect);

  const bool is_enabled = !flags.has(look::ControlState::disabled);
  const bool is_focused = flags.has(look::ControlState::focused);

  view->set_high_color(tint_color(base, look::darken2_tint));

  // stroke a line around the entire scrollbar
  // take care of border highlighting, scroll target is focus view
  if (is_enabled && is_focused) {
    const RgbColor border_color = view->high_color();
    const RgbColor highlight_color =
        ui_color(look::ColorRole::keyboard_navigation);

    view->begin_line_array(4);

    view->add_line(Point(rect.left + 1, rect.bottom),
                   Point(rect.right, rect.bottom), border_color);
    view->add_line(Point(rect.right, rect.top + 1),
                   Point(rect.right, rect.bottom - 1), border_color);

    if (orientation == layout::Orientation::horizontal) {
      view->add_line(Point(rect.left, rect.top + 1),
                     Point(rect.left, rect.bottom), border_color);
    } else {
      view->add_line(Point(rect.left, rect.top), Point(rect.left, rect.bottom),
                     highlight_color);
    }

    if (orientation == layout::Orientation::horizontal) {
      view->add_line(Point(rect.left, rect.top), Point(rect.right, rect.top),
                     highlight_color);
    } else {
      view->add_line(Point(rect.left + 1, rect.top),
                     Point(rect.right, rect.top), border_color);
    }

    view->end_line_array();
  } else {
    view->stroke_rect(rect);
  }

  view->pop_state();
}

void HaikuControlLook::draw_scroll_bar_button(
    CompatView* view, Rect rect, const Rect& update_rect, const RgbColor& base,
    const RgbColor& text, look::ControlStateFlags flags,
    look::ArrowDirection direction, layout::Orientation orientation,
    bool /* down*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->push_state();

  // clip to button
  view->clip_to_rect(rect);

  const bool is_enabled = !flags.has(look::ControlState::disabled);

  const RgbColor button_color =
      is_enabled ? base : tint_color(base, look::lighten1_tint);
  draw_button_background(view, rect, update_rect, button_color, flags,
                         look::all_borders, orientation);

  rect.inset_by(-1, -1);
  const RgbColor text_color =
      is_enabled ? text : tint_color(text, look::lighten1_tint);
  draw_arrow_shape(view, rect, update_rect, text_color, direction, flags, 1);

  // revert clipping constraints
  view->pop_state();
}

void HaikuControlLook::draw_scroll_bar_background(
    CompatView* view, Rect& rect1, Rect& rect2, const Rect& update_rect,
    const RgbColor& base, look::ControlStateFlags flags,
    layout::Orientation orientation) {
  draw_scroll_bar_background(view, rect1, update_rect, base, flags,
                             orientation);
  draw_scroll_bar_background(view, rect2, update_rect, base, flags,
                             orientation);
}

void HaikuControlLook::draw_scroll_bar_background(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    look::ControlStateFlags flags, layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->push_state();

  // set clipping constraints to rect
  view->clip_to_rect(rect);

  const bool is_enabled = !flags.has(look::ControlState::disabled);

  // fill background, we'll draw arrows and thumb on top
  view->set_drawing_mode(DrawingMode::copy);

  float gradient1_tint = 0.0F;
  float gradient2_tint = 0.0F;
  float dark_edge1_tint = 0.0F;
  float dark_edge2_tint = 0.0F;
  float shadow_tint = 0.0F;

  if (is_enabled) {
    gradient1_tint = 1.10F;
    gradient2_tint = 1.05F;
    dark_edge1_tint = look::darken3_tint;
    dark_edge2_tint = look::darken2_tint;
    shadow_tint = gradient1_tint;
  } else {
    gradient1_tint = 0.9F;
    gradient2_tint = 0.8F;
    dark_edge1_tint = look::darken2_tint;
    dark_edge2_tint = look::darken2_tint;
    shadow_tint = gradient1_tint;
  }

  const RgbColor dark_edge1 = tint_color(base, dark_edge1_tint);
  const RgbColor dark_edge2 = tint_color(base, dark_edge2_tint);
  const RgbColor shadow = tint_color(base, shadow_tint);

  if (orientation == layout::Orientation::horizontal) {
    // dark vertical line on left edge
    if (rect.width() > 0) {
      view->set_high_color(dark_edge1);
      view->stroke_line(rect.left_top(), rect.left_bottom());
      rect.left++;
    }
    // dark vertical line on right edge
    if (rect.width() >= 0) {
      view->set_high_color(dark_edge2);
      view->stroke_line(rect.right_top(), rect.right_bottom());
      rect.right--;
    }
    // vertical shadow line after left edge
    if (rect.width() >= 0) {
      view->set_high_color(shadow);
      view->stroke_line(rect.left_top(), rect.left_bottom());
      rect.left++;
    }
    // fill
    if (rect.width() >= 0) {
      fill_gradient(view, rect, base, gradient1_tint, gradient2_tint,
                    orientation);
    }
  } else {
    // dark vertical line on top edge
    if (rect.height() > 0) {
      view->set_high_color(dark_edge1);
      view->stroke_line(rect.left_top(), rect.right_top());
      rect.top++;
    }
    // dark vertical line on bottom edge
    if (rect.height() >= 0) {
      view->set_high_color(dark_edge2);
      view->stroke_line(rect.left_bottom(), rect.right_bottom());
      rect.bottom--;
    }
    // horizontal shadow line after top edge
    if (rect.height() >= 0) {
      view->set_high_color(shadow);
      view->stroke_line(rect.left_top(), rect.right_top());
      rect.top++;
    }
    // fill
    if (rect.height() >= 0) {
      fill_gradient(view, rect, base, gradient1_tint, gradient2_tint,
                    orientation);
    }
  }

  view->pop_state();
}

void HaikuControlLook::draw_scroll_bar_thumb(CompatView* view, Rect& rect,
                                             const Rect& update_rect,
                                             const RgbColor& base,
                                             look::ControlStateFlags flags,
                                             layout::Orientation orientation,
                                             look::KnobStyle knob_style) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->push_state();

  // set clipping constraints to rect
  view->clip_to_rect(rect);

  // flags
  const bool is_enabled = !flags.has(look::ControlState::disabled);

  // colors
  const RgbColor thumb_color = ui_color(look::ColorRole::scroll_bar_thumb);
  const float bg_tint = 1.06F;

  RgbColor light{};
  RgbColor dark{};
  RgbColor dark1{};
  RgbColor dark2{};
  if (is_enabled) {
    light = tint_color(base, look::lighten_max_tint);
    dark = tint_color(base, look::darken3_tint);
    dark1 = tint_color(base, look::darken1_tint);
    dark2 = tint_color(base, look::darken2_tint);
  } else {
    light = tint_color(base, look::lighten_max_tint);
    dark = tint_color(base, look::darken2_tint);
    dark1 = tint_color(base, look::lighten2_tint);
    dark2 = tint_color(base, look::lighten1_tint);
  }

  // draw thumb over background
  view->set_drawing_mode(DrawingMode::over);
  view->set_high_color(dark1);

  // draw scroll thumb
  if (is_enabled) {
    // fill the clickable surface of the thumb
    draw_button_background(view, rect, update_rect, thumb_color, {},
                           look::all_borders, orientation);
  } else {
    // thumb bevel
    view->begin_line_array(4);
    view->add_line(Point(rect.left, rect.bottom), Point(rect.left, rect.top),
                   light);
    view->add_line(Point(rect.left + 1, rect.top), Point(rect.right, rect.top),
                   light);
    view->add_line(Point(rect.right, rect.top + 1),
                   Point(rect.right, rect.bottom), dark2);
    view->add_line(Point(rect.right - 1, rect.bottom),
                   Point(rect.left + 1, rect.bottom), dark2);
    view->end_line_array();

    // thumb fill
    rect.inset_by(1, 1);
    view->set_high_color(dark1);
    view->fill_rect(rect);
  }

  // draw knob style
  if (knob_style != look::KnobStyle::none) {
    const RgbColor knob_light =
        is_enabled ? tint_color(thumb_color, look::lighten_max_tint)
                   : tint_color(dark1, bg_tint);
    const RgbColor knob_dark = is_enabled
                                   ? tint_color(thumb_color, 1.22F)
                                   : tint_color(knob_light, look::darken1_tint);

    if (knob_style == look::KnobStyle::dots) {
      // draw dots on the scroll bar thumb
      draw_scroll_bar_knob_dots(view, rect, orientation, knob_light, knob_dark);
    } else if (knob_style == look::KnobStyle::lines) {
      // draw lines on the scroll bar thumb
      draw_scroll_bar_knob_lines(view, rect, orientation, knob_light,
                                 knob_dark);
    }
  }

  view->pop_state();
}

void HaikuControlLook::draw_scroll_view_frame(
    CompatView* view, Rect& rect, const Rect& /* updateRect*/,
    Rect vertical_scroll_bar_frame, Rect horizontal_scroll_bar_frame,
    const RgbColor& base, BorderStyle border_style,
    look::ControlStateFlags flags, look::BorderFlags requested_borders) {
  // calculate scroll corner rect before messing with the "rect"
  Rect scroll_corner_fill_rect(rect.right, rect.bottom, rect.right,
                               rect.bottom);

  if (horizontal_scroll_bar_frame.is_valid()) {
    scroll_corner_fill_rect.left = horizontal_scroll_bar_frame.right + 1;
  }

  if (vertical_scroll_bar_frame.is_valid()) {
    scroll_corner_fill_rect.top = vertical_scroll_bar_frame.bottom + 1;
  }

  if (border_style == BorderStyle::none) {
    if (scroll_corner_fill_rect.is_valid()) {
      view->set_high_color(base);
      view->fill_rect(scroll_corner_fill_rect);
    }
    return;
  }

  const bool exclude_scroll_corner = border_style == BorderStyle::fancy &&
                                     horizontal_scroll_bar_frame.is_valid() &&
                                     vertical_scroll_bar_frame.is_valid();

  look::BorderFlags borders = requested_borders;
  if (exclude_scroll_corner) {
    rect.bottom = horizontal_scroll_bar_frame.top;
    rect.right = vertical_scroll_bar_frame.left;
    borders &= ~look::BorderFlags(look::Border::right | look::Border::bottom);
  }

  const RgbColor scrollbar_frame_color = tint_color(base, look::darken2_tint);

  if (border_style == BorderStyle::fancy) {
    draw_outer_resessed_frame(view, rect, base, flags, borders);
  }

  if (flags.has(look::ControlState::focused)) {
    const RgbColor focus_color = ui_color(look::ColorRole::keyboard_navigation);
    draw_frame(view, rect, focus_color, focus_color, focus_color, focus_color,
               borders);
  } else {
    draw_frame(view, rect, scrollbar_frame_color, scrollbar_frame_color,
               scrollbar_frame_color, scrollbar_frame_color, borders);
  }

  if (exclude_scroll_corner) {
    horizontal_scroll_bar_frame.inset_by(-1, -1);
    // do not overdraw the top edge
    horizontal_scroll_bar_frame.top += 2;
    borders = requested_borders;
    borders &= ~look::BorderFlags(look::Border::top);
    draw_outer_resessed_frame(view, horizontal_scroll_bar_frame, base, flags,
                              borders);
    draw_frame(view, horizontal_scroll_bar_frame, scrollbar_frame_color,
               scrollbar_frame_color, scrollbar_frame_color,
               scrollbar_frame_color, borders);

    vertical_scroll_bar_frame.inset_by(-1, -1);
    // do not overdraw the left edge
    vertical_scroll_bar_frame.left += 2;
    borders = requested_borders;
    borders &= ~look::BorderFlags(look::Border::left);
    draw_outer_resessed_frame(view, vertical_scroll_bar_frame, base, flags,
                              borders);
    draw_frame(view, vertical_scroll_bar_frame, scrollbar_frame_color,
               scrollbar_frame_color, scrollbar_frame_color,
               scrollbar_frame_color, borders);

    // exclude recessed frame
    scroll_corner_fill_rect.top++;
    scroll_corner_fill_rect.left++;
  }

  if (scroll_corner_fill_rect.is_valid()) {
    view->set_high_color(base);
    view->fill_rect(scroll_corner_fill_rect);
  }
}

void HaikuControlLook::draw_arrow_shape(CompatView* view, Rect& rect,
                                        const Rect& /* updateRect*/,
                                        const RgbColor& base,
                                        look::ArrowDirection direction,
                                        look::ControlStateFlags flags,
                                        float tint) {
  Point tri1;
  Point tri2;
  Point tri3;
  const float h_inset = rect.width() / 3;
  const float v_inset = rect.height() / 3;
  rect.inset_by(h_inset, v_inset);

  switch (direction) {
    case look::ArrowDirection::left:
      tri1.set(rect.right, rect.top);
      tri2.set(static_cast<float>(rect.right - (rect.width() / 1.33)),
               (rect.top + rect.bottom + 1) / 2);
      tri3.set(rect.right, rect.bottom + 1);
      break;
    case look::ArrowDirection::right:
      tri1.set(rect.left + 1, rect.bottom + 1);
      tri2.set(static_cast<float>(rect.left + 1 + (rect.width() / 1.33)),
               (rect.top + rect.bottom + 1) / 2);
      tri3.set(rect.left + 1, rect.top);
      break;
    case look::ArrowDirection::up:
      tri1.set(rect.left, rect.bottom);
      tri2.set((rect.left + rect.right + 1) / 2,
               static_cast<float>(rect.bottom - (rect.height() / 1.33)));
      tri3.set(rect.right + 1, rect.bottom);
      break;
    case look::ArrowDirection::down:
    default:
      tri1.set(rect.left, rect.top + 1);
      tri2.set((rect.left + rect.right + 1) / 2,
               static_cast<float>(rect.top + 1 + (rect.height() / 1.33)));
      tri3.set(rect.right + 1, rect.top + 1);
      break;
    case look::ArrowDirection::left_up:
      tri1.set(rect.left, rect.bottom);
      tri2.set(rect.left, rect.top);
      tri3.set(rect.right - 1, rect.top);
      break;
    case look::ArrowDirection::right_up:
      tri1.set(rect.left + 1, rect.top);
      tri2.set(rect.right, rect.top);
      tri3.set(rect.right, rect.bottom);
      break;
    case look::ArrowDirection::right_down:
      tri1.set(rect.right, rect.top);
      tri2.set(rect.right, rect.bottom);
      tri3.set(rect.left + 1, rect.bottom);
      break;
    case look::ArrowDirection::left_down:
      tri1.set(rect.right - 1, rect.bottom);
      tri2.set(rect.left, rect.bottom);
      tri3.set(rect.left, rect.top);
      break;
  }

  Shape arrow_shape;
  arrow_shape.move_to(tri1);
  arrow_shape.line_to(tri2);
  arrow_shape.line_to(tri3);

  if (flags.has(look::ControlState::disabled)) {
    tint = (tint + look::no_tint + look::no_tint) / 3;
  }

  view->set_high_color(tint_color(base, tint));

  const float pen_size = view->pen_size();
  const DrawingMode mode = view->drawing_mode();

  view->move_pen_to(Point(0, 0));

  view->set_pen_size(std::ceil(h_inset / 2.0F));
  view->set_drawing_mode(DrawingMode::over);
  view->stroke_shape(&arrow_shape);

  view->set_pen_size(pen_size);
  view->set_drawing_mode(mode);
}

}  // namespace ngui::compat
