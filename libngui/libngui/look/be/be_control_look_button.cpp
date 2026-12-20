/*
 * Copyright 2003-2023 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/add-ons/control_look/BeControlLook/BeControlLook.cpp
 * (commit b1d497bb69), the part of BeControlLook that draws the buttons: their
 * frames and backgrounds, with radii, the border of the default button, and the
 * pop-up background and marker.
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

// Colors of a button frame, derived from the base color and the state.
struct ButtonFrameColors {
  RgbColor lighten1{};
  RgbColor lighten2{};
  RgbColor lighten_max{};
  RgbColor darken1{};
  RgbColor darken2{};
  RgbColor darken3{};
  RgbColor darken4{};

  RgbColor button_bg_color{};
  RgbColor light_color{};

  RgbColor dark1_border_color{};
  RgbColor dark2_border_color{};

  RgbColor bevel_color1{};
  RgbColor bevel_color2{};
  RgbColor bevel_color_rb_corner{};

  RgbColor border_bevel_shadow{};
  RgbColor border_bevel_light{};
};

// Computes the colors of a button frame for an enabled or disabled, default
// or plain button.
ButtonFrameColors button_frame_colors(const RgbColor& base, bool is_enabled,
                                      bool is_default) {
  ButtonFrameColors c;

  // colors
  c.lighten1 = tint_color(base, look::lighten1_tint);  // 231
  c.lighten1.red++;
  c.lighten1.green++;
  c.lighten1.blue++;  // 232 = 231 + 1
  c.lighten2 = tint_color(base, look::lighten2_tint);
  c.lighten_max = tint_color(base, look::lighten_max_tint);
  c.darken1 = tint_color(base, look::darken1_tint);  // 184
  c.darken2 = tint_color(base, look::darken2_tint);  // 158
  c.darken3 = tint_color(base, look::darken3_tint);
  c.darken4 = tint_color(base, look::darken4_tint);  // 96

  c.button_bg_color = c.lighten1;

  if (is_enabled) {
    c.light_color = tint_color(base, look::lighten2_tint);
    c.dark1_border_color = c.darken3;
    c.dark2_border_color = c.darken4;
    c.bevel_color1 = c.darken2;
    c.bevel_color2 = c.lighten1;

    if (is_default) {
      c.border_bevel_shadow = tint_color(
          c.dark1_border_color, (look::no_tint + look::darken1_tint) / 2);
      c.border_bevel_light =
          tint_color(c.dark1_border_color, look::lighten1_tint);

      c.border_bevel_light.red =
          static_cast<std::uint8_t>((c.border_bevel_light.red + base.red) / 2);
      c.border_bevel_light.green = static_cast<std::uint8_t>(
          (c.border_bevel_light.green + base.green) / 2);
      c.border_bevel_light.blue = static_cast<std::uint8_t>(
          (c.border_bevel_light.blue + base.blue) / 2);

      c.dark1_border_color = c.darken3;
      c.dark2_border_color = c.darken4;

      c.bevel_color_rb_corner = c.border_bevel_shadow;
    } else {
      c.border_bevel_shadow =
          tint_color(base, (look::no_tint + look::darken1_tint) / 2);
      c.border_bevel_light = c.button_bg_color;
      c.bevel_color_rb_corner = c.dark1_border_color;
    }
  } else {
    c.light_color = c.lighten2;
    c.dark1_border_color = c.darken1;
    c.dark2_border_color = c.darken2;
    c.bevel_color1 = base;
    c.bevel_color2 = c.button_bg_color;

    if (is_default) {
      c.border_bevel_shadow = c.dark1_border_color;
      c.border_bevel_light = base;
      c.dark1_border_color =
          tint_color(c.dark1_border_color, look::darken1_tint);
      c.dark2_border_color = tint_color(c.dark1_border_color, 1.16F);
    } else {
      c.border_bevel_shadow = base;
      c.border_bevel_light = base;
    }

    c.bevel_color_rb_corner = tint_color(base, 1.08F);
  }

  return c;
}

// Draws the dark outer border of a default button in the given color and
// insets the rect past it.
void draw_default_button_border(CompatView* view, Rect& rect,
                                const RgbColor& color,
                                look::BorderFlags borders) {
  view->begin_line_array(4);
  if (borders.has(look::Border::left)) {
    view->add_line(Point(rect.left, rect.top + 1),
                   Point(rect.left, rect.bottom - 1), color);
    rect.left++;
  }
  if (borders.has(look::Border::top)) {
    view->add_line(Point(rect.left, rect.top), Point(rect.right - 1, rect.top),
                   color);
    rect.top++;
  }
  if (borders.has(look::Border::right)) {
    view->add_line(Point(rect.right, rect.top),
                   Point(rect.right, rect.bottom - 1), color);
    rect.right--;
  }
  if (borders.has(look::Border::bottom)) {
    view->add_line(Point(rect.left, rect.bottom),
                   Point(rect.right, rect.bottom), color);
    rect.bottom--;
  }
  view->end_line_array();
}

}  // namespace

void BeControlLook::draw_button_frame(CompatView* view, Rect& rect,
                                      const Rect& update_rect,
                                      const RgbColor& base,
                                      const RgbColor& background,
                                      look::ControlStateFlags flags,
                                      look::BorderFlags borders) {
  draw_button_frame_with_radii(view, rect, update_rect, 0, 0, 0, 0, base,
                               background, 1.0, 1.0, flags, borders);
}

void BeControlLook::draw_button_frame(CompatView* view, Rect& rect,
                                      const Rect& update_rect, float /*unused*/,
                                      const RgbColor& base,
                                      const RgbColor& background,
                                      look::ControlStateFlags flags,
                                      look::BorderFlags borders) {
  draw_button_frame_with_radii(view, rect, update_rect, 0, 0, 0, 0, base,
                               background, 1.0, 1.0, flags, borders);
}

