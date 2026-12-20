/*
 * Copyright 2003-2023 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/add-ons/control_look/BeControlLook/BeControlLook.cpp
 * (commit b1d497bb69), the part of BeControlLook that draws the scroll bars:
 * border, buttons, background, thumb and its knob, the frame of a scroll view
 * and the arrow shape.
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

void BeControlLook::draw_scroll_bar_border(
    CompatView* view, Rect rect, const Rect& update_rect, const RgbColor& base,
    look::ControlStateFlags flags, layout::Orientation /* orientation*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->push_state();

  view->clip_to_rect(rect);

  const bool is_enabled = !flags.has(look::ControlState::disabled);
  const bool is_focused = flags.has(look::ControlState::focused);

  if (is_enabled && is_focused) {
    view->set_high_color(view->ui_color(look::ColorRole::keyboard_navigation));
  } else {
    view->set_high_color(tint_color(base, look::darken2_tint));
  }

  view->stroke_rect(rect);

  view->pop_state();
}

void BeControlLook::draw_scroll_bar_button(
    CompatView* view, Rect rect, const Rect& /* updateRect*/,
    const RgbColor& base, const RgbColor& /* text*/,
    look::ControlStateFlags flags, look::ArrowDirection direction,
    layout::Orientation /* orientation*/, bool down) {
  view->push_state();

  const bool is_enabled = !flags.has(look::ControlState::disabled);

  // border = 152, shine = 144/255, shadow = 208/184/192
  const RgbColor shine = down ? tint_color(base, 1.333F)
                              : tint_color(base, look::lighten_max_tint);
  RgbColor shadow{};
  if (is_enabled && down) {
    shadow = tint_color(base, 1.037F);
  } else if (is_enabled) {
    shadow = tint_color(base, look::darken1_tint);
  } else {
    shadow = tint_color(base, 1.111F);
  }

  view->begin_line_array(4);
  view->add_line(rect.left_top(), rect.left_bottom() - Point(0, 1), shine);
  view->add_line(rect.left_top(), rect.right_top() - Point(1, 0), shine);
  view->add_line(rect.right_top(), rect.right_bottom() - Point(0, 1), shadow);
  view->add_line(rect.left_bottom(), rect.right_bottom(), shadow);
  view->end_line_array();

  RgbColor bg{};
  if (is_enabled) {
    // bg = 176/216
    bg = down ? tint_color(base, 1.185F) : base;
  } else {
    // bg = 240
    RgbColor lighten2 = tint_color(base, look::lighten2_tint);
    lighten2.red++;
    lighten2.green++;
    lighten2.blue++;
    // lighten2 = 239, 240 = 239 + 1
    bg = lighten2;
  }
  view->set_high_color(bg);
  rect.inset_by(1, 1);
  view->fill_rect(rect);

  // draw button triangle
  // don't use DrawArrowShape because we use that to draw arrows differently
  // in menus and outline list view

  rect.inset_by(1, 1);
  rect.offset_by(-3, -3);

  Point tri1;
  Point tri2;
  Point tri3;
  Point off1;
  Point off2;
  Point off3;
  Rect r(rect.left, rect.top, rect.left + 14, rect.top + 14);
  const RgbColor lightenmax = tint_color(base, look::lighten_max_tint);
  RgbColor light{};
  RgbColor dark{};
  RgbColor arrow{};
  RgbColor arrow2{};

  switch (direction) {
    case look::ArrowDirection::left:
      tri1.set(r.left + 3, std::floor((r.top + r.bottom) / 2));
      tri2.set(r.right - 4, r.top + 4);
      tri3.set(r.right - 4, r.bottom - 4);
      break;

    default:
    case look::ArrowDirection::right:
      tri1.set(r.left + 4, r.bottom - 4);
      tri2.set(r.left + 4, r.top + 4);
      tri3.set(r.right - 3, std::floor((r.top + r.bottom) / 2));
      break;

    case look::ArrowDirection::up:
      tri1.set(r.left + 4, r.bottom - 4);
      tri2.set(std::floor((r.left + r.right) / 2), r.top + 3);
      tri3.set(r.right - 4, r.bottom - 4);
      break;

    case look::ArrowDirection::down:
      tri1.set(r.left + 4, r.top + 4);
      tri2.set(r.right - 4, r.top + 4);
      tri3.set(std::floor((r.left + r.right) / 2), r.bottom - 3);
      break;
  }

  r.inset_by(1, 1);

  float tint = look::no_tint;
  if (!is_enabled) {
    tint = (tint + look::no_tint + look::no_tint) / 3;
  }

  view->set_high_color(tint_color(base, tint));
  view->move_pen_to(origin);
  view->set_drawing_mode(DrawingMode::over);

  view->set_high_color(tint_color(base, tint));

  if (is_enabled) {
    arrow2 = light = tint_color(base, look::darken2_tint);
    dark = tint_color(base, look::darken3_tint);
    arrow = tint_color(base, look::darken_max_tint);
  } else {
    arrow = arrow2 = light = dark = tint_color(base, look::darken1_tint);
  }

  // white triangle offset by 1px
  off1.set(tri1.x + 1, tri1.y + 1);
  off2.set(tri2.x + 1, tri2.y + 1);
  off3.set(tri3.x + 1, tri3.y + 1);

  // draw white triangle
  view->begin_line_array(3);
  view->add_line(off2, off3, lightenmax);
  view->add_line(off1, off3, lightenmax);
  view->add_line(off1, off2, lightenmax);
  view->end_line_array();

  // draw triangle on top
  view->begin_line_array(3);
  view->add_line(tri2, tri3, dark);
  view->add_line(tri1, tri3, dark);
  view->add_line(tri1, tri2, arrow2);
  view->end_line_array();

  view->pop_state();
}

