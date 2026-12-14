/*
 * Copyright 2021-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/add-ons/control_look/FlatControlLook/
 * FlatControlLook.cpp (commit b1d497bb69), the flat control look derived
 * from HaikuControlLook, line by line over the internal compatibility layer
 * (specification 17, 23.2: M13-Flat). The adapter PortedLook makes an
 * ngui::look::ControlLook of it.
 *
 * Changes to the original, each marked with "NewGUI:" in the code:
 * - It is built into the toolkit, not an add-on: no instantiate_control_look().
 * - No parent view: a flat button takes its base color instead of the
 *   parent's low color, as in HaikuControlLook.
 * - ui_color() without a view reads the Palette given to the constructor.
 * - DrawSliderBar() fills each side of the thumb with its own color, as
 *   HaikuControlLook does; Haiku's flat look swaps them.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 *      Nahuel Tello, ntello@unarix.com.ar
 */

/*! FlatControlLook flat Haiku */

#include <libngui/look/flat/private/flat_control_look.hpp>

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/gradient.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/compat/private/region.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/haiku/private/haiku_control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>

#include <array>
#include <cmath>
#include <cstdint>

namespace ngui::compat {

// NewGUI: kEdgeBevelLightTint, kEdgeBevelShadowTint (both 1.0) and
// kHoverTintFactor (0.55) are left out; Haiku defines them but does not use
// them here.
const static float default_radius = 3.0F;

static const float button_pop_up_indicator_width = 11;

namespace {

// Draws the dots knob of a scroll bar thumb.
void draw_scroll_bar_thumb_dots(CompatView* view, const Rect& rect,
                                layout::Orientation orientation,
                                const RgbColor& knob_light,
                                const RgbColor& knob_dark) {
  // draw dots on the scroll bar thumb
  const float hcenter = rect.left + (rect.width() / 2);
  const float vmiddle = rect.top + (rect.height() / 2);
  const Rect knob(hcenter, vmiddle, hcenter, vmiddle);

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

FlatControlLook::FlatControlLook(const text::TextSystem& text,
                                 const look::Palette& palette)
    : HaikuControlLook(text, palette) {}

FlatControlLook::~FlatControlLook() = default;

// #pragma mark -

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
  const bool is_enabled = flags.has(look::ControlState::disabled);
  const bool is_focused = flags.has(look::ControlState::focused);

  if (is_enabled || is_focused) {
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

  // NewGUI: unused in Haiku as well
  // bool isEnabled = (flags & B_DISABLED) == 0;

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

  knob_style = look::KnobStyle::lines;  // Hard set of the knobstyle

  // draw knob style
  if (knob_style != look::KnobStyle::none && is_enabled) {
    const RgbColor knob_light = is_enabled ? tint_color(thumb_color, 0.4F)
                                           : tint_color(base_panel, 1.1F);
    const RgbColor knob_dark = is_enabled ? tint_color(thumb_color, 1.6F)
                                          : tint_color(base_panel, 1.2F);

    if (knob_style == look::KnobStyle::dots) {
      draw_scroll_bar_thumb_dots(view, rect, orientation, knob_light,
                                 knob_dark);
      // NOLINTNEXTLINE(bugprone-redundant-branch-condition): as in Haiku
    } else if (knob_style == look::KnobStyle::lines && is_enabled) {
      draw_scroll_bar_thumb_lines(view, rect, orientation, knob_light,
                                  knob_dark);
    }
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

RgbColor FlatControlLook::slider_bar_color(const RgbColor& base) {
  return base.is_light()
             ? tint_color(ui_color(look::ColorRole::panel_background), 1.05F)
             : tint_color(ui_color(look::ColorRole::panel_background), 0.95F);
}

void FlatControlLook::draw_slider_bar(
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
        floorf(rect.left + 2 + ((rect.width() - 2) * slider_scale));
    left_bar_side.right = slider_position - 1;
    right_bar_side.left = slider_position;
  } else {
    // NOTE: position is reverse of coords
    slider_position =
        floorf(rect.top + 2 + ((rect.height() - 2) * (1.0F - slider_scale)));
    left_bar_side.top = slider_position;
    right_bar_side.bottom = slider_position - 1;
  }

  // fill the background for the corners, exclude the middle bar for now
  // NewGUI: each side in its own fill color, as HaikuControlLook does;
  // Haiku's flat look swaps them (the fill color right of the thumb).
  view->push_state();
  view->clip_to_rect(left_bar_side);

  draw_slider_bar(view, rect, update_rect, base, left_fill_color, flags,
                  orientation);

  view->pop_state();

  view->push_state();
  view->clip_to_rect(right_bar_side);

  draw_slider_bar(view, rect, update_rect, base, right_fill_color, flags,
                  orientation);

  // restore the clipping constraints of the view
  view->pop_state();
}

void FlatControlLook::draw_slider_bar(CompatView* view, Rect rect,
                                      const Rect& update_rect,
                                      const RgbColor& base, RgbColor fill_color,
                                      look::ControlStateFlags flags,
                                      layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // separate the rect into corners
  Rect left_corner(rect);
  Rect right_corner(rect);
  Rect bar_rect(rect);

  if (orientation == layout::Orientation::horizontal) {
    left_corner.right = left_corner.left + left_corner.height();
    right_corner.left = right_corner.right - right_corner.height();
    bar_rect.left += ceilf(bar_rect.height() / 2);
    bar_rect.right -= ceilf(bar_rect.height() / 2);
  } else {
    left_corner.bottom = left_corner.top + left_corner.width();
    right_corner.top = right_corner.bottom - right_corner.width();
    bar_rect.top += ceilf(bar_rect.width() / 2);
    bar_rect.bottom -= ceilf(bar_rect.width() / 2);
  }

  // fill the background for the corners, exclude the middle bar for now
  view->push_state();
  view->clip_to_rect(rect);
  view->clip_to_inverse_rect(bar_rect);

  if (!flags.has(look::ControlState::blend_frame)) {
    view->set_high_color(base);
    view->fill_rect(rect);
  }

  // figure out the tints to be used
  float edge_light_tint = 0.0F;
  float edge_shadow_tint = 0.0F;
  float frame_light_tint = 0.0F;
  float frame_shadow_tint = 0.0F;
  float fill_light_tint = 0.0F;
  float fill_shadow_tint = 0.0F;
  std::uint8_t edge_light_alpha = 0;
  std::uint8_t edge_shadow_alpha = 0;
  std::uint8_t frame_light_alpha = 0;
  std::uint8_t frame_shadow_alpha = 0;

  if (flags.has(look::ControlState::disabled)) {
    edge_light_tint = 1.0F;
    edge_shadow_tint = 1.0F;
    frame_light_tint = 1.05F;
    frame_shadow_tint = 1.05F;
    fill_light_tint = 0.8F;
    fill_shadow_tint = 0.8F;
    edge_light_alpha = 12;
    edge_shadow_alpha = 12;
    frame_light_alpha = 40;
    frame_shadow_alpha = 45;

    fill_color.red = std::uint8_t((static_cast<float>(fill_color.red) * 0.4F) +
                                  (static_cast<float>(base.red) * 0.6F));
    fill_color.green =
        std::uint8_t((static_cast<float>(fill_color.green) * 0.4F) +
                     (static_cast<float>(base.green) * 0.6F));
    fill_color.blue =
        std::uint8_t((static_cast<float>(fill_color.blue) * 0.4F) +
                     (static_cast<float>(base.blue) * 0.6F));
  } else {
    edge_light_tint = 1.1F;
    edge_shadow_tint = 1.1F;
    if (base.is_dark()) {
      frame_light_tint = 0.8F;
      frame_shadow_tint = 0.8F;
    } else {
      frame_light_tint = 1.2F;
      frame_shadow_tint = 1.2F;
    }
    fill_light_tint = 0.85F;
    fill_shadow_tint = 0.9F;
    edge_light_alpha = 15;
    edge_shadow_alpha = 15;
    frame_light_alpha = 102;
    frame_shadow_alpha = 117;
  }

  RgbColor edge_light_color{};
  RgbColor edge_shadow_color{};
  RgbColor frame_light_color{};
  RgbColor frame_shadow_color{};
  const RgbColor fill_light_color = tint_color(fill_color, fill_light_tint);
  const RgbColor fill_shadow_color = tint_color(fill_color, fill_shadow_tint);

  const DrawingMode old_mode = view->drawing_mode();

  if (flags.has(look::ControlState::blend_frame)) {
    edge_light_color = RgbColor{
        .red = 255, .green = 255, .blue = 255, .alpha = edge_light_alpha};
    edge_shadow_color =
        RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = edge_shadow_alpha};
    frame_light_color =
        RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = frame_light_alpha};
    frame_shadow_color =
        RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = frame_shadow_alpha};

    view->set_drawing_mode(DrawingMode::alpha);
  } else {
    edge_light_color = tint_color(base, edge_light_tint);
    edge_shadow_color = tint_color(base, edge_shadow_tint);
    frame_light_color = tint_color(fill_color, frame_light_tint);
    frame_shadow_color = tint_color(fill_color, frame_shadow_tint);
  }