void BeControlLook::draw_button_frame(CompatView* view, Rect& rect,
                                      const Rect& update_rect, float /*unused*/,
                                      float /*unused*/, float /*unused*/,
                                      float /*unused*/, const RgbColor& base,
                                      const RgbColor& background,
                                      look::ControlStateFlags flags,
                                      look::BorderFlags borders) {
  draw_button_frame_with_radii(view, rect, update_rect, 0, 0, 0, 0, base,
                               background, 1.0, 1.0, flags, borders);
}

void BeControlLook::draw_button_background(CompatView* view, Rect& rect,
                                           const Rect& update_rect,
                                           const RgbColor& base,
                                           look::ControlStateFlags flags,
                                           look::BorderFlags borders,
                                           layout::Orientation orientation) {
  draw_button_background_with_radii(view, rect, update_rect, 0, 0, 0, 0, base,
                                    false, flags, borders, orientation);
}

void BeControlLook::draw_button_background(
    CompatView* view, Rect& rect, const Rect& update_rect, float /*unused*/,
    const RgbColor& base, look::ControlStateFlags flags,
    look::BorderFlags borders, layout::Orientation orientation) {
  draw_button_background_with_radii(view, rect, update_rect, 0, 0, 0, 0, base,
                                    false, flags, borders, orientation);
}

void BeControlLook::draw_button_background(
    CompatView* view, Rect& rect, const Rect& update_rect, float /*unused*/,
    float /*unused*/, float /*unused*/, float /*unused*/, const RgbColor& base,
    look::ControlStateFlags flags, look::BorderFlags borders,
    layout::Orientation orientation) {
  draw_button_background_with_radii(view, rect, update_rect, 0, 0, 0, 0, base,
                                    false, flags, borders, orientation);
}

void BeControlLook::draw_button_with_pop_up_background(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    look::ControlStateFlags flags, look::BorderFlags borders,
    layout::Orientation orientation) {
  draw_button_background_with_radii(view, rect, update_rect, 0.0F, 0.0F, 0.0F,
                                    0.0F, base, true, flags, borders,
                                    orientation);
}

void BeControlLook::draw_button_with_pop_up_background(
    CompatView* view, Rect& rect, const Rect& update_rect, float radius,
    const RgbColor& base, look::ControlStateFlags flags,
    look::BorderFlags borders, layout::Orientation orientation) {
  draw_button_background_with_radii(view, rect, update_rect, radius, radius,
                                    radius, radius, base, true, flags, borders,
                                    orientation);
}

void BeControlLook::draw_button_with_pop_up_background(
    CompatView* view, Rect& rect, const Rect& update_rect,
    float left_top_radius, float right_top_radius, float left_bottom_radius,
    float right_bottom_radius, const RgbColor& base,
    look::ControlStateFlags flags, look::BorderFlags borders,
    layout::Orientation orientation) {
  draw_button_background_with_radii(view, rect, update_rect, left_top_radius,
                                    right_top_radius, left_bottom_radius,
                                    right_bottom_radius, base, true, flags,
                                    borders, orientation);
}