void BeControlLook::draw_scroll_bar_background(
    CompatView* view, Rect& rect1, Rect& rect2, const Rect& update_rect,
    const RgbColor& base, look::ControlStateFlags flags,
    layout::Orientation orientation) {
  draw_scroll_bar_background_first(view, rect1, update_rect, base, flags,
                                   orientation);
  draw_scroll_bar_background_second(view, rect2, update_rect, base, flags,
                                    orientation);
}

void BeControlLook::draw_scroll_bar_background(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    look::ControlStateFlags flags, layout::Orientation orientation) {
  draw_scroll_bar_background_first(view, rect, update_rect, base, flags,
                                   orientation);
}

void BeControlLook::draw_scroll_bar_thumb(CompatView* view, Rect& rect,
                                          const Rect& update_rect,
                                          const RgbColor& base,
                                          look::ControlStateFlags flags,
                                          layout::Orientation orientation,
                                          look::KnobStyle knob_style) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->push_state();

  view->clip_to_rect(rect);

  const bool is_enabled = !flags.has(look::ControlState::disabled);

  const Rect orig(rect);

  // shine = 255
  const RgbColor shine = tint_color(base, look::lighten_max_tint);
  RgbColor bg{};
  if (is_enabled) {
    // bg = 216
    bg = base;
  } else {
    // bg = 240
    RgbColor lighten2 = tint_color(base, look::lighten2_tint);
    lighten2.red++;
    lighten2.green++;
    lighten2.blue++;
    // lighten2 = 239, 240 = 239 + 1
    bg = lighten2;
  }

  // draw thumb over background
  view->set_drawing_mode(DrawingMode::over);

  view->begin_line_array(2);
  // NOLINTNEXTLINE(bugprone-branch-clone): identical branches as in Haiku
  if (orientation == layout::Orientation::vertical) {
    // shine
    view->add_line(rect.left_top(), rect.left_bottom(), shine);
    rect.left++;
    view->add_line(rect.left_top(), rect.right_top(), shine);
    rect.top++;
  } else {
    // shine
    view->add_line(rect.left_top(), rect.left_bottom(), shine);
    rect.left++;
    view->add_line(rect.left_top(), rect.right_top(), shine);
    rect.top++;
  }
  view->end_line_array();

  // fill bg
  view->set_high_color(bg);
  view->fill_rect(rect);

  // undraw right top or left bottom point
  view->begin_line_array(1);
  if (orientation == layout::Orientation::vertical) {
    rect.right--;
    view->add_line(rect.right_top(), rect.right_top(), base);
  } else {
    rect.bottom--;
    view->add_line(rect.left_bottom(), rect.left_bottom(), base);
  }
  view->end_line_array();

  // restore rect
  rect = orig;

  // knobs

  if (knob_style != look::KnobStyle::none) {
    const float hcenter = rect.left + (rect.width() / 2);
    const float vmiddle = rect.top + (rect.height() / 2);
    const RgbColor knob_dark = tint_color(base, look::darken1_tint);
    const RgbColor knob_light = tint_color(base, look::lighten_max_tint);

    if (knob_style == look::KnobStyle::dots) {
      draw_scroll_bar_knob_dots(view, rect, hcenter, vmiddle, knob_dark,
                                knob_light, orientation);
    } else if (knob_style == look::KnobStyle::lines) {
      draw_scroll_bar_knob_lines(view, rect, hcenter, vmiddle, knob_dark,
                                 knob_light, orientation);
    }
  }

  view->pop_state();
}