  if (orientation == layout::Orientation::horizontal) {
    draw_round_bar_corner(
        view, left_corner, update_rect, edge_light_color, edge_shadow_color,
        frame_light_color, frame_shadow_color, fill_light_color,
        fill_shadow_color, 1.0F, 1.0F, 0.0F, -1.0F, orientation);

    draw_round_bar_corner(
        view, right_corner, update_rect, edge_light_color, edge_shadow_color,
        frame_light_color, frame_shadow_color, fill_light_color,
        fill_shadow_color, 0.0F, 1.0F, -1.0F, -1.0F, orientation);
  } else {
    draw_round_bar_corner(
        view, left_corner, update_rect, edge_light_color, edge_shadow_color,
        frame_light_color, frame_shadow_color, fill_light_color,
        fill_shadow_color, 1.0F, 1.0F, -1.0F, 0.0F, orientation);

    draw_round_bar_corner(
        view, right_corner, update_rect, edge_light_color, edge_shadow_color,
        frame_light_color, frame_shadow_color, fill_light_color,
        fill_shadow_color, 1.0F, 0.0F, -1.0F, -1.0F, orientation);
  }

  view->pop_state();

  view->begin_line_array(4);
  if (orientation == layout::Orientation::horizontal) {
    view->add_line(bar_rect.left_top(), bar_rect.right_top(),
                   edge_shadow_color);
    view->add_line(bar_rect.left_bottom(), bar_rect.right_bottom(),
                   edge_light_color);
    bar_rect.inset_by(0, 1);
    view->add_line(bar_rect.left_top(), bar_rect.right_top(),
                   frame_shadow_color);
    view->add_line(bar_rect.left_bottom(), bar_rect.right_bottom(),
                   frame_light_color);
    bar_rect.inset_by(0, 1);
  } else {
    view->add_line(bar_rect.left_top(), bar_rect.left_bottom(),
                   edge_shadow_color);
    view->add_line(bar_rect.right_top(), bar_rect.right_bottom(),
                   edge_light_color);
    bar_rect.inset_by(1, 0);
    view->add_line(bar_rect.left_top(), bar_rect.left_bottom(),
                   frame_shadow_color);
    view->add_line(bar_rect.right_top(), bar_rect.right_bottom(),
                   frame_light_color);
    bar_rect.inset_by(1, 0);
  }
  view->end_line_array();

