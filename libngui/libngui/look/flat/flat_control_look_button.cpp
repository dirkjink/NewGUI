/*
 * Copyright 2021-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku:
 * src/add-ons/control_look/FlatControlLook/FlatControlLook.cpp (commit
 * b1d497bb69), the part of FlatControlLook that draws the buttons: their
 * frames, corners and backgrounds, with radii, and the pop-up background and
 * marker.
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

void FlatControlLook::draw_button_frame(CompatView* view, Rect& rect,
                                        const Rect& update_rect,
                                        const RgbColor& base,
                                        const RgbColor& background,
                                        look::ControlStateFlags flags,
                                        look::BorderFlags borders) {
  draw_button_frame_with_radii(view, rect, update_rect, default_radius,
                               default_radius, default_radius, default_radius,
                               base, background, 1.0F, 1.0F, flags, borders);
}

void FlatControlLook::draw_button_frame(CompatView* view, Rect& rect,
                                        const Rect& update_rect,
                                        float /* radius*/, const RgbColor& base,
                                        const RgbColor& background,
                                        look::ControlStateFlags flags,
                                        look::BorderFlags borders) {
  draw_button_frame_with_radii(view, rect, update_rect, default_radius,
                               default_radius, default_radius, default_radius,
                               base, background, 1.0F, 1.0F, flags, borders);
}

void FlatControlLook::draw_button_frame(
    CompatView* view, Rect& rect, const Rect& update_rect,
    float /* leftTopRadius*/, float /* rightTopRadius*/,
    float /* leftBottomRadius*/, float /* rightBottomRadius*/,
    const RgbColor& base, const RgbColor& background,
    look::ControlStateFlags flags, look::BorderFlags borders) {
  draw_button_frame_with_radii(view, rect, update_rect, default_radius,
                               default_radius, default_radius, default_radius,
                               base, background, 1.0F, 1.0F, flags, borders);
}

void FlatControlLook::draw_button_background(CompatView* view, Rect& rect,
                                             const Rect& update_rect,
                                             const RgbColor& base,
                                             look::ControlStateFlags flags,
                                             look::BorderFlags borders,
                                             layout::Orientation orientation) {
  draw_button_background_with_radii(
      view, rect, update_rect, default_radius, default_radius, default_radius,
      default_radius, base, false, flags, borders, orientation);
}

void FlatControlLook::draw_button_background(
    CompatView* view, Rect& rect, const Rect& update_rect, float /* radius*/,
    const RgbColor& base, look::ControlStateFlags flags,
    look::BorderFlags borders, layout::Orientation orientation) {
  draw_button_background_with_radii(
      view, rect, update_rect, default_radius, default_radius, default_radius,
      default_radius, base, false, flags, borders, orientation);
}

void FlatControlLook::draw_button_background(
    CompatView* view, Rect& rect, const Rect& update_rect,
    float /* leftTopRadius*/, float /* rightTopRadius*/,
    float /* leftBottomRadius*/, float /* rightBottomRadius*/,
    const RgbColor& base, look::ControlStateFlags flags,
    look::BorderFlags borders, layout::Orientation orientation) {
  draw_button_background_with_radii(
      view, rect, update_rect, default_radius, default_radius, default_radius,
      default_radius, base, false, flags, borders, orientation);
}

void FlatControlLook::draw_button_with_pop_up_background(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    look::ControlStateFlags flags, look::BorderFlags borders,
    layout::Orientation orientation) {
  draw_button_background_with_radii(
      view, rect, update_rect, default_radius, default_radius, default_radius,
      default_radius, base, true, flags, borders, orientation);
}

void FlatControlLook::draw_button_with_pop_up_background(
    CompatView* view, Rect& rect, const Rect& update_rect, float radius,
    const RgbColor& base, look::ControlStateFlags flags,
    look::BorderFlags borders, layout::Orientation orientation) {
  draw_button_background_with_radii(view, rect, update_rect, radius, radius,
                                    radius, radius, base, true, flags, borders,
                                    orientation);
}