// Draws the center/middle dot of a thumb and, with room, one on each side.
void BeControlLook::draw_scroll_bar_knob_dots(CompatView* view,
                                              const Rect& rect, float hcenter,
                                              float vmiddle,
                                              const RgbColor& knob_dark,
                                              const RgbColor& knob_light,
                                              layout::Orientation orientation) {
  // center/middle dot
  draw_scroll_bar_knob_dot(view, hcenter, vmiddle, knob_dark, knob_light,
                           orientation);
  if (orientation == layout::Orientation::horizontal) {
    const float spacer = rect.height();
    // left dot
    if (rect.left + 7 < hcenter - spacer) {
      draw_scroll_bar_knob_dot(view, hcenter - 7, vmiddle, knob_dark,
                               knob_light, orientation);
    }
    // right dot
    if (rect.right - 7 > hcenter + spacer) {
      draw_scroll_bar_knob_dot(view, hcenter + 7, vmiddle, knob_dark,
                               knob_light, orientation);
    }
  } else {
    const float spacer = rect.width();
    // top dot
    if (rect.top + 7 < vmiddle - spacer) {
      draw_scroll_bar_knob_dot(view, hcenter, vmiddle - 7, knob_dark,
                               knob_light, orientation);
    }
    // bottom dot
    if (rect.bottom - 7 > vmiddle + spacer) {
      draw_scroll_bar_knob_dot(view, hcenter, vmiddle + 7, knob_dark,
                               knob_light, orientation);
    }
  }
}

// Draws the center/middle line of a thumb and, with room, one on each side.
void BeControlLook::draw_scroll_bar_knob_lines(
    CompatView* view, const Rect& rect, float hcenter, float vmiddle,
    const RgbColor& knob_dark, const RgbColor& knob_light,
    layout::Orientation orientation) {
  // center/middle line
  draw_scroll_bar_knob_line(view, hcenter, vmiddle, knob_dark, knob_light,
                            orientation);
  if (orientation == layout::Orientation::horizontal) {
    const float spacer = rect.height();
    // left line
    if (rect.left + 4 < hcenter - spacer) {
      draw_scroll_bar_knob_line(view, hcenter - 4, vmiddle, knob_dark,
                                knob_light, orientation);
    }
    // right line
    if (rect.right - 4 > hcenter + spacer) {
      draw_scroll_bar_knob_line(view, hcenter + 4, vmiddle, knob_dark,
                                knob_light, orientation);
    }
  } else {
    const float spacer = rect.width();
    // top line
    if (rect.top + 4 < vmiddle - spacer) {
      draw_scroll_bar_knob_line(view, hcenter, vmiddle - 4, knob_dark,
                                knob_light, orientation);
    }
    // bottom line
    if (rect.bottom - 5 > vmiddle + spacer) {
      draw_scroll_bar_knob_line(view, hcenter, vmiddle + 4, knob_dark,
                                knob_light, orientation);
    }
  }
}