  view->set_drawing_mode(old_mode);

  fill_gradient(view, bar_rect, fill_color, fill_shadow_tint, fill_light_tint,
                orientation);
}

void FlatControlLook::draw_slider_thumb(CompatView* view, Rect& rect,
                                        const Rect& update_rect,
                                        const RgbColor& base,
                                        look::ControlStateFlags flags,
                                        layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  const RgbColor thumb_color =
      tint_color(ui_color(look::ColorRole::scroll_bar_thumb), 1.0F);

  // figure out frame color
  RgbColor frame_light_color{};
  RgbColor frame_shadow_color{};
  RgbColor shadow_color{};

  if (base.is_light()) {
    shadow_color = tint_color(ui_color(look::ColorRole::control_text), 0.5F);
  } else {
    shadow_color = tint_color(ui_color(look::ColorRole::control_text), 1.55F);
  }

  if (flags.has(look::ControlState::focused)) {
    // focused
    frame_light_color = ui_color(look::ColorRole::keyboard_navigation);
    frame_shadow_color = frame_light_color;
  } else {
    // figure out the tints to be used
    float frame_light_tint = 0.0F;
    float frame_shadow_tint = 0.0F;

    if (flags.has(look::ControlState::disabled)) {
      frame_light_tint = 1.30F;
      frame_shadow_tint = 1.35F;
      shadow_color.alpha = 30;
    } else {
      frame_light_tint = 1.6F;
      frame_shadow_tint = 1.65F;
    }

    frame_light_color = tint_color(base, frame_light_tint);
    frame_shadow_color = tint_color(base, frame_shadow_tint);
  }

  rect.right--;
  rect.bottom--;

  draw_frame(view, rect, shadow_color, shadow_color, shadow_color,
             shadow_color);

  flags &= ~look::ControlStateFlags(look::ControlState::activated);
  flags &= ~look::ControlStateFlags(look::ControlState::flat);
  draw_scroll_bar_background(view, rect, update_rect, base, flags, orientation);

  // thumb edge
  if (orientation == layout::Orientation::horizontal) {
    rect.inset_by(0, floorf(rect.height() / 4));
    rect.left = floorf((rect.left + rect.right) / 2);
    rect.right = rect.left;
    shadow_color = tint_color(thumb_color, 1.5F);
    view->set_high_color(shadow_color);
    view->stroke_line(rect.left_top(), rect.left_bottom());
    const RgbColor light_color = tint_color(thumb_color, 1.0F);
    view->set_high_color(light_color);
    view->stroke_line(rect.right_top(), rect.right_bottom());
  } else {
    rect.inset_by(floorf(rect.width() / 4), 0);
    rect.top = floorf((rect.top + rect.bottom) / 2);
    rect.bottom = rect.top + 1;
    shadow_color = tint_color(thumb_color, 1.5F);
    view->set_high_color(shadow_color);
    view->stroke_line(rect.left_top(), rect.right_top());
    const RgbColor light_color = tint_color(thumb_color, 1.0F);
    view->set_high_color(light_color);
    view->stroke_line(rect.left_bottom(), rect.right_bottom());
  }

  view->set_drawing_mode(DrawingMode::copy);
}

void FlatControlLook::draw_active_tab(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    look::ControlStateFlags flags, look::BorderFlags borders, look::Border side,
    std::int32_t /*index*/, std::int32_t /*selected*/, std::int32_t /*first*/,
    std::int32_t /*last*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // Snap the rectangle to pixels to avoid rounding errors.
  rect.left = floorf(rect.left);
  rect.right = floorf(rect.right);
  rect.top = floorf(rect.top);
  rect.bottom = floorf(rect.bottom);

  // save the clipping constraints of the view
  view->push_state();

  // set clipping constraints to rect
  view->clip_to_rect(rect);

  RgbColor edge_shadow_color{};
  RgbColor edge_light_color{};
  RgbColor frame_shadow_color{};
  RgbColor frame_light_color{};
  RgbColor bevel_shadow_color{};
  RgbColor bevel_light_color{};
  const float tint = (base.is_dark()) ? 0.8F : 1.3F;
  GradientLinear fill_gradient;
  fill_gradient.set_start(rect.left_top() + Point(3, 3));
  fill_gradient.set_end(rect.left_bottom() + Point(3, -3));

  if (flags.has(look::ControlState::disabled)) {
    edge_light_color = base;
    edge_shadow_color = base;
    frame_light_color = tint_color(base, 1.0F);
    frame_shadow_color = tint_color(base, 1.30F);
    bevel_light_color = tint_color(base, 0.8F);
    bevel_shadow_color = tint_color(base, 1.07F);
    fill_gradient.add_color(tint_color(base, 0.85F), 0);
    fill_gradient.add_color(base, 255);
  } else {
    edge_light_color = tint_color(base, 0.95F);
    edge_shadow_color = tint_color(base, 1.03F);
    frame_light_color = tint_color(base, tint);
    frame_shadow_color = tint_color(base, tint);
    bevel_light_color = tint_color(base, 1.0F);
    bevel_shadow_color = tint_color(base, 1.0F);
    fill_gradient.add_color(tint_color(base, 0.95F), 0);
    fill_gradient.add_color(tint_color(base, 1.0F), 155);
  }

  static const float round_corner_radius = default_radius;

  // left top corner dimensions
  Rect left_top_corner(rect);
  left_top_corner.right = floorf(left_top_corner.left + round_corner_radius);
  left_top_corner.bottom = floorf(rect.top + round_corner_radius);

  // right top corner dimensions
  Rect right_top_corner(rect);
  right_top_corner.left = floorf(right_top_corner.right - round_corner_radius);
  right_top_corner.bottom = floorf(rect.top + round_corner_radius);

  // left bottom corner dimensions
  Rect left_bottom_corner(rect);
  left_bottom_corner.right =
      floorf(left_bottom_corner.left + round_corner_radius);
  left_bottom_corner.top = floorf(rect.bottom - round_corner_radius);

  // right bottom corner dimensions
  Rect right_bottom_corner(rect);
  right_bottom_corner.left =
      floorf(right_bottom_corner.right - round_corner_radius);
  right_bottom_corner.top = floorf(rect.bottom - round_corner_radius);

  std::array<Rect, 2> round_corner;

  switch (side) {
    case look::Border::top:
      round_corner[0] = left_top_corner;
      round_corner[1] = right_top_corner;

      // draw the left top corner
      draw_round_corner_left_top(view, left_top_corner, update_rect, base,
                                 edge_shadow_color, frame_light_color,
                                 bevel_light_color, fill_gradient);
      // draw the right top corner
      // Light top and left, shadow right and bottom, as in Haiku.
      // NOLINTNEXTLINE(readability-suspicious-call-argument)
      draw_round_corner_right_top(
          view, right_top_corner, update_rect, base, edge_shadow_color,
          edge_light_color, frame_light_color, frame_shadow_color,
          bevel_light_color, bevel_shadow_color, fill_gradient);
      break;
    case look::Border::bottom:
      round_corner[0] = left_bottom_corner;
      round_corner[1] = right_bottom_corner;

      // draw the left bottom corner
      // Light top and left, shadow right and bottom, as in Haiku.
      // NOLINTNEXTLINE(readability-suspicious-call-argument)
      draw_round_corner_left_bottom(
          view, left_bottom_corner, update_rect, base, edge_shadow_color,
          edge_light_color, frame_light_color, frame_shadow_color,
          bevel_light_color, bevel_shadow_color, fill_gradient);
      // draw the right bottom corner
      draw_round_corner_right_bottom(view, right_bottom_corner, update_rect,
                                     base, edge_light_color, frame_shadow_color,
                                     bevel_shadow_color, fill_gradient);
      break;
    case look::Border::left:
      round_corner[0] = left_top_corner;
      round_corner[1] = left_bottom_corner;

      // draw the left top corner
      draw_round_corner_left_top(view, left_top_corner, update_rect, base,
                                 edge_shadow_color, frame_light_color,
                                 bevel_light_color, fill_gradient);
      // draw the left bottom corner
      // Light top and left, shadow right and bottom, as in Haiku.
      // NOLINTNEXTLINE(readability-suspicious-call-argument)
      draw_round_corner_left_bottom(
          view, left_bottom_corner, update_rect, base, edge_shadow_color,
          edge_light_color, frame_light_color, frame_shadow_color,
          bevel_light_color, bevel_shadow_color, fill_gradient);
      break;
    case look::Border::right:
      round_corner[0] = right_top_corner;
      round_corner[1] = right_bottom_corner;

      // draw the right top corner
      // Light top and left, shadow right and bottom, as in Haiku.
      // NOLINTNEXTLINE(readability-suspicious-call-argument)
      draw_round_corner_right_top(
          view, right_top_corner, update_rect, base, edge_shadow_color,
          edge_light_color, frame_light_color, frame_shadow_color,
          bevel_light_color, bevel_shadow_color, fill_gradient);
      // draw the right bottom corner
      draw_round_corner_right_bottom(view, right_bottom_corner, update_rect,
                                     base, edge_light_color, frame_shadow_color,
                                     bevel_shadow_color, fill_gradient);
      break;
    default:
      break;
  }

  // clip out the corners
  view->clip_to_inverse_rect(round_corner[0]);
  view->clip_to_inverse_rect(round_corner[1]);

  look::BorderFlags borders_to_draw;
  switch (side) {
    case look::Border::top:
      borders_to_draw =
          (look::Border::left | look::Border::top | look::Border::right);
      break;
    case look::Border::bottom:
      borders_to_draw =
          (look::Border::left | look::Border::bottom | look::Border::right);
      break;
    case look::Border::left:
      borders_to_draw =
          (look::Border::left | look::Border::bottom | look::Border::top);
      break;
    case look::Border::right:
      borders_to_draw =
          (look::Border::right | look::Border::bottom | look::Border::top);
      break;
    default:
      break;
  }

  // draw the rest of frame and fill
  draw_frame(view, rect, edge_shadow_color, edge_shadow_color, edge_light_color,
             edge_light_color, borders);
  if (side == look::Border::top || side == look::Border::bottom) {
    if (!borders.has(look::Border::left)) {
      rect.left++;
    }
    if (!borders.has(look::Border::right)) {
      rect.right--;
    }
  } else if (side == look::Border::left || side == look::Border::right) {
    if (!borders.has(look::Border::top)) {
      rect.top++;
    }
    if (!borders.has(look::Border::bottom)) {
      rect.bottom--;
    }
  }

  draw_frame(view, rect, frame_light_color, frame_light_color,
             frame_shadow_color, frame_shadow_color, borders_to_draw);

  draw_frame(view, rect, bevel_light_color, bevel_light_color,
             bevel_shadow_color, bevel_shadow_color);

  view->fill_rect(rect, fill_gradient);

  // restore the clipping constraints of the view
  view->pop_state();
}

void FlatControlLook::draw_splitter(CompatView* view, Rect& rect,
                                    const Rect& update_rect,
                                    const RgbColor& base,
                                    layout::Orientation orientation,
                                    look::ControlStateFlags flags,
                                    look::BorderFlags borders) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  RgbColor background{};
  if (flags.has_any(
          (look::ControlState::clicked | look::ControlState::activated))) {
    background = tint_color(base, look::darken1_tint);
  } else {
    background = base;
  }

  const RgbColor light = tint_color(background, 1.9F);
  const RgbColor shadow = tint_color(background, 1.9F);

  // frame
  if (!borders.is_empty() && rect.width() > 3 && rect.height() > 3) {
    draw_raised_border(view, rect, update_rect, background, flags, borders);
  }

  // dots and rest of background
  if (orientation == layout::Orientation::horizontal) {
    if (rect.width() > 2) {
      // background on left/right
      Region region(rect);
      rect.left = floorf(((rect.left + rect.right) / 2.0F) - 0.5F);
      rect.right = rect.left + 1;
      region.exclude(rect);
      view->set_high_color(background);
      view->fill_region(&region);
    }

    Point dot = rect.left_top();
    const Point stop = rect.left_bottom();
    std::int32_t num = 1;
    while (dot.y <= stop.y) {
      RgbColor col1{};
      RgbColor col2{};
      switch (num) {
        case 1:
          col1 = background;
          col2 = background;
          break;
        case 2:
          col1 = shadow;
          col2 = background;
          break;
        case 3:
        default:
          col1 = background;
          col2 = light;
          num = 0;
          break;
      }
      view->set_high_color(col1);
      view->stroke_line(dot, dot, Pattern::solid_low);
      view->set_high_color(col2);
      dot.x++;
      view->stroke_line(dot, dot, Pattern::solid_low);
      dot.x -= 1.0F;
      // next pixel
      num++;
      dot.y++;
    }
  } else {
    if (rect.height() > 2) {
      // background on left/right
      Region region(rect);
      rect.top = floorf(((rect.top + rect.bottom) / 2.0F) - 0.5F);
      rect.bottom = rect.top + 1;
      region.exclude(rect);
      view->set_high_color(background);
      view->fill_region(&region);
    }

    Point dot = rect.left_top();
    const Point stop = rect.right_top();
    std::int32_t num = 1;
    while (dot.x <= stop.x) {
      RgbColor col1{};
      RgbColor col2{};
      switch (num) {
        case 1:
          col1 = background;
          col2 = background;
          break;
        case 2:
          col1 = shadow;
          col2 = background;
          break;
        case 3:
        default:
          col1 = background;
          col2 = light;
          num = 0;
          break;
      }
      view->set_high_color(col1);
      view->stroke_line(dot, dot, Pattern::solid_low);
      view->set_high_color(col2);
      dot.y++;
      view->stroke_line(dot, dot, Pattern::solid_low);
      dot.y -= 1.0F;
      // next pixel
      num++;
      dot.x++;
    }
  }
}

// #pragma mark -

void FlatControlLook::draw_border(CompatView* view, Rect& rect,
                                  const Rect& /* updateRect*/,
                                  const RgbColor& base,
                                  BorderStyle border_style,
                                  look::ControlStateFlags /* flags*/,
                                  look::BorderFlags borders) {
  if (border_style == BorderStyle::none) {
    return;
  }

  const RgbColor scrollbar_frame_color = tint_color(base, 1.0F);

  draw_frame(view, rect, scrollbar_frame_color, scrollbar_frame_color,
             scrollbar_frame_color, scrollbar_frame_color, borders);
}

void FlatControlLook::draw_raised_border(CompatView* view, Rect& rect,
                                         const Rect& /* updateRect*/,
                                         const RgbColor& base,
                                         look::ControlStateFlags /* flags*/,
                                         look::BorderFlags borders) {
  draw_frame(view, rect, base, base, base, base, borders);
}

void FlatControlLook::draw_text_control_border(CompatView* view, Rect& rect,
                                               const Rect& update_rect,
                                               const RgbColor& base,
                                               look::ControlStateFlags flags,
                                               look::BorderFlags borders) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  const RgbColor invalid_color = ui_color(look::ColorRole::failure);
  RgbColor document_background = ui_color(look::ColorRole::document_background);

