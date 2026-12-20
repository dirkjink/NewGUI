/*
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>
 * Copyright 2012-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/HaikuControlLook.cpp (commit
 * b1d497bb69), the part of HaikuControlLook that draws the buttons: their
 * frames and backgrounds, with radii, flat and not flat, and the pop-up
 * background and marker.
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

// Draws the inner bevel of an activated button along its left and top
// borders and insets the rect past it.
void draw_activated_button_bevel(CompatView* view, Rect& rect,
                                 look::BorderFlags borders,
                                 const RgbColor& bevel_light,
                                 const RgbColor& bevel_shadow) {
  view->begin_line_array(4);

  // shadow along left/top borders
  if (borders.has(look::Border::left)) {
    view->add_line(Point(rect.left, rect.top), Point(rect.left, rect.bottom),
                   bevel_light);
    rect.left++;
  }
  if (borders.has(look::Border::top)) {
    view->add_line(Point(rect.left, rect.top), Point(rect.right, rect.top),
                   bevel_light);
    rect.top++;
  }

  // softer shadow along left/top borders
  if (borders.has(look::Border::left)) {
    view->add_line(Point(rect.left, rect.top), Point(rect.left, rect.bottom),
                   bevel_shadow);
    rect.left++;
  }
  if (borders.has(look::Border::top)) {
    view->add_line(Point(rect.left, rect.top), Point(rect.right, rect.top),
                   bevel_shadow);
    rect.top++;
  }

  view->end_line_array();
}

}  // namespace

void HaikuControlLook::draw_button_frame(CompatView* view, Rect& rect,
                                         const Rect& update_rect,
                                         const RgbColor& base,
                                         const RgbColor& background,
                                         look::ControlStateFlags flags,
                                         look::BorderFlags borders) {
  draw_button_frame_with_radii(view, rect, update_rect, 0.0F, 0.0F, 0.0F, 0.0F,
                               base, background, flags, borders);
}

void HaikuControlLook::draw_button_frame(CompatView* view, Rect& rect,
                                         const Rect& update_rect, float radius,
                                         const RgbColor& base,
                                         const RgbColor& background,
                                         look::ControlStateFlags flags,
                                         look::BorderFlags borders) {
  draw_button_frame_with_radii(view, rect, update_rect, radius, radius, radius,
                               radius, base, background, flags, borders);
}

void HaikuControlLook::draw_button_frame(
    CompatView* view, Rect& rect, const Rect& update_rect,
    float left_top_radius, float right_top_radius, float left_bottom_radius,
    float right_bottom_radius, const RgbColor& base, const RgbColor& background,
    look::ControlStateFlags flags, look::BorderFlags borders) {
  draw_button_frame_with_radii(view, rect, update_rect, left_top_radius,
                               right_top_radius, left_bottom_radius,
                               right_bottom_radius, base, background, flags,
                               borders);
}

void HaikuControlLook::draw_button_background(CompatView* view, Rect& rect,
                                              const Rect& update_rect,
                                              const RgbColor& base,
                                              look::ControlStateFlags flags,
                                              look::BorderFlags borders,
                                              layout::Orientation orientation) {
  draw_button_background_with_radii(view, rect, update_rect, 0.0F, 0.0F, 0.0F,
                                    0.0F, base, false, flags, borders,
                                    orientation);
}

void HaikuControlLook::draw_button_background(
    CompatView* view, Rect& rect, const Rect& update_rect, float radius,
    const RgbColor& base, look::ControlStateFlags flags,
    look::BorderFlags borders, layout::Orientation orientation) {
  draw_button_background_with_radii(view, rect, update_rect, radius, radius,
                                    radius, radius, base, false, flags, borders,
                                    orientation);
}

void HaikuControlLook::draw_button_background(
    CompatView* view, Rect& rect, const Rect& update_rect,
    float left_top_radius, float right_top_radius, float left_bottom_radius,
    float right_bottom_radius, const RgbColor& base,
    look::ControlStateFlags flags, look::BorderFlags borders,
    layout::Orientation orientation) {
  draw_button_background_with_radii(view, rect, update_rect, left_top_radius,
                                    right_top_radius, left_bottom_radius,
                                    right_bottom_radius, base, false, flags,
                                    borders, orientation);
}

void HaikuControlLook::draw_button_with_pop_up_background(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    look::ControlStateFlags flags, look::BorderFlags borders,
    layout::Orientation orientation) {
  draw_button_background_with_radii(view, rect, update_rect, 0.0F, 0.0F, 0.0F,
                                    0.0F, base, true, flags, borders,
                                    orientation);
}

void HaikuControlLook::draw_button_with_pop_up_background(
    CompatView* view, Rect& rect, const Rect& update_rect, float radius,
    const RgbColor& base, look::ControlStateFlags flags,
    look::BorderFlags borders, layout::Orientation orientation) {
  draw_button_background_with_radii(view, rect, update_rect, radius, radius,
                                    radius, radius, base, true, flags, borders,
                                    orientation);
}

void HaikuControlLook::draw_button_with_pop_up_background(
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

void HaikuControlLook::draw_button_frame_with_radii(
    CompatView* view, Rect& rect, const Rect& update_rect,
    float left_top_radius, float right_top_radius, float left_bottom_radius,
    float right_bottom_radius, const RgbColor& base, const RgbColor& background,
    look::ControlStateFlags flags, look::BorderFlags borders) {
  if (!rect.is_valid()) {
    return;
  }

  // save the clipping constraints of the view
  view->push_state();

  // set clipping constraints to rect
  view->clip_to_rect(rect);

  // If the button is flat and neither activated nor otherwise highlighted
  // (mouse hovering or focused), draw it flat.
  if (flags.has(look::ControlState::flat) &&
      !flags.has_any((look::ControlState::activated |
                      look::ControlState::partially_activated)) &&
      (!flags.has_any(
           (look::ControlState::hover | look::ControlState::focused)) ||
       flags.has(look::ControlState::disabled))) {
    draw_frame(view, rect, background, background, background, background,
               borders);
    draw_frame(view, rect, background, background, background, background,
               borders);
    view->pop_state();
    return;
  }

  // outer edge colors
  RgbColor edge_light_color{};
  RgbColor edge_shadow_color{};

  // default button frame color
  RgbColor default_indicator_color = ui_color(look::ColorRole::control_border);
  RgbColor corner_bg_color{};

  if (flags.has(look::ControlState::disabled)) {
    default_indicator_color =
        disable_color(default_indicator_color, background);
  }

  const DrawingMode old_mode = view->drawing_mode();

  if (flags.has(look::ControlState::default_button)) {
    corner_bg_color = default_indicator_color;
    edge_light_color = edge_color(default_indicator_color, false, flags);
    edge_shadow_color = edge_color(default_indicator_color, true, flags);

    // draw default button indicator
    // Allow a 1-pixel border of the background to come through.
    rect.inset_by(1, 1);

    view->set_high_color(default_indicator_color);
    view->stroke_round_rect(rect, left_top_radius, left_top_radius);
    rect.inset_by(1, 1);

    view->stroke_round_rect(rect, left_top_radius, left_top_radius);
    rect.inset_by(1, 1);
  } else {
    corner_bg_color = background;
    if (flags.has(look::ControlState::blend_frame)) {
      // set the background color to transparent for the case
      // that we are on the desktop
      corner_bg_color.alpha = 0;
      view->set_drawing_mode(DrawingMode::alpha);
    }

    edge_light_color = edge_color(background, false, flags);
    edge_shadow_color = edge_color(background, true, flags);
  }

  // frame colors
  const RgbColor frame_light = frame_light_color(base, flags);
  const RgbColor frame_shadow = frame_shadow_color(base, flags);

  // rounded corners

  if (borders.has(look::Border::left) && borders.has(look::Border::top) &&
      left_top_radius > 0) {
    // draw left top rounded corner
    Rect left_top_corner(std::floor(rect.left), std::floor(rect.top),
                         std::floor(rect.left + left_top_radius),
                         std::floor(rect.top + left_top_radius));
    const Rect corner_rect(left_top_corner);
    draw_round_corner_frame_left_top(view, left_top_corner, update_rect,
                                     corner_bg_color, edge_shadow_color,
                                     frame_light);
    view->clip_to_inverse_rect(corner_rect);
  }

  if (borders.has(look::Border::top) && borders.has(look::Border::right) &&
      right_top_radius > 0) {
    // draw right top rounded corner
    Rect right_top_corner(std::floor(rect.right - right_top_radius),
                          std::floor(rect.top), std::floor(rect.right),
                          std::floor(rect.top + right_top_radius));
    const Rect corner_rect(right_top_corner);
    draw_round_corner_frame_right_top(
        view, right_top_corner, update_rect, corner_bg_color, edge_shadow_color,
        edge_light_color, frame_light, frame_shadow);
    view->clip_to_inverse_rect(corner_rect);
  }

  if (borders.has(look::Border::left) && borders.has(look::Border::bottom) &&
      left_bottom_radius > 0) {
    // draw left bottom rounded corner
    Rect left_bottom_corner(
        std::floor(rect.left), std::floor(rect.bottom - left_bottom_radius),
        std::floor(rect.left + left_bottom_radius), std::floor(rect.bottom));
    const Rect corner_rect(left_bottom_corner);
    // Light top and left, shadow right and bottom, as in Haiku.
    // NOLINTNEXTLINE(readability-suspicious-call-argument)
    draw_round_corner_frame_left_bottom(
        view, left_bottom_corner, update_rect, corner_bg_color,
        edge_shadow_color, edge_light_color, frame_light, frame_shadow);
    view->clip_to_inverse_rect(corner_rect);
  }

  if (borders.has(look::Border::right) && borders.has(look::Border::bottom) &&
      right_bottom_radius > 0) {
    // draw right bottom rounded corner
    Rect right_bottom_corner(std::floor(rect.right - right_bottom_radius),
                             std::floor(rect.bottom - right_bottom_radius),
                             std::floor(rect.right), std::floor(rect.bottom));
    const Rect corner_rect(right_bottom_corner);
    draw_round_corner_frame_right_bottom(view, right_bottom_corner, update_rect,
                                         corner_bg_color, edge_light_color,
                                         frame_shadow);
    view->clip_to_inverse_rect(corner_rect);
  }

  // draw outer edge
  if (flags.has(look::ControlState::default_button)) {
    draw_outer_resessed_frame(view, rect, default_indicator_color, flags,
                              borders);
  } else {
    draw_outer_resessed_frame(view, rect, background, flags, borders);
  }

  view->set_drawing_mode(old_mode);

  // draw frame
  if (flags.has(look::ControlState::blend_frame)) {
    const DrawingMode old_drawing_mode = view->drawing_mode();
    view->set_drawing_mode(DrawingMode::alpha);

    draw_frame(view, rect, frame_light, frame_light, frame_shadow, frame_shadow,
               borders);

    view->set_drawing_mode(old_drawing_mode);
  } else {
    draw_frame(view, rect, frame_light, frame_light, frame_shadow, frame_shadow,
               borders);
  }

  // restore the clipping constraints of the view
  view->pop_state();
}

void HaikuControlLook::draw_button_background_with_radii(
    CompatView* view, Rect& rect, const Rect& update_rect,
    float left_top_radius, float right_top_radius, float left_bottom_radius,
    float right_bottom_radius, const RgbColor& base, bool popup_indicator,
    look::ControlStateFlags flags, look::BorderFlags borders,
    layout::Orientation orientation) {
  if (!rect.is_valid()) {
    return;
  }

  // save the clipping constraints of the view
  view->push_state();

  // set clipping constraints to rect
  view->clip_to_rect(rect);

  // If the button is flat and neither activated nor otherwise highlighted
  // (mouse hovering or focused), draw it flat.
  if (flags.has(look::ControlState::flat) &&
      !flags.has_any((look::ControlState::activated |
                      look::ControlState::partially_activated)) &&
      (!flags.has_any(
           (look::ControlState::hover | look::ControlState::focused)) ||
       flags.has(look::ControlState::disabled))) {
    // NewGUI: no parent view, so the base color instead of the parent's
    // low color.
    const RgbColor flat_base = base;
    draw_flat_button_background(view, rect, update_rect, flat_base,
                                popup_indicator, flags, borders, orientation);
  } else {
    Region clipping(rect);
    draw_non_flat_button_background(
        view, rect, update_rect, clipping, left_top_radius, right_top_radius,
        left_bottom_radius, right_bottom_radius, base, popup_indicator, flags,
        borders, orientation);
  }

  // restore the clipping constraints of the view
  view->pop_state();
}

void HaikuControlLook::draw_flat_button_background(
    CompatView* view, Rect& rect, const Rect& /* updateRect*/,
    const RgbColor& base, bool popup_indicator, look::ControlStateFlags flags,
    look::BorderFlags borders, layout::Orientation /* orientation*/) {
  draw_frame(view, rect, base, base, base, base, borders);
  // Not an actual frame, but the method insets our rect as needed.

  view->set_high_color(base);
  view->fill_rect(rect);

  if (popup_indicator) {
    Rect indicator_rect(rect);
    rect.right -= compose_spacing(button_pop_up_indicator_width);
    indicator_rect.left = rect.right + 3;
    // 2 pixels for the separator

    view->set_high_color(base);
    view->fill_rect(indicator_rect);

    draw_pop_up_marker(view, indicator_rect, base, flags);
  }
}

