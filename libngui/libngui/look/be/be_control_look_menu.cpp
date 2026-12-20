/*
 * Copyright 2003-2023 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/add-ons/control_look/BeControlLook/BeControlLook.cpp
 * (commit b1d497bb69), the part of BeControlLook that draws the menus: the menu
 * bar, the menu field with its background inside and outside, the menu and the
 * menu item.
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

void BeControlLook::draw_menu_bar_background(CompatView* view, Rect& rect,
                                             const Rect& update_rect,
                                             const RgbColor& base,
                                             look::ControlStateFlags /* flags*/,
                                             look::BorderFlags /* borders*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->push_state();

  // restore the background color in case a menu item was selected
  view->set_high_color(base);
  view->fill_rect(rect);

  const RgbColor lighten2 = tint_color(base, look::lighten2_tint);
  const RgbColor darken1 = tint_color(base, look::darken1_tint);

  view->begin_line_array(3);
  view->add_line(rect.left_top(), rect.right_top(), lighten2);
  // left bottom pixel is base color
  view->add_line(rect.left_top(), rect.left_bottom() - Point(0, 1), lighten2);
  view->add_line(rect.left_bottom() + Point(1, 0), rect.right_bottom(),
                 darken1);
  view->end_line_array();

  view->pop_state();
}

void BeControlLook::draw_menu_field_frame(CompatView* view, Rect& rect,
                                          const Rect& update_rect,
                                          const RgbColor& base,
                                          const RgbColor& background,
                                          look::ControlStateFlags flags,
                                          look::BorderFlags borders) {
  // BeControlLook does not support rounded corners and it never will
  draw_menu_field_frame(view, rect, update_rect, 0, base, background, flags,
                        borders);
}

void BeControlLook::draw_menu_field_frame(
    CompatView* view, Rect& rect, const Rect& update_rect, float /*unused*/,
    const RgbColor& base, const RgbColor& background,
    look::ControlStateFlags flags, look::BorderFlags borders) {
  // BeControlLook does not support rounded corners and it never will
  draw_menu_field_frame(view, rect, update_rect, 0, 0, 0, 0, base, background,
                        flags, borders);
}

void BeControlLook::draw_menu_field_frame(
    CompatView* view, Rect& rect, const Rect& update_rect, float /*unused*/,
    float /*unused*/, float /*unused*/, float /*unused*/, const RgbColor& base,
    const RgbColor& /* background*/, look::ControlStateFlags flags,
    look::BorderFlags /* borders*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  const bool is_enabled = !flags.has(look::ControlState::disabled);
  const bool is_focused = flags.has(look::ControlState::focused);

  // inset the frame by 2 and draw the outer border
  rect.inset_by(2, 2);

  const RgbColor darken2 = tint_color(base, look::darken2_tint);

  // draw left and top side and top right corner
  view->begin_line_array(3);
  view->add_line(Point(rect.left - 1, rect.top - 1),
                 Point(rect.left - 1, rect.bottom - 1), darken2);
  view->add_line(Point(rect.left - 1, rect.top - 1),
                 Point(rect.right - 1, rect.top - 1), darken2);
  view->add_line(Point(rect.right, rect.top - 1),
                 Point(rect.right, rect.top - 1), darken2);
  view->end_line_array();

  if (is_enabled && is_focused) {
    // draw the focus ring on top of the frame
    // Note that this is an intentional deviation from BeOS R5
    // which draws the frame around the outside of the frame
    // but that doesn't look as good.
    view->set_high_color(view->ui_color(look::ColorRole::keyboard_navigation));
    view->stroke_rect(rect.inset_by_copy(-1, -1));
  }
}

void BeControlLook::draw_menu_field_background(CompatView* view, Rect& rect,
                                               const Rect& update_rect,
                                               const RgbColor& base,
                                               bool popup_indicator,
                                               look::ControlStateFlags flags) {
  draw_menu_field_background_outside(view, rect, update_rect, 0, 0, 0, 0, base,
                                     popup_indicator, flags);
}

void BeControlLook::draw_menu_field_background(CompatView* view, Rect& rect,
                                               const Rect& update_rect,
                                               const RgbColor& base,
                                               look::ControlStateFlags flags,
                                               look::BorderFlags borders) {
  draw_menu_field_background_inside(view, rect, update_rect, 0, 0, 0, 0, base,
                                    flags, borders);
}

void BeControlLook::draw_menu_field_background(
    CompatView* view, Rect& rect, const Rect& update_rect, float /*unused*/,
    const RgbColor& base, bool popup_indicator, look::ControlStateFlags flags) {
  draw_menu_field_background_outside(view, rect, update_rect, 0, 0, 0, 0, base,
                                     popup_indicator, flags);
}