  if (!flags.has(look::ControlState::disabled) &&
      flags.has(look::ControlState::focused)) {
    if (base.is_dark()) {
      document_background = tint_color(document_background, 0.9F);
    } else {
      document_background = tint_color(document_background, 1.5F);
    }
  }

  if (!flags.has(look::ControlState::disabled) &&
      flags.has(look::ControlState::invalid)) {
    document_background = tint_color(invalid_color, 0.5F);
  }

  if (flags.has(look::ControlState::blend_frame)) {
    const DrawingMode old_mode = view->drawing_mode();
    view->set_drawing_mode(DrawingMode::alpha);

    // The document's background is the base, as in Haiku.
    // NOLINTNEXTLINE(readability-suspicious-call-argument)
    draw_button_frame_with_radii(
        view, rect, update_rect, default_radius, default_radius, default_radius,
        default_radius, document_background, base, 0.0F, 0.0F, flags, borders);

    view->set_drawing_mode(old_mode);
  } else {
    // The document's background is the base, as in Haiku.
    // NOLINTNEXTLINE(readability-suspicious-call-argument)
    draw_button_frame_with_radii(
        view, rect, update_rect, default_radius, default_radius, default_radius,
        default_radius, document_background, base, 0.0F, 0.0F, flags, borders);
  }
}