void BeControlLook::draw_scroll_view_frame(
    CompatView* view, Rect& rect, const Rect& /* updateRect*/,
    Rect /* verticalScrollBarFrame*/, Rect /* horizontalScrollBarFrame*/,
    const RgbColor& base, BorderStyle /* borderStyle*/,
    look::ControlStateFlags flags, look::BorderFlags /* requested_borders*/) {
  const RgbColor darken1 = tint_color(base, look::darken1_tint);
  const RgbColor lightenmax = tint_color(base, look::lighten_max_tint);

  view->begin_line_array(4);
  view->add_line(rect.left_bottom(), rect.left_top(), darken1);
  view->add_line(rect.left_top(), rect.right_top(), darken1);
  view->add_line(rect.right_top(), rect.right_bottom(), lightenmax);
  view->add_line(rect.right_bottom(), rect.left_bottom(), lightenmax);
  view->end_line_array();

  rect.inset_by(1, 1);

  const bool is_enabled = !flags.has(look::ControlState::disabled);
  const bool is_focused = flags.has(look::ControlState::focused);

  if (is_enabled && is_focused) {
    view->set_high_color(view->ui_color(look::ColorRole::keyboard_navigation));
  } else {
    view->set_high_color(tint_color(base, look::darken2_tint));
  }

  view->stroke_rect(rect);
}