void FlatControlLook::draw_button_with_pop_up_background(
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

void FlatControlLook::draw_button_frame_with_radii(
    CompatView* view, Rect& rect, const Rect& update_rect,
    float left_top_radius, float right_top_radius, float left_bottom_radius,
    float right_bottom_radius, const RgbColor& base, const RgbColor& background,
    float /* contrast*/, float /* brightness*/, look::ControlStateFlags flags,
    look::BorderFlags borders) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  const RgbColor custom_color = background;  // custom color for borders
  RgbColor custom_color2 =
      tint_color(ui_color(look::ColorRole::control_text), 0.55F);

  if (custom_color.is_dark()) {
    custom_color2 = tint_color(ui_color(look::ColorRole::control_text), 1.55F);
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
  const RgbColor edge_light_color = background;
  const RgbColor edge_shadow_color = background;
  RgbColor corner_bg_color = background;

  const DrawingMode old_mode = view->drawing_mode();

  if (flags.has(look::ControlState::default_button)) {
    const float tint = (base.is_dark()) ? 1.4F : 0.8F;
    rect.inset_by(1, 1);
    rect.inset_by(1, 1);

    corner_bg_color = tint_color(ui_color(look::ColorRole::window_tab), tint);

    view->set_high_color(
        tint_color(ui_color(look::ColorRole::window_tab), tint));
    view->stroke_round_rect(rect, left_top_radius, left_top_radius);
    rect.inset_by(1, 1);
  } else {
    if (flags.has(look::ControlState::blend_frame)) {
      // set the background color to transparent for the case
      // that we are on the desktop
      corner_bg_color.alpha = 0;
      view->set_drawing_mode(DrawingMode::alpha);
    }
  }

  // frame colors
  RgbColor frame_light_color = custom_color2;
  RgbColor frame_shadow_color = custom_color2;

  if (flags.has(look::ControlState::disabled)) {
    const float tint = (base.is_dark()) ? 1.1F : 0.9F;
    frame_light_color = tint_color(custom_color2, tint);
    frame_shadow_color = tint_color(custom_color2, tint);
  }

  // rounded corners
  draw_button_frame_corners(view, rect, update_rect, left_top_radius,
                            right_top_radius, left_bottom_radius,
                            right_bottom_radius, borders,
                            {.corner_bg_color = corner_bg_color,
                             .edge_light_color = edge_light_color,
                             .edge_shadow_color = edge_shadow_color,
                             .frame_light_color = frame_light_color,
                             .frame_shadow_color = frame_shadow_color});

  // draw outer edge
  if (flags.has(look::ControlState::default_button)) {
    draw_outer_resessed_frame(view, rect, background, 0, 0, flags, borders);
  } else {
    if (flags.has(look::ControlState::focused)) {
      draw_outer_resessed_frame(view, rect, tint_color(background, 1.15F), 0,
                                0);
    } else {
      draw_outer_resessed_frame(view, rect, background, 0, 0, flags, borders);
    }
  }

  view->set_drawing_mode(old_mode);

  // draw frame
  if (flags.has(look::ControlState::blend_frame)) {
    const DrawingMode old_drawing_mode = view->drawing_mode();
    view->set_drawing_mode(DrawingMode::alpha);

    draw_frame(view, rect, frame_light_color, frame_light_color,
               frame_shadow_color, frame_shadow_color, borders);

    view->set_drawing_mode(old_drawing_mode);
  } else {
    draw_frame(view, rect, frame_light_color, frame_light_color,
               frame_shadow_color, frame_shadow_color, borders);
  }

  // restore the clipping constraints of the view
  view->pop_state();
}

// Draws the rounded corners of a button frame and clips them out of the view.
void FlatControlLook::draw_button_frame_corners(
    CompatView* view, const Rect& rect, const Rect& update_rect,
    float left_top_radius, float right_top_radius, float left_bottom_radius,
    float right_bottom_radius, look::BorderFlags borders,
    const ButtonFrameCornerColors& colors) {
  if (borders.has(look::Border::left) && borders.has(look::Border::top) &&
      left_top_radius > 0) {
    // draw left top rounded corner
    Rect left_top_corner(std::floor(rect.left), std::floor(rect.top),
                         std::floor(rect.left + left_top_radius),
                         std::floor(rect.top + left_top_radius));
    const Rect corner_rect(left_top_corner);
    draw_round_corner_frame_left_top(
        view, left_top_corner, update_rect, colors.corner_bg_color,
        colors.edge_shadow_color, colors.frame_light_color);
    view->clip_to_inverse_rect(corner_rect);
  }

  if (borders.has(look::Border::top) && borders.has(look::Border::right) &&
      right_top_radius > 0) {
    // draw right top rounded corner
    Rect right_top_corner(std::floor(rect.right - right_top_radius),
                          std::floor(rect.top), std::floor(rect.right),
                          std::floor(rect.top + right_top_radius));
    const Rect corner_rect(right_top_corner);
    // Light top and left, shadow right and bottom, as in Haiku.
    // NOLINTNEXTLINE(readability-suspicious-call-argument)
    draw_round_corner_frame_right_top(
        view, right_top_corner, update_rect, colors.corner_bg_color,
        colors.edge_shadow_color, colors.edge_light_color,
        colors.frame_light_color, colors.frame_shadow_color);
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
        view, left_bottom_corner, update_rect, colors.corner_bg_color,
        colors.edge_shadow_color, colors.edge_light_color,
        colors.frame_light_color, colors.frame_shadow_color);
    view->clip_to_inverse_rect(corner_rect);
  }

  if (borders.has(look::Border::right) && borders.has(look::Border::bottom) &&
      right_bottom_radius > 0) {
    // draw right bottom rounded corner
    Rect right_bottom_corner(std::floor(rect.right - right_bottom_radius),
                             std::floor(rect.bottom - right_bottom_radius),
                             std::floor(rect.right), std::floor(rect.bottom));
    const Rect corner_rect(right_bottom_corner);
    draw_round_corner_frame_right_bottom(
        view, right_bottom_corner, update_rect, colors.corner_bg_color,
        colors.edge_light_color, colors.frame_shadow_color);
    view->clip_to_inverse_rect(corner_rect);
  }
}