void FlatControlLook::draw_group_frame(CompatView* view, Rect& rect,
                                       const Rect& /* updateRect*/,
                                       const RgbColor& base,
                                       look::BorderFlags borders) {
  RgbColor frame_color = tint_color(base, 1.1F);

  if (base.is_dark()) {
    frame_color = tint_color(base, 0.9F);
  }

  // Draws only one flat frame:
  draw_frame(view, rect, frame_color, frame_color, frame_color, frame_color,
             borders);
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

// #pragma mark -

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
    Rect left_top_corner(floorf(rect.left), floorf(rect.top),
                         floorf(rect.left + left_top_radius),
                         floorf(rect.top + left_top_radius));
    const Rect corner_rect(left_top_corner);
    draw_round_corner_frame_left_top(
        view, left_top_corner, update_rect, colors.corner_bg_color,
        colors.edge_shadow_color, colors.frame_light_color);
    view->clip_to_inverse_rect(corner_rect);
  }

  if (borders.has(look::Border::top) && borders.has(look::Border::right) &&
      right_top_radius > 0) {
    // draw right top rounded corner
    Rect right_top_corner(floorf(rect.right - right_top_radius),
                          floorf(rect.top), floorf(rect.right),
                          floorf(rect.top + right_top_radius));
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
        floorf(rect.left), floorf(rect.bottom - left_bottom_radius),
        floorf(rect.left + left_bottom_radius), floorf(rect.bottom));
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
    Rect right_bottom_corner(floorf(rect.right - right_bottom_radius),
                             floorf(rect.bottom - right_bottom_radius),
                             floorf(rect.right), floorf(rect.bottom));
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

  // set clipping constraints to updateRect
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
    Rect left_top_corner(floorf(rect.left), floorf(rect.top),
                         floorf(rect.left + left_top_radius - 2.0F),
                         floorf(rect.top + left_top_radius - 2.0F));
    clipping.exclude(left_top_corner);
    const Rect corner_rect(left_top_corner);
    draw_round_corner_background_left_top(view, left_top_corner, update_rect,
                                          bevel_light, fill_gradient);
    view->clip_to_inverse_rect(corner_rect);
  }

  if (borders.has(look::Border::top) && borders.has(look::Border::right) &&
      right_top_radius > 0) {
    // draw right top rounded corner
    Rect right_top_corner(floorf(rect.right - right_top_radius + 2.0F),
                          floorf(rect.top), floorf(rect.right),
                          floorf(rect.top + right_top_radius - 2.0F));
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
    Rect left_bottom_corner(
        floorf(rect.left), floorf(rect.bottom - left_bottom_radius + 2.0F),
        floorf(rect.left + left_bottom_radius - 2.0F), floorf(rect.bottom));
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
    Rect right_bottom_corner(floorf(rect.right - right_bottom_radius + 2.0F),
                             floorf(rect.bottom - right_bottom_radius + 2.0F),
                             floorf(rect.right), floorf(rect.bottom));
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

    // rgb_color separatorLightColor = tint_color(base, B_DARKEN_1_TINT);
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
  const Point center(roundf((rect.left + rect.right) / 2.0F),
                     roundf((rect.top + rect.bottom) / 2.0F));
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
        (indicator_width <= 11.0F) ? 1.0F : roundf(indicator_width / 11.0F);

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

    const Point left_top_corner(floorf(right_rect.left - spacing),
                                floorf(right_rect.top - spacing));
    const Point left_bottom_corner(floorf(right_rect.left - spacing),
                                   floorf(right_rect.bottom + spacing));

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

  // frame colors
  const RgbColor frame_light_color = base;
  const RgbColor frame_shadow_color = base;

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
    Rect left_top_corner(floorf(rect.left), floorf(rect.top),
                         floorf(rect.left + left_top_radius - 2.0F),
                         floorf(rect.top + left_top_radius - 2.0F));
    const Rect corner_rect(left_top_corner);

    view->push_state();
    view->clip_to_rect(corner_rect);

    Rect ellipse_rect(left_top_corner);
    ellipse_rect.inset_by(-1.0F, -1.0F);
    ellipse_rect.right = ellipse_rect.left + ellipse_rect.width() * 2;
    ellipse_rect.bottom = ellipse_rect.top + ellipse_rect.height() * 2;

    // draw the frame (again)
    view->set_high_color(frame_light_color);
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
    Rect right_top_corner(floorf(rect.right - right_top_radius + 2.0F),
                          floorf(rect.top), floorf(rect.right),
                          floorf(rect.top + right_top_radius - 2.0F));
    const Rect corner_rect(right_top_corner);

    view->push_state();
    view->clip_to_rect(corner_rect);

    Rect ellipse_rect(right_top_corner);
    ellipse_rect.inset_by(-1.0F, -1.0F);
    ellipse_rect.left = ellipse_rect.right - ellipse_rect.width() * 2;
    ellipse_rect.bottom = ellipse_rect.top + ellipse_rect.height() * 2;

    // draw the frame (again)
    if (frame_light_color == frame_shadow_color) {
      view->set_high_color(frame_light_color);
      view->fill_ellipse(ellipse_rect);
    } else {
      GradientLinear gradient;
      gradient.add_color(frame_light_color, 0);
      gradient.add_color(frame_shadow_color, 255);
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
    Rect left_bottom_corner(
        floorf(rect.left), floorf(rect.bottom - left_bottom_radius + 2.0F),
        floorf(rect.left + left_bottom_radius - 2.0F), floorf(rect.bottom));
    const Rect corner_rect(left_bottom_corner);

    view->push_state();
    view->clip_to_rect(corner_rect);

    Rect ellipse_rect(left_bottom_corner);
    ellipse_rect.inset_by(-1.0F, -1.0F);
    ellipse_rect.right = ellipse_rect.left + ellipse_rect.width() * 2;
    ellipse_rect.top = ellipse_rect.bottom - ellipse_rect.height() * 2;

    // draw the frame (again)
    if (frame_light_color == frame_shadow_color) {
      view->set_high_color(frame_light_color);
      view->fill_ellipse(ellipse_rect);
    } else {
      GradientLinear gradient;
      gradient.add_color(frame_light_color, 0);
      gradient.add_color(frame_shadow_color, 255);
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
    Rect right_bottom_corner(floorf(rect.right - right_bottom_radius + 2.0F),
                             floorf(rect.bottom - right_bottom_radius + 2.0F),
                             floorf(rect.right), floorf(rect.bottom));
    const Rect corner_rect(right_bottom_corner);

    view->push_state();
    view->clip_to_rect(corner_rect);

    Rect ellipse_rect(right_bottom_corner);
    ellipse_rect.inset_by(-1.0F, -1.0F);
    ellipse_rect.left = ellipse_rect.right - ellipse_rect.width() * 2;
    ellipse_rect.top = ellipse_rect.bottom - ellipse_rect.height() * 2;

    // draw the frame (again)
    view->set_high_color(frame_shadow_color);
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

RgbColor FlatControlLook::edge_light_color(const RgbColor& base,
                                           float /* contrast*/,
                                           float /* brightness*/,
                                           look::ControlStateFlags /* flags*/) {
  return base;
}

RgbColor FlatControlLook::edge_shadow_color(
    const RgbColor& base, float /* contrast*/, float /* brightness*/,
    look::ControlStateFlags /* flags*/) {
  return base;
}

RgbColor FlatControlLook::bevel_light_color(
    const RgbColor& base, look::ControlStateFlags /* flags*/) {
  RgbColor bevel_light_color = tint_color(base, 1.0F);
  return bevel_light_color;
}

RgbColor FlatControlLook::bevel_shadow_color(
    const RgbColor& base, look::ControlStateFlags /* flags*/) {
  RgbColor bevel_shadow_color = tint_color(base, 1.0F);
  return bevel_shadow_color;
}

void FlatControlLook::make_gradient(GradientLinear& gradient, const Rect& rect,
                                    const RgbColor& base, float /* topTint*/,
                                    float /* bottomTint*/,
                                    layout::Orientation orientation) {
  gradient.add_color(tint_color(base, 0.97F), 0);
  gradient.add_color(tint_color(base, 1.0F), 255);
  gradient.set_start(rect.left_top());
  if (orientation == layout::Orientation::horizontal) {
    gradient.set_end(rect.left_bottom());
  } else {
    gradient.set_end(rect.right_top());
  }
}

void FlatControlLook::make_glossy_gradient(
    GradientLinear& gradient, const Rect& rect, const RgbColor& base,
    float top_tint, float /* middle1Tint*/, float /* middle2Tint*/,
    float bottom_tint, layout::Orientation orientation) {
  gradient.add_color(tint_color(base, top_tint), 0);
  gradient.add_color(tint_color(base, bottom_tint), 255);
  gradient.set_start(rect.left_top());
  if (orientation == layout::Orientation::horizontal) {
    gradient.set_end(rect.left_bottom());
  } else {
    gradient.set_end(rect.right_top());
  }
}

void FlatControlLook::make_button_gradient(GradientLinear& gradient, Rect& rect,
                                           const RgbColor& base,
                                           look::ControlStateFlags flags,
                                           layout::Orientation orientation) {
  float top_tint = 0.99F;
  float middle_tint1 = 1.0F;
  float middle_tint2 = 1.0F;
  float bottom_tint = 1.1F;

  if (flags.has(look::ControlState::activated)) {
    top_tint = 1.1F;
    bottom_tint = 1.1F;
  }

  if (flags.has(look::ControlState::disabled)) {
    top_tint = (top_tint + look::no_tint) / 2;
    middle_tint1 = (middle_tint1 + look::no_tint) / 2;
    middle_tint2 = (middle_tint2 + look::no_tint) / 2;
    bottom_tint = (bottom_tint + look::no_tint) / 2;
  } else if (flags.has(look::ControlState::hover)) {
    top_tint = 1.0F;
    middle_tint1 = 1.0F;
    middle_tint2 = 1.0F;
    bottom_tint = 1.0F;
  }

  if (flags.has(look::ControlState::activated)) {
    make_gradient(gradient, rect, base, top_tint, bottom_tint, orientation);
  } else {
    make_glossy_gradient(gradient, rect, base, top_tint, middle_tint1,
                         middle_tint2, bottom_tint, orientation);
  }
}

}  // namespace ngui::compat

// NewGUI: built into the toolkit (CreateFlatLook()), so no
// instantiate_control_look() for the add-on loader.