void BeControlLook::draw_arrow_shape(CompatView* view, Rect& rect,
                                     const Rect& update_rect,
                                     const RgbColor& base,
                                     look::ArrowDirection direction,
                                     look::ControlStateFlags /* flags*/,
                                     float /* tint*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->push_state();

  const RgbColor fill = tint_color(base, 1.074F);    // 200
  const RgbColor stroke = tint_color(base, 1.629F);  // 80

  switch (direction) {
    case look::ArrowDirection::left:
      view->set_high_color(fill);
      view->fill_triangle(rect.left_top() + Point(4, 6),
                          rect.left_top() + Point(8, 2),
                          rect.left_top() + Point(8, 10));
      view->set_high_color(stroke);
      view->stroke_triangle(rect.left_top() + Point(4, 6),
                            rect.left_top() + Point(8, 2),
                            rect.left_top() + Point(8, 10));
      break;

    default:
    case look::ArrowDirection::right:
      view->set_high_color(fill);
      view->fill_triangle(rect.left_top() + Point(4, 2),
                          rect.left_top() + Point(4, 10),
                          rect.left_top() + Point(8, 6));
      view->set_high_color(stroke);
      view->stroke_triangle(rect.left_top() + Point(4, 2),
                            rect.left_top() + Point(4, 10),
                            rect.left_top() + Point(8, 6));
      break;

    case look::ArrowDirection::up:
      view->set_high_color(fill);
      view->fill_triangle(rect.left_top() + Point(6, 4),
                          rect.left_top() + Point(2, 8),
                          rect.left_top() + Point(10, 8));
      view->set_high_color(stroke);
      view->stroke_triangle(rect.left_top() + Point(6, 4),
                            rect.left_top() + Point(2, 8),
                            rect.left_top() + Point(10, 8));
      break;

    case look::ArrowDirection::down:
      view->set_high_color(fill);
      view->fill_triangle(rect.left_top() + Point(2, 4),
                          rect.left_top() + Point(10, 4),
                          rect.left_top() + Point(6, 8));
      view->set_high_color(stroke);
      view->stroke_triangle(rect.left_top() + Point(2, 4),
                            rect.left_top() + Point(10, 4),
                            rect.left_top() + Point(6, 8));
      break;
  }

  view->pop_state();
}

void BeControlLook::draw_scroll_bar_background_first(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    look::ControlStateFlags flags, layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->push_state();

  view->clip_to_rect(rect);

  const bool is_enabled = !flags.has(look::ControlState::disabled);
  const Rect orig(rect);

  // border = 152
  const RgbColor border = tint_color(base, look::darken2_tint);
  RgbColor shine{};
  RgbColor shadow{};
  RgbColor bg{};
  if (is_enabled) {
    // shine = 216, shadow = 184, bg = 200
    shine = base;
    shadow = tint_color(base, look::darken1_tint);
    bg = tint_color(base, 1.074F);
  } else {
    // shine = 255, shadow = bg = 240
    shine = tint_color(base, look::lighten_max_tint);
    RgbColor lighten2 = tint_color(base, look::lighten2_tint);
    lighten2.red++;
    lighten2.green++;
    lighten2.blue++;
    // lighten2 = 239, 240 = 239 + 1
    shadow = bg = lighten2;
  }

  // fill background, we'll draw arrows and thumb on top
  view->set_drawing_mode(DrawingMode::copy);

  view->begin_line_array(5);
  if (orientation == layout::Orientation::vertical) {
    // left shadow
    view->add_line(rect.left_top(), rect.left_bottom(),
                   is_enabled ? shadow : shine);
    rect.left++;
    view->add_line(rect.left_top(), rect.left_bottom(), shadow);
    rect.left++;
    // top shadow
    view->add_line(rect.left_top(), rect.right_top(),
                   is_enabled ? shadow : shine);
    rect.top++;
    view->add_line(rect.left_top(), rect.right_top(), shadow);
    rect.top++;
    // shine
    view->add_line(rect.right_top(), rect.right_bottom(), base);
    rect.right--;
  } else {
    // left shadow
    view->add_line(rect.left_top(), rect.left_bottom(), shadow);
    rect.left++;
    view->add_line(rect.left_top(), rect.left_bottom(), shadow);
    rect.left++;
    // top shadow
    view->add_line(rect.left_top(), rect.right_top(), shadow);
    rect.top++;
    view->add_line(rect.left_top(), rect.right_top(), shadow);
    rect.top++;
    // shine
    view->add_line(rect.left_bottom(), rect.right_bottom(), base);
    rect.bottom--;
  }
  view->end_line_array();

  // fill bg
  view->set_high_color(bg);
  view->fill_rect(rect);

  rect = orig;

  // draw border last
  view->begin_line_array(2);
  if (orientation == layout::Orientation::vertical) {
    // top border
    view->add_line(rect.left_top(), rect.right_top(), border);
    // bottom border
    view->add_line(rect.left_bottom(), rect.right_bottom(), border);
  } else {
    // left border
    view->add_line(rect.left_top(), rect.left_bottom(), border);
    // right border
    view->add_line(rect.right_top(), rect.right_bottom(), border);
  }
  view->end_line_array();

  view->pop_state();
}

void BeControlLook::draw_scroll_bar_background_second(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    look::ControlStateFlags flags, layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->push_state();

  view->clip_to_rect(rect);

  const bool is_enabled = !flags.has(look::ControlState::disabled);

  const Rect orig(rect);

  // border = 152
  const RgbColor border = tint_color(base, look::darken2_tint);
  RgbColor dark_border{};
  RgbColor shine{};
  RgbColor shadow{};
  RgbColor bg{};
  if (is_enabled) {
    // darkBorder = 96 shine = 216, shadow = 184, bg = 200
    dark_border = tint_color(base, look::darken4_tint);
    shine = base;
    shadow = tint_color(base, look::darken1_tint);
    bg = tint_color(base, 1.074F);
  } else {
    // darkBorder = 184, shine = 255, shadow = bg = 240
    dark_border = tint_color(base, look::darken1_tint);
    shine = tint_color(base, look::lighten_max_tint);
    RgbColor lighten2 = tint_color(base, look::lighten2_tint);
    lighten2.red++;
    lighten2.green++;
    lighten2.blue++;
    // lighten2 = 239, 240 = 239 + 1
    shadow = bg = lighten2;
  }

  // fill background, we'll draw arrows and thumb on top
  view->set_drawing_mode(DrawingMode::copy);

  view->begin_line_array(3);
  if (orientation == layout::Orientation::vertical) {
    // left shadow (no top shadow on second rect)
    view->add_line(rect.left_top(), rect.left_bottom(),
                   is_enabled ? shadow : shine);
    rect.left++;
    view->add_line(rect.left_top(), rect.left_bottom(), shadow);
    rect.left++;
    // shine (use base color)
    view->add_line(rect.right_top(), rect.right_bottom(), base);
    rect.right--;
  } else {
    // left shadow (no top shadow on second rect)
    view->add_line(rect.left_top(), rect.right_top(),
                   is_enabled ? shadow : shine);
    rect.top++;
    view->add_line(rect.left_top(), rect.right_top(), shadow);
    rect.top++;
    // shine (use base color)
    view->add_line(rect.left_bottom(), rect.right_bottom(), base);
    rect.bottom--;
  }
  view->end_line_array();

  // fill bg
  view->set_high_color(bg);
  view->fill_rect(rect);

  rect = orig;

  // draw border over bg
  view->begin_line_array(2);
  if (orientation == layout::Orientation::vertical) {
    // top border
    view->add_line(rect.left_top(), rect.right_top(), dark_border);
    // bottom border
    view->add_line(rect.left_bottom(), rect.right_bottom(), border);
  } else {
    // left border
    view->add_line(rect.left_top(), rect.left_bottom(), dark_border);
    // right border
    view->add_line(rect.right_top(), rect.right_bottom(), border);
  }
  view->end_line_array();

  view->pop_state();
}

void BeControlLook::draw_scroll_bar_knob_dot(
    CompatView* view, float hcenter, float vmiddle, RgbColor dark,
    RgbColor light, layout::Orientation /* orientation*/) {
  // orientation is unused
  view->begin_line_array(4);
  view->add_line(Point(hcenter + 2, vmiddle - 2),
                 Point(hcenter + 2, vmiddle + 2), dark);
  view->add_line(Point(hcenter + 2, vmiddle + 2),
                 Point(hcenter - 2, vmiddle + 2), dark);
  view->add_line(Point(hcenter - 2, vmiddle + 1),
                 Point(hcenter - 2, vmiddle - 1), light);
  view->add_line(Point(hcenter - 2, vmiddle - 1),
                 Point(hcenter - 2, vmiddle + 1), light);
  view->end_line_array();
}