void BeControlLook::draw_button_frame_with_radii(
    CompatView* view, Rect& rect, const Rect& update_rect, float /*unused*/,
    float /*unused*/, float /*unused*/, float /*unused*/, const RgbColor& base,
    const RgbColor& /* background*/, float /* contrast*/, float /* brightness*/,
    look::ControlStateFlags flags, look::BorderFlags borders) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->push_state();

  view->clip_to_rect(rect);

  // flags
  const bool is_enabled = !flags.has(look::ControlState::disabled);
  const bool is_default = flags.has(look::ControlState::default_button);

  // colors
  const ButtonFrameColors colors =
      button_frame_colors(base, is_enabled, is_default);
  const RgbColor& lighten1 = colors.lighten1;
  const RgbColor& lighten_max = colors.lighten_max;
  const RgbColor& darken1 = colors.darken1;
  const RgbColor& button_bg_color = colors.button_bg_color;
  const RgbColor& dark2_border_color = colors.dark2_border_color;
  const RgbColor& bevel_color1 = colors.bevel_color1;
  const RgbColor& bevel_color2 = colors.bevel_color2;

  if (is_default) {
    if (is_enabled) {
      // dark border
      draw_default_button_border(view, rect, dark2_border_color, borders);

      // bevel
      view->set_high_color(darken1);
      view->stroke_rect(rect);

      rect.inset_by(1, 1);

      // fill
      view->set_high_color(lighten1);
      view->fill_rect(rect);

      rect.inset_by(2, 2);
    } else {
      // dark border
      draw_default_button_border(view, rect, darken1, borders);

      // fill
      view->set_high_color(lighten1);
      view->fill_rect(rect);

      rect.inset_by(3, 3);
    }
  } else {
    // if not default button, inset top and bottom by 1px
    rect.inset_by(1, 0);
  }

  // stroke frame to draw four corners, then write on top
  view->set_high_color(view->ui_color(look::ColorRole::panel_background));
  view->stroke_rect(rect);

  view->begin_line_array(16);

  // external border
  view->add_line(
      Point(rect.left, rect.top + 1), Point(rect.left, rect.bottom - 1),
      borders.has(look::Border::left) ? dark2_border_color : darken1);
  view->add_line(Point(rect.left + 1, rect.top),
                 Point(rect.right - 1, rect.top),
                 borders.has(look::Border::top) ? dark2_border_color : darken1);
  view->add_line(
      Point(rect.right, rect.top + 1), Point(rect.right, rect.bottom - 1),
      borders.has(look::Border::right) ? dark2_border_color : darken1);
  view->add_line(
      Point(rect.left + 1, rect.bottom), Point(rect.right - 1, rect.bottom),
      borders.has(look::Border::bottom) ? dark2_border_color : darken1);

  // inset past external border
  rect.inset_by(1, 1);

  // internal bevel
  view->add_line(rect.left_bottom(), rect.left_top(), bevel_color2);
  view->add_line(rect.left_top(), rect.right_top(), bevel_color2);
  view->add_line(Point(rect.right, rect.top + 1), rect.right_bottom(),
                 bevel_color1);
  view->add_line(rect.right_bottom(), Point(rect.left + 1, rect.bottom),
                 bevel_color1);

  // inset past internal bevel
  rect.inset_by(1, 1);

  // internal gloss outside
  view->add_line(Point(rect.left, rect.bottom + 1), rect.left_top(),
                 lighten_max);  // come down an extra pixel
  view->add_line(rect.left_top(), rect.right_top(), lighten_max);
  view->add_line(rect.right_top(), rect.right_bottom(), base);
  view->add_line(rect.right_bottom(), Point(rect.left + 1, rect.bottom),
                 base);  // compensate for extra pixel

  // inset past gloss outside
  rect.inset_by(1, 1);

  // internal gloss inside
  view->add_line(Point(rect.left, rect.bottom + 1), rect.left_top(),
                 lighten_max);  // come down an extra pixel
  view->add_line(rect.left_top(), rect.right_top(), lighten_max);
  view->add_line(rect.right_top(), rect.right_bottom(), button_bg_color);
  view->add_line(rect.right_bottom(), Point(rect.left + 1, rect.bottom),
                 button_bg_color);  // compensate for extra pixel

  // inset past gloss inside
  rect.inset_by(1, 1);

  view->end_line_array();

  view->pop_state();
}

void BeControlLook::draw_button_background_with_radii(
    CompatView* view, Rect& rect, const Rect& update_rect, float /*unused*/,
    float /*unused*/, float /*unused*/, float /*unused*/, const RgbColor& base,
    bool /* popupIndicator*/, look::ControlStateFlags flags,
    look::BorderFlags /* borders*/, layout::Orientation /* orientation*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // fill the button area
  view->set_high_color(tint_color(base, look::lighten1_tint));
  view->fill_rect(rect);

  const bool is_enabled = !flags.has(look::ControlState::disabled);
  const bool is_activated = flags.has(look::ControlState::activated);

  if (is_enabled && is_activated) {
    // invert if clicked without altering rect
    // NewGUI: B_OP_INVERT has no counterpart (specification 16); the
    // rectangle is darkened with half transparency instead.
    const Rect invert_rect(rect.inset_by_copy(-3, -3));
    RgbColor pressed_color = tint_color(base, look::darken2_tint);
    pressed_color.alpha = 128;
    view->set_high_color(pressed_color);
    view->fill_rect(invert_rect);
  }
}

void BeControlLook::draw_pop_up_marker(CompatView* view, const Rect& rect,
                                       const RgbColor& base,
                                       look::ControlStateFlags flags) {
  const bool is_enabled = !flags.has(look::ControlState::disabled);

  const Point position(rect.right - 8, rect.bottom - 8);
  std::array<Point, 3> triangle;
  triangle[0] = position + Point(-2.5, -0.5);
  triangle[1] = position + Point(2.5, -0.5);
  triangle[2] = position + Point(0.0, 2.0);

  const CompatViewFlags view_flags = view->flags();
  view->set_flags(view_flags | CompatViewFlag::subpixel_precise);

  const RgbColor marker_color = is_enabled
                                    ? tint_color(base, look::darken4_tint)
                                    : tint_color(base, look::darken2_tint);

  view->set_high_color(marker_color);
  view->fill_triangle(triangle[0], triangle[1], triangle[2]);

  view->set_flags(view_flags);
}

}  // namespace ngui::compat
