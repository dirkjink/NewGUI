/*
 * Copyright 2021-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku:
 * src/add-ons/control_look/FlatControlLook/FlatControlLook.cpp (commit
 * b1d497bb69), the part of FlatControlLook that draws the menus: the menu bar,
 * the menu field with its background inside and outside, the menu and the menu
 * item.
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

void FlatControlLook::draw_menu_bar_background(CompatView* view, Rect& rect,
                                               const Rect& update_rect,
                                               const RgbColor& base,
                                               look::ControlStateFlags flags,
                                               look::BorderFlags borders) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // the surface edges

  // colors
  float top_tint = 1.0F;
  float bottom_tint = 1.0F;

  RgbColor custom_color = base;
  // Haiku names it isEnabled, but it holds the disabled state; the port keeps
  // the condition as Haiku draws it.
  const bool is_disabled = flags.has(look::ControlState::disabled);
  const bool is_focused = flags.has(look::ControlState::focused);

  if (is_disabled || is_focused) {
    custom_color = tint_color(ui_color(look::ColorRole::window_tab), 1.0F);
    const RgbColor bevel_color1 = tint_color(custom_color, 1.0F);
    const RgbColor bevel_color2 = tint_color(custom_color, 1.0F);

    top_tint = 1.0F;
    bottom_tint = 1.0F;

    draw_frame(view, rect, bevel_color1, bevel_color1, bevel_color2,
               bevel_color2, borders & look::Border::top);
  } else {
    const RgbColor corner_color = tint_color(custom_color, 1.0F);
    const RgbColor bevel_color_top = tint_color(custom_color, 1.0F);
    const RgbColor bevel_color_left = tint_color(custom_color, 1.0F);
    const RgbColor bevel_color_right_bottom = tint_color(custom_color, 1.0F);

    top_tint = 1.0F;
    bottom_tint = 1.0F;

    draw_frame(view, rect, bevel_color_left, bevel_color_top,
               bevel_color_right_bottom, bevel_color_right_bottom, corner_color,
               corner_color, borders);
  }

  // draw surface top
  fill_gradient(view, rect, custom_color, top_tint, bottom_tint);
}

void FlatControlLook::draw_menu_field_frame(CompatView* view, Rect& rect,
                                            const Rect& update_rect,
                                            const RgbColor& base,
                                            const RgbColor& background,
                                            look::ControlStateFlags flags,
                                            look::BorderFlags borders) {
  draw_button_frame_with_radii(view, rect, update_rect, default_radius,
                               default_radius, default_radius, default_radius,
                               base, background, 1.0F, 1.0F, flags, borders);
}

void FlatControlLook::draw_menu_field_frame(CompatView* view, Rect& rect,
                                            const Rect& update_rect,
                                            float radius, const RgbColor& base,
                                            const RgbColor& background,
                                            look::ControlStateFlags flags,
                                            look::BorderFlags borders) {
  draw_button_frame_with_radii(view, rect, update_rect, radius, radius, radius,
                               radius, base, background, 1.0F, 1.0F, flags,
                               borders);
}

void FlatControlLook::draw_menu_field_frame(
    CompatView* view, Rect& rect, const Rect& update_rect,
    float left_top_radius, float right_top_radius, float left_bottom_radius,
    float right_bottom_radius, const RgbColor& base, const RgbColor& background,
    look::ControlStateFlags flags, look::BorderFlags borders) {
  draw_button_frame_with_radii(view, rect, update_rect, left_top_radius,
                               right_top_radius, left_bottom_radius,
                               right_bottom_radius, base, background, 1.0F,
                               1.0F, flags, borders);
}

void FlatControlLook::draw_menu_field_background(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    bool popup_indicator, look::ControlStateFlags flags) {
  draw_menu_field_background_outside(
      view, rect, update_rect, default_radius, default_radius, default_radius,
      default_radius, base, popup_indicator, flags);
}

void FlatControlLook::draw_menu_field_background(CompatView* view, Rect& rect,
                                                 const Rect& update_rect,
                                                 const RgbColor& base,
                                                 look::ControlStateFlags flags,
                                                 look::BorderFlags borders) {
  draw_menu_field_background_inside(view, rect, update_rect, default_radius,
                                    default_radius, default_radius,
                                    default_radius, base, flags, borders);
}

void FlatControlLook::draw_menu_field_background(
    CompatView* view, Rect& rect, const Rect& update_rect, float radius,
    const RgbColor& base, bool popup_indicator, look::ControlStateFlags flags) {
  draw_menu_field_background_outside(view, rect, update_rect, radius, radius,
                                     radius, radius, base, popup_indicator,
                                     flags);
}

void FlatControlLook::draw_menu_field_background(
    CompatView* view, Rect& rect, const Rect& update_rect,
    float left_top_radius, float right_top_radius, float left_bottom_radius,
    float right_bottom_radius, const RgbColor& base, bool popup_indicator,
    look::ControlStateFlags flags) {
  draw_menu_field_background_outside(
      view, rect, update_rect, left_top_radius, right_top_radius,
      left_bottom_radius, right_bottom_radius, base, popup_indicator, flags);
}

void FlatControlLook::draw_menu_background(CompatView* view, Rect& rect,
                                           const Rect& update_rect,
                                           const RgbColor& base,
                                           look::ControlStateFlags /* flags*/,
                                           look::BorderFlags borders) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // surface top color
  const RgbColor background = tint_color(base, 1.05F);

  // inner bevel colors
  RgbColor bevel_color{};

  bevel_color = tint_color(background, 1.1F);

  // draw inner bevel
  draw_frame(view, rect, bevel_color, bevel_color, bevel_color, bevel_color,
             borders);

  // draw surface top
  view->set_high_color(background);
  view->fill_rect(rect);
}