void BeControlLook::draw_scroll_bar_knob_line(CompatView* view, float hcenter,
                                              float vmiddle, RgbColor dark,
                                              RgbColor light,
                                              layout::Orientation orientation) {
  if (orientation == layout::Orientation::horizontal) {
    view->begin_line_array(4);
    view->add_line(Point(hcenter, vmiddle + 3), Point(hcenter + 1, vmiddle + 3),
                   dark);
    view->add_line(Point(hcenter + 1, vmiddle + 3),
                   Point(hcenter + 1, vmiddle - 3), dark);
    view->add_line(Point(hcenter, vmiddle - 3), Point(hcenter - 1, vmiddle - 3),
                   light);
    view->add_line(Point(hcenter - 1, vmiddle - 3),
                   Point(hcenter - 1, vmiddle + 3), light);
    view->end_line_array();
  } else {
    view->begin_line_array(4);
    view->add_line(Point(hcenter + 3, vmiddle), Point(hcenter + 3, vmiddle + 1),
                   dark);
    view->add_line(Point(hcenter + 3, vmiddle + 1),
                   Point(hcenter - 3, vmiddle + 1), dark);
    view->add_line(Point(hcenter - 3, vmiddle), Point(hcenter - 3, vmiddle - 1),
                   light);
    view->add_line(Point(hcenter - 3, vmiddle - 1),
                   Point(hcenter + 3, vmiddle - 1), light);
    view->end_line_array();
  }
}

}  // namespace ngui::compat