void HaikuControlLook::draw_non_flat_button_background(
    CompatView* view, Rect& rect, const Rect& update_rect, Region& clipping,
    float left_top_radius, float right_top_radius, float left_bottom_radius,
    float right_bottom_radius, const RgbColor& base, bool popup_indicator,
    look::ControlStateFlags flags, look::BorderFlags borders,
    layout::Orientation orientation) {
  // inner bevel colors
  const RgbColor bevel_light = bevel_light_color(base, flags);
  const RgbColor bevel_shadow = bevel_shadow_color(base, flags);

  // button corners color
  RgbColor button_corner_color{};
  if (flags.has(look::ControlState::disabled)) {
    button_corner_color = tint_color(base, 0.84F /* lighten "< 1" */);
  } else {
    button_corner_color = tint_color(base, 0.7F /* lighten "< 1" */);
  }

  // surface top gradient
  GradientLinear fill_gradient;
  make_button_gradient(fill_gradient, rect, base, flags, orientation);

  // rounded corners

  if (borders.has(look::Border::left) && borders.has(look::Border::top) &&
      left_top_radius > 0) {
    // draw left top rounded corner
    Rect left_top_corner(std::floor(rect.left), std::floor(rect.top),
                         std::floor(rect.left + left_top_radius - 2.0F),
                         std::floor(rect.top + left_top_radius - 2.0F));
    clipping.exclude(left_top_corner);
    const Rect corner_rect(left_top_corner);
    draw_round_corner_background_left_top(view, left_top_corner, update_rect,
                                          bevel_light, fill_gradient);
    view->clip_to_inverse_rect(corner_rect);
  }

  if (borders.has(look::Border::top) && borders.has(look::Border::right) &&
      right_top_radius > 0) {
    // draw right top rounded corner
    Rect right_top_corner(std::floor(rect.right - right_top_radius + 2.0F),
                          std::floor(rect.top), std::floor(rect.right),
                          std::floor(rect.top + right_top_radius - 2.0F));
    clipping.exclude(right_top_corner);
    const Rect corner_rect(right_top_corner);
    draw_round_corner_background_right_top(view, right_top_corner, update_rect,
                                           bevel_light, bevel_shadow,
                                           fill_gradient);
    view->clip_to_inverse_rect(corner_rect);
  }

  if (borders.has(look::Border::left) && borders.has(look::Border::bottom) &&
      left_bottom_radius > 0) {
    // draw left bottom rounded corner
    Rect left_bottom_corner(std::floor(rect.left),
                            std::floor(rect.bottom - left_bottom_radius + 2.0F),
                            std::floor(rect.left + left_bottom_radius - 2.0F),
                            std::floor(rect.bottom));
    clipping.exclude(left_bottom_corner);
    const Rect corner_rect(left_bottom_corner);
    draw_round_corner_background_left_bottom(view, left_bottom_corner,
                                             update_rect, bevel_light,
                                             bevel_shadow, fill_gradient);
    view->clip_to_inverse_rect(corner_rect);
  }

  if (borders.has(look::Border::right) && borders.has(look::Border::bottom) &&
      right_bottom_radius > 0) {
    // draw right bottom rounded corner
    Rect right_bottom_corner(
        std::floor(rect.right - right_bottom_radius + 2.0F),
        std::floor(rect.bottom - right_bottom_radius + 2.0F),
        std::floor(rect.right), std::floor(rect.bottom));
    clipping.exclude(right_bottom_corner);
    const Rect corner_rect(right_bottom_corner);
    draw_round_corner_background_right_bottom(
        view, right_bottom_corner, update_rect, bevel_shadow, fill_gradient);
    view->clip_to_inverse_rect(corner_rect);
  }

  // draw inner bevel

  if (flags.has(look::ControlState::activated)) {
    draw_activated_button_bevel(view, rect, borders, bevel_light, bevel_shadow);
  } else {
    draw_frame(view, rect, bevel_light, bevel_light, bevel_shadow, bevel_shadow,
               button_corner_color, button_corner_color, borders);
  }

  if (popup_indicator) {
    Rect indicator_rect(rect);
    rect.right -= compose_spacing(button_pop_up_indicator_width);
    indicator_rect.left = rect.right + 3;
    // 2 pixels for the separator

    // Even when depressed we want the pop-up indicator background and
    // separator to cover the area up to the top.
    if (flags.has(look::ControlState::activated)) {
      indicator_rect.top--;
    }

    // draw the separator
    RgbColor separator_base_color = base;
    if (flags.has(look::ControlState::activated)) {
      separator_base_color = tint_color(base, look::darken1_tint);
    }

    const RgbColor separator_light_color =
        edge_color(separator_base_color, true, flags);
    const RgbColor separator_shadow_color =
        edge_color(separator_base_color, false, flags);

    view->begin_line_array(2);

    view->add_line(Point(indicator_rect.left - 2, indicator_rect.top),
                   Point(indicator_rect.left - 2, indicator_rect.bottom),
                   separator_shadow_color);
    view->add_line(Point(indicator_rect.left - 1, indicator_rect.top),
                   Point(indicator_rect.left - 1, indicator_rect.bottom),
                   separator_light_color);

    view->end_line_array();

    // draw background and pop-up marker
    draw_menu_field_background_inside(view, indicator_rect, update_rect, 0.0F,
                                      right_top_radius, 0.0F,
                                      right_bottom_radius, base, flags, {});

    if (flags.has(look::ControlState::activated)) {
      indicator_rect.top++;
    }

    draw_pop_up_marker(view, indicator_rect, base, flags);
  }

  // fill in the background
  view->fill_rect(rect, fill_gradient);
}

void HaikuControlLook::draw_pop_up_marker(CompatView* view, const Rect& rect,
                                          const RgbColor& base,
                                          look::ControlStateFlags flags) {
  const Point center(std::round((rect.left + rect.right) / 2.0F),
                     std::round((rect.top + rect.bottom) / 2.0F));
  const float metric = std::round(rect.width() * 3.125F) / 10.0F;
  const float offset = std::ceil((metric * 0.2F) * 10.0F) / 10.0F;
  std::array<Point, 3> triangle;
  triangle[0] = center + Point(-metric, -offset);
  triangle[1] = center + Point(metric, -offset);
  triangle[2] = center + Point(0.0, metric * 0.8F);

  const CompatViewFlags view_flags = view->flags();
  view->set_flags(view_flags | CompatViewFlag::subpixel_precise);

  RgbColor mark_color{};
  if (flags.has(look::ControlState::disabled)) {
    mark_color = tint_color(base, 1.35F);
  } else {
    mark_color = tint_color(base, 1.65F);
  }

  view->set_high_color(mark_color);
  view->fill_triangle(triangle[0], triangle[1], triangle[2]);

  view->set_flags(view_flags);
}

}  // namespace ngui::compat
