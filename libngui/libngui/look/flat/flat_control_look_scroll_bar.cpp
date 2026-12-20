/*
 * Copyright 2021-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku:
 * src/add-ons/control_look/FlatControlLook/FlatControlLook.cpp (commit
 * b1d497bb69), the part of FlatControlLook that draws the scroll bars: border,
 * buttons, background, thumb and its knob, and the frame of a scroll view.
 *
 * The rest of the class is in flat_control_look.cpp, whose header lists the
 * changes to the original; each is marked with "NewGUI:" in the code.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 *      Nahuel Tello, ntello@unarix.com.ar
 */

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/gradient.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/compat/private/region.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/flat/private/flat_control_look.hpp>
#include <libngui/look/flat/private/flat_control_look_constants.hpp>
#include <libngui/look/haiku/private/haiku_control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace ngui::compat {

namespace {

// Draws the lines knob of a scroll bar thumb.
void draw_scroll_bar_thumb_lines(CompatView* view, const Rect& rect,
                                 layout::Orientation orientation,
                                 const RgbColor& knob_light,
                                 const RgbColor& knob_dark) {
  // draw lines on the scroll bar thumb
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

void FlatControlLook::draw_scroll_bar_border(CompatView* view, Rect rect,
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

  view->set_high_color(tint_color(base, 1.2F));

  // stroke a line around the entire scrollbar
  // take care of border highlighting, scroll target is focus view
  if (is_enabled && is_focused) {
    const RgbColor border_color = tint_color(base, 1.2F);
    const RgbColor highlight_color = tint_color(base, 1.2F);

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

void FlatControlLook::draw_scroll_bar_button(
    CompatView* view, Rect rect, const Rect& update_rect, const RgbColor& base,
    const RgbColor& text, look::ControlStateFlags flags,
    look::ArrowDirection direction, layout::Orientation orientation,
    bool /* down*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  RgbColor arrow_color{};

  const bool is_enabled = !flags.has(look::ControlState::disabled);

  if (is_enabled) {
    arrow_color = tint_color(text, 0.6F);
    // if the base color is too dark, then lets make it lighter
    if (base.is_dark()) {
      arrow_color = tint_color(text, 1.3F);
    }
  } else {
    arrow_color = tint_color(text, 0.4F);
    // if the base color is too dark, then lets make it lighter
    if (base.is_dark()) {
      arrow_color = tint_color(text, 1.5F);
    }
  }

  // clip to button
  view->push_state();
  view->clip_to_rect(rect);

  flags &= ~look::ControlStateFlags(look::ControlState::flat);

  draw_scroll_bar_background(view, rect, update_rect, base, flags, orientation);
  rect.inset_by(1, 1);
  draw_arrow_shape(view, rect, update_rect, arrow_color, direction, flags,
                   1.0F);

  // revert clipping constraints
  view->pop_state();
}

void FlatControlLook::draw_scroll_bar_background(
    CompatView* view, Rect& rect1, Rect& rect2, const Rect& update_rect,
    const RgbColor& base, look::ControlStateFlags flags,
    layout::Orientation orientation) {
  draw_scroll_bar_background(view, rect1, update_rect, base, flags,
                             orientation);
  draw_scroll_bar_background(view, rect2, update_rect, base, flags,
                             orientation);
}

void FlatControlLook::draw_scroll_bar_background(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    look::ControlStateFlags /* flags*/, layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->push_state();

  // set clipping constraints to rect
  view->clip_to_rect(rect);

  // fill background, we'll draw arrows and thumb on top
  view->set_drawing_mode(DrawingMode::copy);

  const float gradient1_tint = 1.08F;
  const float gradient2_tint = 0.95F;

  if (orientation == layout::Orientation::horizontal) {
    // dark vertical line on left edge
    // fill
    if (rect.width() >= 0) {
      fill_gradient(view, rect, base, gradient1_tint, gradient2_tint,
                    orientation);
    }
  } else {
    // dark vertical line on top edge
    // fill
    if (rect.height() >= 0) {
      fill_gradient(view, rect, base, gradient1_tint, gradient2_tint,
                    orientation);
    }
  }

  view->pop_state();
}

void FlatControlLook::draw_scroll_bar_thumb(CompatView* view, Rect& rect,
                                            const Rect& update_rect,
                                            const RgbColor& /* base*/,
                                            look::ControlStateFlags flags,
                                            layout::Orientation orientation,
                                            look::KnobStyle /* knob_style*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->push_state();

  // set clipping constraints to rect
  view->clip_to_rect(rect);

  // flags
  const bool is_enabled = !flags.has(look::ControlState::disabled);

  // colors
  const RgbColor thumb_color =
      tint_color(ui_color(look::ColorRole::scroll_bar_thumb), 1.09F);
  const RgbColor base_panel = ui_color(look::ColorRole::panel_background);

  RgbColor light{};
  RgbColor dark{};
  RgbColor dark1{};
  RgbColor dark2{};
  light = tint_color(base_panel, look::darken1_tint);
  dark = tint_color(base_panel, look::darken1_tint);
  dark1 = tint_color(base_panel, look::darken1_tint);
  dark2 = tint_color(base_panel, look::darken1_tint);

  // draw thumb over background
  view->set_drawing_mode(DrawingMode::over);
  view->set_high_color(dark1);

  // draw scroll thumb
  if (is_enabled) {
    // fill the clickable surface of the thumb
    // set clipping constraints to updateRect
    Region clipping(update_rect);
    draw_scroll_bar_background(view, rect, update_rect, base_panel, flags,
                               orientation);
    if (orientation == layout::Orientation::horizontal) {
      rect.inset_by(0, 2);
    } else {
      rect.inset_by(2, 0);
    }
    view->set_high_color(base_panel);
    view->fill_rect(rect);

    draw_non_flat_button_background(
        view, rect, update_rect, clipping, default_radius + 1,
        default_radius + 1, default_radius + 1, default_radius + 1, thumb_color,
        false, flags, look::all_borders, orientation);
  } else {
    draw_scroll_bar_background(view, rect, update_rect, base_panel, flags,
                               orientation);
  }

  // The flat look draws lines on an enabled thumb, whatever knob style is
  // asked for, as in Haiku.
  if (is_enabled) {
    const RgbColor knob_light = tint_color(thumb_color, 0.4F);
    const RgbColor knob_dark = tint_color(thumb_color, 1.6F);
    draw_scroll_bar_thumb_lines(view, rect, orientation, knob_light, knob_dark);
  }

  view->pop_state();
}

void FlatControlLook::draw_scroll_view_frame(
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

  const RgbColor scrollbar_frame_color = tint_color(base, 1.2F);

  if (border_style == BorderStyle::fancy) {
    draw_outer_resessed_frame(view, rect, base, 1.0F, 1.0F, flags, borders);
  }

  // NOLINTNEXTLINE(bugprone-branch-clone): identical branches as in Haiku
  if (flags.has(look::ControlState::focused)) {
    draw_frame(view, rect, scrollbar_frame_color, scrollbar_frame_color,
               scrollbar_frame_color, scrollbar_frame_color, borders);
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
    draw_outer_resessed_frame(view, horizontal_scroll_bar_frame, base, 1.0F,
                              1.0F, flags, borders);
    draw_frame(view, horizontal_scroll_bar_frame, scrollbar_frame_color,
               scrollbar_frame_color, scrollbar_frame_color,
               scrollbar_frame_color, borders);

    vertical_scroll_bar_frame.inset_by(-1, -1);

    // do not overdraw the left edge
    vertical_scroll_bar_frame.left += 2;
    borders = requested_borders;
    borders &= ~look::BorderFlags(look::Border::left);
    draw_outer_resessed_frame(view, vertical_scroll_bar_frame, base, 1.0F, 1.0F,
                              flags, borders);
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

}  // namespace ngui::compat
