/*
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>
 * Copyright 2012-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/HaikuControlLook.cpp (commit
 * b1d497bb69), the part of HaikuControlLook that draws the menus: the menu bar,
 * the menu field with its background inside and outside, the menu and the menu
 * item.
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

void HaikuControlLook::draw_menu_bar_background(CompatView* view, Rect& rect,
                                                const Rect& update_rect,
                                                const RgbColor& base,
                                                look::ControlStateFlags flags,
                                                look::BorderFlags borders) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // the surface edges

  // colors
  float top_tint = 0.0F;
  float bottom_tint = 0.0F;

  if (flags.has(look::ControlState::activated)) {
    const RgbColor bevel_color1 = tint_color(base, 1.40F);
    const RgbColor bevel_color2 = tint_color(base, 1.25);

    top_tint = 1.25;
    bottom_tint = 1.20F;

    draw_frame(view, rect, bevel_color1, bevel_color1, bevel_color2,
               bevel_color2, borders & look::Border::top);
  } else {
    const RgbColor corner_color = tint_color(base, 0.9F);
    const RgbColor bevel_color_top = tint_color(base, 0.5);
    const RgbColor bevel_color_left = tint_color(base, 0.7F);
    const RgbColor bevel_color_right_bottom = tint_color(base, 1.08F);

    top_tint = 0.69F;
    bottom_tint = 1.03F;

    draw_frame(view, rect, bevel_color_left, bevel_color_top,
               bevel_color_right_bottom, bevel_color_right_bottom, corner_color,
               corner_color, borders);
  }

  // draw surface top
  fill_gradient(view, rect, base, top_tint, bottom_tint);
}

void HaikuControlLook::draw_menu_field_frame(CompatView* view, Rect& rect,
                                             const Rect& update_rect,
                                             const RgbColor& base,
                                             const RgbColor& background,
                                             look::ControlStateFlags flags,
                                             look::BorderFlags borders) {
  draw_button_frame_with_radii(view, rect, update_rect, 0.0F, 0.0F, 0.0F, 0.0F,
                               base, background, flags, borders);
}

void HaikuControlLook::draw_menu_field_frame(CompatView* view, Rect& rect,
                                             const Rect& update_rect,
                                             float radius, const RgbColor& base,
                                             const RgbColor& background,
                                             look::ControlStateFlags flags,
                                             look::BorderFlags borders) {
  draw_button_frame_with_radii(view, rect, update_rect, radius, radius, radius,
                               radius, base, background, flags, borders);
}

void HaikuControlLook::draw_menu_field_frame(
    CompatView* view, Rect& rect, const Rect& update_rect,
    float left_top_radius, float right_top_radius, float left_bottom_radius,
    float right_bottom_radius, const RgbColor& base, const RgbColor& background,
    look::ControlStateFlags flags, look::BorderFlags borders) {
  draw_button_frame_with_radii(view, rect, update_rect, left_top_radius,
                               right_top_radius, left_bottom_radius,
                               right_bottom_radius, base, background, flags,
                               borders);
}

void HaikuControlLook::draw_menu_field_background(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    bool popup_indicator, look::ControlStateFlags flags) {
  draw_menu_field_background_outside(view, rect, update_rect, 0.0F, 0.0F, 0.0F,
                                     0.0F, base, popup_indicator, flags);
}

void HaikuControlLook::draw_menu_field_background(CompatView* view, Rect& rect,
                                                  const Rect& update_rect,
                                                  const RgbColor& base,
                                                  look::ControlStateFlags flags,
                                                  look::BorderFlags borders) {
  draw_menu_field_background_inside(view, rect, update_rect, 0.0F, 0.0F, 0.0F,
                                    0.0F, base, flags, borders);
}

void HaikuControlLook::draw_menu_field_background(
    CompatView* view, Rect& rect, const Rect& update_rect, float radius,
    const RgbColor& base, bool popup_indicator, look::ControlStateFlags flags) {
  draw_menu_field_background_outside(view, rect, update_rect, radius, radius,
                                     radius, radius, base, popup_indicator,
                                     flags);
}

void HaikuControlLook::draw_menu_field_background(
    CompatView* view, Rect& rect, const Rect& update_rect,
    float left_top_radius, float right_top_radius, float left_bottom_radius,
    float right_bottom_radius, const RgbColor& base, bool popup_indicator,
    look::ControlStateFlags flags) {
  draw_menu_field_background_outside(
      view, rect, update_rect, left_top_radius, right_top_radius,
      left_bottom_radius, right_bottom_radius, base, popup_indicator, flags);
}

void HaikuControlLook::draw_menu_background(CompatView* view, Rect& rect,
                                            const Rect& update_rect,
                                            const RgbColor& base,
                                            look::ControlStateFlags flags,
                                            look::BorderFlags borders) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // inner bevel colors
  RgbColor bevel_light_color{};
  RgbColor bevel_shadow_color{};

  if (flags.has(look::ControlState::disabled)) {
    bevel_light_color = tint_color(base, 0.80F);
    bevel_shadow_color = tint_color(base, 1.07F);
  } else {
    bevel_light_color = tint_color(base, 0.6F);
    bevel_shadow_color = tint_color(base, 1.12F);
  }

  // draw inner bevel
  draw_frame(view, rect, bevel_light_color, bevel_light_color,
             bevel_shadow_color, bevel_shadow_color, borders);

  // draw surface top
  view->set_high_color(base);
  view->fill_rect(rect);
}

void HaikuControlLook::draw_menu_item_background(CompatView* view, Rect& rect,
                                                 const Rect& update_rect,
                                                 const RgbColor& base,
                                                 look::ControlStateFlags flags,
                                                 look::BorderFlags borders) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // surface edges
  float top_tint = 0.0F;
  float bottom_tint = 0.0F;
  const RgbColor selected_color = base;

  if (flags.has(look::ControlState::activated)) {
    top_tint = 0.9F;
    bottom_tint = 1.05F;
  } else if (flags.has(look::ControlState::disabled)) {
    top_tint = 0.80F;
    bottom_tint = 1.07F;
  } else {
    top_tint = 0.6F;
    bottom_tint = 1.12F;
  }

  const RgbColor bevel_light_color = tint_color(selected_color, top_tint);
  const RgbColor bevel_shadow_color = tint_color(selected_color, bottom_tint);

  // draw surface edges
  draw_frame(view, rect, bevel_light_color, bevel_light_color,
             bevel_shadow_color, bevel_shadow_color, borders);

  // draw surface top
  view->set_low_color(selected_color);
  // The selected tab inverts the gradient, as in Haiku.
  // NOLINTNEXTLINE(readability-suspicious-call-argument)
  fill_gradient(view, rect, selected_color, bottom_tint, top_tint);
}

void HaikuControlLook::draw_menu_field_background_outside(
    CompatView* view, Rect& rect, const Rect& update_rect,
    float left_top_radius, float right_top_radius, float left_bottom_radius,
    float right_bottom_radius, const RgbColor& base, bool popup_indicator,
    look::ControlStateFlags flags) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  if (popup_indicator) {
    const float indicator_width =
        compose_spacing(button_pop_up_indicator_width);
    const float spacing =
        (indicator_width <= 11.0F) ? 1.0F : std::round(indicator_width / 11.0F);

    Rect left_rect(rect);
    left_rect.right -= indicator_width - spacing;

    Rect right_rect(rect);
    right_rect.left = right_rect.right - (indicator_width - spacing * 2);

    draw_menu_field_background_inside(
        view, left_rect, update_rect, left_top_radius, 0.0F, left_bottom_radius,
        0.0F, base, flags,
        look::Border::left | look::Border::top | look::Border::bottom);

    draw_menu_field_background_inside(
        view, right_rect, update_rect, 0.0F, right_top_radius, 0.0F,
        right_bottom_radius, base, flags,
        look::Border::top | look::Border::right | look::Border::bottom);

    draw_pop_up_marker(view, right_rect, base, flags);

    // draw a line on the left of the popup frame
    const RgbColor bevel_shadow = bevel_shadow_color(base, flags);
    view->set_high_color(bevel_shadow);
    const Point left_top_corner(std::floor(right_rect.left - spacing),
                                std::floor(right_rect.top - spacing));
    const Point left_bottom_corner(std::floor(right_rect.left - spacing),
                                   std::floor(right_rect.bottom + spacing));
    for (int i = 0; static_cast<float>(i) < spacing; i++) {
      const Point offset(static_cast<float>(i), 0);
      view->stroke_line(left_top_corner + offset, left_bottom_corner + offset);
    }

    rect = left_rect;
  } else {
    draw_menu_field_background_inside(view, rect, update_rect, left_top_radius,
                                      right_top_radius, left_bottom_radius,
                                      right_bottom_radius, base, flags);
  }
}

void HaikuControlLook::draw_menu_field_background_inside(
    CompatView* view, Rect& rect, const Rect& update_rect,
    float left_top_radius, float right_top_radius, float left_bottom_radius,
    float right_bottom_radius, const RgbColor& base,
    look::ControlStateFlags flags, look::BorderFlags borders) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // save the clipping constraints of the view
  view->push_state();

  // set clipping constraints to rect
  view->clip_to_rect(rect);

  // frame colors
  const RgbColor frame_light = frame_light_color(base, flags);
  const RgbColor frame_shadow = frame_shadow_color(base, flags);

  // indicator background color
  RgbColor indicator_base{};
  if (borders.has(look::Border::left)) {
    indicator_base = base;
  } else {
    if (flags.has(look::ControlState::disabled)) {
      indicator_base = tint_color(base, 1.05F);
    } else {
      indicator_base = tint_color(base, 1.12F);
    }
  }

  // bevel colors
  RgbColor corner_color = tint_color(indicator_base, 0.85F);
  RgbColor bevel_color1 = tint_color(indicator_base, 0.3F);
  RgbColor bevel_color2 = tint_color(indicator_base, 0.5);
  RgbColor bevel_color3 = tint_color(indicator_base, 1.03F);

  if (flags.has(look::ControlState::disabled)) {
    corner_color = tint_color(indicator_base, 0.8F);
    bevel_color1 = tint_color(indicator_base, 0.7F);
    bevel_color2 = tint_color(indicator_base, 0.8F);
    bevel_color3 = tint_color(indicator_base, 1.01F);
  } else {
    corner_color = tint_color(indicator_base, 0.85F);
    bevel_color1 = tint_color(indicator_base, 0.3F);
    bevel_color2 = tint_color(indicator_base, 0.5);
    bevel_color3 = tint_color(indicator_base, 1.03F);
  }

  // surface top gradient
  GradientLinear fill_gradient;
  make_button_gradient(fill_gradient, rect, indicator_base, flags);

  // rounded corners

  if (borders.has(look::Border::left) && borders.has(look::Border::top) &&
      left_top_radius > 0) {
    // draw left top rounded corner
    Rect left_top_corner(std::floor(rect.left), std::floor(rect.top),
                         std::floor(rect.left + left_top_radius - 2.0F),
                         std::floor(rect.top + left_top_radius - 2.0F));
    const Rect corner_rect(left_top_corner);

    view->push_state();
    view->clip_to_rect(corner_rect);

    Rect ellipse_rect(left_top_corner);
    ellipse_rect.inset_by(-1.0, -1.0);
    ellipse_rect.right = ellipse_rect.left + ellipse_rect.width() * 2;
    ellipse_rect.bottom = ellipse_rect.top + ellipse_rect.height() * 2;

    // draw the frame (again)
    view->set_high_color(frame_light);
    view->fill_ellipse(ellipse_rect);

    // draw the bevel and background
    draw_round_corner_background_left_top(view, left_top_corner, update_rect,
                                          bevel_color1, fill_gradient);

    view->pop_state();
    view->clip_to_inverse_rect(corner_rect);
  }

  if (borders.has(look::Border::top) && borders.has(look::Border::right) &&
      right_top_radius > 0) {
    // draw right top rounded corner
    Rect right_top_corner(std::floor(rect.right - right_top_radius + 2.0F),
                          std::floor(rect.top), std::floor(rect.right),
                          std::floor(rect.top + right_top_radius - 2.0F));
    const Rect corner_rect(right_top_corner);

    view->push_state();
    view->clip_to_rect(corner_rect);

    Rect ellipse_rect(right_top_corner);
    ellipse_rect.inset_by(-1.0, -1.0);
    ellipse_rect.left = ellipse_rect.right - ellipse_rect.width() * 2;
    ellipse_rect.bottom = ellipse_rect.top + ellipse_rect.height() * 2;

    // draw the frame (again)
    if (frame_light == frame_shadow) {
      view->set_high_color(frame_light);
      view->fill_ellipse(ellipse_rect);
    } else {
      GradientLinear gradient;
      gradient.add_color(frame_light, 0);
      gradient.add_color(frame_shadow, 255);
      gradient.set_start(right_top_corner.left_top());
      gradient.set_end(right_top_corner.right_bottom());
      view->fill_ellipse(ellipse_rect, gradient);
    }

    // draw the bevel and background
    draw_round_corner_background_right_top(view, right_top_corner, update_rect,
                                           bevel_color1, bevel_color3,
                                           fill_gradient);

    view->pop_state();
    view->clip_to_inverse_rect(corner_rect);
  }

  if (borders.has(look::Border::left) && borders.has(look::Border::bottom) &&
      left_bottom_radius > 0) {
    // draw left bottom rounded corner
    Rect left_bottom_corner(std::floor(rect.left),
                            std::floor(rect.bottom - left_bottom_radius + 2.0F),
                            std::floor(rect.left + left_bottom_radius - 2.0F),
                            std::floor(rect.bottom));
    const Rect corner_rect(left_bottom_corner);

    view->push_state();
    view->clip_to_rect(corner_rect);

    Rect ellipse_rect(left_bottom_corner);
    ellipse_rect.inset_by(-1.0, -1.0);
    ellipse_rect.right = ellipse_rect.left + ellipse_rect.width() * 2;
    ellipse_rect.top = ellipse_rect.bottom - ellipse_rect.height() * 2;

    // draw the frame (again)
    if (frame_light == frame_shadow) {
      view->set_high_color(frame_light);
      view->fill_ellipse(ellipse_rect);
    } else {
      GradientLinear gradient;
      gradient.add_color(frame_light, 0);
      gradient.add_color(frame_shadow, 255);
      gradient.set_start(left_bottom_corner.left_top());
      gradient.set_end(left_bottom_corner.right_bottom());
      view->fill_ellipse(ellipse_rect, gradient);
    }

    // draw the bevel and background
    draw_round_corner_background_left_bottom(view, left_bottom_corner,
                                             update_rect, bevel_color2,
                                             bevel_color3, fill_gradient);

    view->pop_state();
    view->clip_to_inverse_rect(corner_rect);
  }

  if (borders.has(look::Border::right) && borders.has(look::Border::bottom) &&
      right_bottom_radius > 0) {
    // draw right bottom rounded corner
    Rect right_bottom_corner(
        std::floor(rect.right - right_bottom_radius + 2.0F),
        std::floor(rect.bottom - right_bottom_radius + 2.0F),
        std::floor(rect.right), std::floor(rect.bottom));
    const Rect corner_rect(right_bottom_corner);

    view->push_state();
    view->clip_to_rect(corner_rect);

    Rect ellipse_rect(right_bottom_corner);
    ellipse_rect.inset_by(-1.0, -1.0);
    ellipse_rect.left = ellipse_rect.right - ellipse_rect.width() * 2;
    ellipse_rect.top = ellipse_rect.bottom - ellipse_rect.height() * 2;

    // draw the frame (again)
    view->set_high_color(frame_shadow);
    view->fill_ellipse(ellipse_rect);

    // draw the bevel and background
    draw_round_corner_background_right_bottom(
        view, right_bottom_corner, update_rect, bevel_color3, fill_gradient);

    view->pop_state();
    view->clip_to_inverse_rect(corner_rect);
  }

  // draw the bevel
  draw_frame(view, rect, bevel_color2, bevel_color1, bevel_color3, bevel_color3,
             corner_color, corner_color, borders);

  // fill in the background
  view->fill_rect(rect, fill_gradient);

  // restore the clipping constraints of the view
  view->pop_state();
}

}  // namespace ngui::compat