void FlatControlLook::draw_outer_resessed_frame(CompatView* view, Rect& rect,
                                                const RgbColor& base,
                                                float /* contrast*/,
                                                float /* brightness*/,
                                                look::ControlStateFlags flags,
                                                look::BorderFlags borders) {
  const RgbColor edge_light_color = base;
  const RgbColor edge_shadow_color = base;

  if (flags.has(look::ControlState::blend_frame)) {
    // assumes the background has already been painted
    const DrawingMode old_drawing_mode = view->drawing_mode();
    view->set_drawing_mode(DrawingMode::alpha);

    draw_frame(view, rect, edge_shadow_color, edge_shadow_color,
               edge_light_color, edge_light_color, borders);

    view->set_drawing_mode(old_drawing_mode);
  } else {
    draw_frame(view, rect, edge_shadow_color, edge_shadow_color,
               edge_light_color, edge_light_color, borders);
  }
}

void FlatControlLook::draw_button_background_with_radii(
    CompatView* view, Rect& rect, const Rect& update_rect,
    float left_top_radius, float right_top_radius, float left_bottom_radius,
    float right_bottom_radius, const RgbColor& base, bool popup_indicator,
    look::ControlStateFlags flags, look::BorderFlags borders,
    layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // save the clipping constraints of the view
  view->push_state();

  // set clipping constraints to rect (Haiku's comment: updateRect)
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
    // low color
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

void FlatControlLook::draw_non_flat_button_background(
    CompatView* view, Rect& rect, const Rect& update_rect, Region& clipping,
    float left_top_radius, float right_top_radius, float left_bottom_radius,
    float right_bottom_radius, const RgbColor& base, bool popup_indicator,
    look::ControlStateFlags flags, look::BorderFlags borders,
    layout::Orientation orientation) {
  // inner bevel colors
  const RgbColor bevel_light = bevel_light_color(base, flags);
  const RgbColor bevel_shadow = bevel_shadow_color(base, flags);

  // button background color
  const RgbColor button_bg_color = base;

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
    view->begin_line_array(4);

    // shadow along left/top borders
    if (borders.has(look::Border::left)) {
      view->add_line(Point(rect.left, rect.top), Point(rect.left, rect.bottom),
                     button_bg_color);
      rect.left++;
    }
    if (borders.has(look::Border::top)) {
      view->add_line(Point(rect.left, rect.top), Point(rect.right, rect.top),
                     button_bg_color);
      rect.top++;
    }

    // softer shadow along left/top borders
    if (borders.has(look::Border::left)) {
      view->add_line(Point(rect.left, rect.top), Point(rect.left, rect.bottom),
                     button_bg_color);
      rect.left++;
    }
    if (borders.has(look::Border::top)) {
      view->add_line(Point(rect.left, rect.top), Point(rect.right, rect.top),
                     button_bg_color);
      rect.top++;
    }

    view->end_line_array();
  } else {
    draw_frame(view, rect, button_bg_color, button_bg_color, button_bg_color,
               button_bg_color, button_bg_color, button_bg_color, borders);
  }

  if (popup_indicator) {
    Rect indicator_rect(rect);
    rect.right -= button_pop_up_indicator_width;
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

    const RgbColor separator_shadow_color =
        tint_color(base, look::darken1_tint);

    view->begin_line_array(2);

    view->add_line(Point(indicator_rect.left - 2, indicator_rect.top),
                   Point(indicator_rect.left - 2, indicator_rect.bottom),
                   separator_shadow_color);
    view->add_line(Point(indicator_rect.left - 1, indicator_rect.top),
                   Point(indicator_rect.left - 1, indicator_rect.bottom),
                   separator_shadow_color);

    view->end_line_array();

    // draw background and pop-up marker
    draw_menu_field_background_inside(
        view, indicator_rect, update_rect, default_radius, right_top_radius,
        default_radius, right_bottom_radius, base, flags, {});

    if (flags.has(look::ControlState::activated)) {
      indicator_rect.top++;
    }

    draw_pop_up_marker(view, indicator_rect,
                       ui_color(look::ColorRole::menu_item_text), flags);
  }

  // fill in the background
  view->fill_rect(rect, fill_gradient);
}

void FlatControlLook::draw_pop_up_marker(CompatView* view, const Rect& rect,
                                         const RgbColor& base,
                                         look::ControlStateFlags flags) {
  const Point center(std::round((rect.left + rect.right) / 2.0F),
                     std::round((rect.top + rect.bottom) / 2.0F));
  std::array<Point, 3> triangle;
  triangle[0] = center + Point(-2.5F, -0.5F);
  triangle[1] = center + Point(2.5F, -0.5F);
  triangle[2] = center + Point(0.0F, 2.0F);

  const CompatViewFlags view_flags = view->flags();
  view->set_flags(view_flags | CompatViewFlag::subpixel_precise);

  RgbColor mark_color{};
  // As in Haiku.
  // NOLINTNEXTLINE(bugprone-branch-clone)
  if (flags.has(look::ControlState::disabled)) {
    mark_color = tint_color(base, 1.0F);
  } else {
    mark_color = tint_color(base, 1.0F);
  }

  view->set_high_color(mark_color);
  view->fill_triangle(triangle[0], triangle[1], triangle[2]);

  view->set_flags(view_flags);
}

}  // namespace ngui::compat