void FlatControlLook::draw_menu_item_background(CompatView* view, Rect& rect,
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

  // NOLINTNEXTLINE(bugprone-branch-clone): identical branches as in Haiku
  if (flags.has(look::ControlState::activated)) {
    top_tint = 0.9F;
    bottom_tint = 0.95F;
  } else if (flags.has(look::ControlState::disabled)) {
    top_tint = 1.0F;
    bottom_tint = 1.0F;
  } else {
    top_tint = 0.9F;
    bottom_tint = 0.95F;
  }

  const RgbColor bevel_shadow_color = (base.is_dark())
                                          ? tint_color(selected_color, 0.8F)
                                          : tint_color(selected_color, 1.2F);

  // draw surface edges
  draw_frame(view, rect, base, bevel_shadow_color, base, bevel_shadow_color,
             borders);

  // draw surface top
  view->set_low_color(selected_color);
  fill_gradient(view, rect, selected_color, top_tint, bottom_tint);
}

void FlatControlLook::draw_menu_field_background_outside(
    CompatView* view, Rect& rect, const Rect& update_rect,
    float left_top_radius, float right_top_radius, float left_bottom_radius,
    float right_bottom_radius, const RgbColor& base, bool popup_indicator,
    look::ControlStateFlags flags) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  if (popup_indicator) {
    RgbColor indicator_color{};
    if (base.is_dark()) {
      indicator_color = tint_color(base, 0.95F);
    } else {
      indicator_color = tint_color(base, 1.05F);
    }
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
        right_bottom_radius, indicator_color, flags,
        look::Border::top | look::Border::right | look::Border::bottom);

    draw_pop_up_marker(view, right_rect,
                       ui_color(look::ColorRole::menu_item_text), flags);

    // draw a line on the left of the popup frame
    RgbColor bevel_shadow_color = tint_color(indicator_color, 1.3F);
    if (base.is_dark()) {
      bevel_shadow_color = tint_color(indicator_color, 0.9F);
    }
    view->set_high_color(bevel_shadow_color);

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
    draw_menu_field_background_inside(
        view, rect, update_rect, left_top_radius, right_top_radius,
        left_bottom_radius, right_bottom_radius, base, flags,
        look::Border::top | look::Border::right | look::Border::bottom);
  }
}

void FlatControlLook::draw_menu_field_background_inside(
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

  // the frame has the base color on every side
  const RgbColor& frame_color = base;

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
  RgbColor bevel_color2 = tint_color(indicator_base, 0.5F);
  RgbColor bevel_color3 = tint_color(indicator_base, 1.03F);

  // NOLINTNEXTLINE(bugprone-branch-clone): identical branches as in Haiku
  if (flags.has(look::ControlState::disabled)) {
    corner_color = tint_color(indicator_base, 1.0F);
    bevel_color1 = tint_color(indicator_base, 1.0F);
    bevel_color2 = tint_color(indicator_base, 1.0F);
    bevel_color3 = tint_color(indicator_base, 1.0F);
  } else {
    corner_color = tint_color(indicator_base, 1.0F);
    bevel_color1 = tint_color(indicator_base, 1.0F);
    bevel_color2 = tint_color(indicator_base, 1.0F);
    bevel_color3 = tint_color(indicator_base, 1.0F);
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
    ellipse_rect.inset_by(-1.0F, -1.0F);
    ellipse_rect.right = ellipse_rect.left + ellipse_rect.width() * 2;
    ellipse_rect.bottom = ellipse_rect.top + ellipse_rect.height() * 2;

    // draw the frame (again)
    view->set_high_color(frame_color);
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
    ellipse_rect.inset_by(-1.0F, -1.0F);
    ellipse_rect.left = ellipse_rect.right - ellipse_rect.width() * 2;
    ellipse_rect.bottom = ellipse_rect.top + ellipse_rect.height() * 2;

    // draw the frame (again)
    view->set_high_color(frame_color);
    view->fill_ellipse(ellipse_rect);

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
    ellipse_rect.inset_by(-1.0F, -1.0F);
    ellipse_rect.right = ellipse_rect.left + ellipse_rect.width() * 2;
    ellipse_rect.top = ellipse_rect.bottom - ellipse_rect.height() * 2;

    // draw the frame (again)
    view->set_high_color(frame_color);
    view->fill_ellipse(ellipse_rect);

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
    ellipse_rect.inset_by(-1.0F, -1.0F);
    ellipse_rect.left = ellipse_rect.right - ellipse_rect.width() * 2;
    ellipse_rect.top = ellipse_rect.bottom - ellipse_rect.height() * 2;

    // draw the frame (again)
    view->set_high_color(frame_color);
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