void BeControlLook::draw_menu_field_background(
    CompatView* view, Rect& rect, const Rect& update_rect, float /*unused*/,
    float /*unused*/, float /*unused*/, float /*unused*/, const RgbColor& base,
    bool popup_indicator, look::ControlStateFlags flags) {
  draw_menu_field_background_outside(view, rect, update_rect, 0, 0, 0, 0, base,
                                     popup_indicator, flags);
}

void BeControlLook::draw_menu_background(CompatView* view, Rect& rect,
                                         const Rect& update_rect,
                                         const RgbColor& base,
                                         look::ControlStateFlags /* flags*/,
                                         look::BorderFlags /* borders*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->push_state();

  view->set_high_color(base);
  view->fill_rect(rect);

  view->pop_state();
}

void BeControlLook::draw_menu_item_background(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    look::ControlStateFlags /* flags*/, look::BorderFlags /* borders*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->push_state();

  view->set_high_color(base);
  view->fill_rect(rect);

  view->pop_state();
}

void BeControlLook::draw_menu_field_background_outside(
    CompatView* view, Rect& rect, const Rect& update_rect, float /*unused*/,
    float /*unused*/, float /*unused*/, float /*unused*/, const RgbColor& base,
    bool popup_indicator, look::ControlStateFlags flags) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // BeControlLook does not support rounded corners and it never will
  if (popup_indicator) {
    Rect right_rect(rect);
    right_rect.left = rect.right - 10;

    draw_menu_field_background_inside(view, rect, update_rect, 0, 0, 0, 0, base,
                                      flags, look::all_borders);
    draw_pop_up_marker(view, right_rect, base, flags);
  } else {
    draw_menu_field_background_inside(view, rect, update_rect, 0, 0, 0, 0, base,
                                      flags);
  }
}

void BeControlLook::draw_menu_field_background_inside(
    CompatView* view, Rect& rect, const Rect& update_rect, float /*unused*/,
    float /*unused*/, float /*unused*/, float /*unused*/, const RgbColor& base,
    look::ControlStateFlags flags, look::BorderFlags /* borders*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->push_state();

  view->clip_to_rect(rect);

  // flags
  const bool is_enabled = !flags.has(look::ControlState::disabled);

  // colors
  RgbColor darken4{};
  RgbColor darken1{};
  RgbColor lighten1{};
  RgbColor lighten2{};

  if (is_enabled) {
    darken4 = tint_color(base, look::darken4_tint);
    darken1 = tint_color(base, look::darken1_tint);
    lighten1 = tint_color(base, look::lighten1_tint);
    lighten2 = tint_color(base, look::lighten2_tint);
  } else {
    darken4 = tint_color(base, look::darken2_tint);
    darken1 = tint_color(base, (look::no_tint + look::darken1_tint) / 2.0);
    lighten1 = tint_color(base, (look::no_tint + look::lighten1_tint) / 2.0);
    lighten2 = tint_color(base, look::lighten1_tint);
  }

  // fill background
  view->set_high_color(base);
  view->fill_rect(rect);

  // draw shadow lines around bottom and right sides
  view->begin_line_array(6);

  // bottom below item text, darker then BMenuBar
  // would normally draw it
  view->add_line(Point(rect.left, rect.bottom),
                 Point(rect.left - 1, rect.bottom), darken4);

  // bottom below popup marker
  view->add_line(Point(rect.left, rect.bottom), Point(rect.right, rect.bottom),
                 darken4);
  // right of popup marker
  view->add_line(Point(rect.right, rect.bottom - 1),
                 Point(rect.right, rect.top), darken4);
  // top above popup marker
  view->add_line(Point(rect.left, rect.top), Point(rect.right - 2, rect.top),
                 lighten2);

  rect.top += 1;
  rect.bottom -= 1;
  rect.right -= 1;

  // bottom below popup marker
  view->add_line(Point(rect.left, rect.bottom), Point(rect.right, rect.bottom),
                 darken1);
  // right of popup marker
  view->add_line(Point(rect.right, rect.bottom - 1),
                 Point(rect.right, rect.top), darken1);

  view->end_line_array();

  rect.bottom -= 1;
  rect.right -= 1;
  view->set_high_color(base);
  view->fill_rect(rect);

  view->pop_state();
}

}  // namespace ngui::compat
