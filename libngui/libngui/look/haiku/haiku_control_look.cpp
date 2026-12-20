/*
 * Copyright 2009, Stephan Aßmus <superstippi@gmx.de>
 * Copyright 2012-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/HaikuControlLook.cpp (commit
 * b1d497bb69), Haiku's default BControlLook, line by line over the internal
 * compatibility layer (specification 17, 23.2: M13-Haiku). The adapter
 * PortedLook makes an ngui::look::ControlLook of it.
 *
 * Changes to the original, each marked with "NewGUI:" in the code:
 * - The halo of labels on Haiku's desktop (glow, outline) comes with
 *   look::ControlState::label_halo (B_LABEL_HALO), which the caller sets
 *   (Haiku: views in its desktop window); it is always drawn then, without
 *   Haiku's mutable cache of the workspace's background settings (specification
 *   18.3, L4).
 * - Flags(BControl*) comes with the controls (L8).
 * - No parent view: a flat button takes its base color instead of the
 *   parent's low color.
 * - be_plain_font is the plain font of the TextSystem given to the
 *   constructor, _UiColor() reads the palette, and ComposeSpacing() uses
 *   this look instead of be_control_look.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/look/haiku/private/haiku_control_look.hpp>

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
#include <libngui/look/palette.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace ngui::compat {

const static float hover_tint_factor = 0.85F;

// NewGUI: Haiku's B_USE_ITEM_SPACING (InterfaceDefs.h), the only spacing
// constant the look composes.
static const std::int32_t use_item_spacing = -1003;

static const std::int32_t button_pop_up_indicator_width = use_item_spacing;

static const RgbColor black = {.red = 0, .green = 0, .blue = 0, .alpha = 255};
static const RgbColor white = {
    .red = 255, .green = 255, .blue = 255, .alpha = 255};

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

// Draws the hash marks of a slider along its top or left edge.
void draw_top_or_left_hash_marks(CompatView* view, const Rect& rect,
                                 std::int32_t hash_mark_count, float start_pos,
                                 float factor, layout::Orientation orientation,
                                 const RgbColor& light_color,
                                 const RgbColor& dark_color) {
  view->begin_line_array(hash_mark_count * 2);

  if (orientation == layout::Orientation::horizontal) {
    float pos = start_pos;
    for (std::int32_t i = 0; i < hash_mark_count; i++) {
      view->add_line(Point(pos, rect.top), Point(pos, rect.top + 4),
                     dark_color);
      view->add_line(Point(pos + 1, rect.top), Point(pos + 1, rect.top + 4),
                     light_color);

      pos += factor;
    }
  } else {
    float pos = start_pos;
    for (std::int32_t i = 0; i < hash_mark_count; i++) {
      view->add_line(Point(rect.left, pos), Point(rect.left + 4, pos),
                     dark_color);
      view->add_line(Point(rect.left, pos + 1), Point(rect.left + 4, pos + 1),
                     light_color);

      pos += factor;
    }
  }

  view->end_line_array();
}

// Draws the hash marks of a slider along its bottom or right edge.
void draw_bottom_or_right_hash_marks(CompatView* view, const Rect& rect,
                                     std::int32_t hash_mark_count,
                                     float start_pos, float factor,
                                     layout::Orientation orientation,
                                     const RgbColor& light_color,
                                     const RgbColor& dark_color) {
  view->begin_line_array(hash_mark_count * 2);

  if (orientation == layout::Orientation::horizontal) {
    float pos = start_pos;
    for (std::int32_t i = 0; i < hash_mark_count; i++) {
      view->add_line(Point(pos, rect.bottom - 4), Point(pos, rect.bottom),
                     dark_color);
      view->add_line(Point(pos + 1, rect.bottom - 4),
                     Point(pos + 1, rect.bottom), light_color);

      pos += factor;
    }
  } else {
    float pos = start_pos;
    for (std::int32_t i = 0; i < hash_mark_count; i++) {
      view->add_line(Point(rect.right - 4, pos), Point(rect.right, pos),
                     dark_color);
      view->add_line(Point(rect.right - 4, pos + 1), Point(rect.right, pos + 1),
                     light_color);

      pos += factor;
    }
  }

  view->end_line_array();
}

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

// Returns the edge color of a frame blended over its background.
RgbColor blended_edge_color(bool shadow, look::ControlStateFlags flags) {
  std::uint8_t alpha = 20;
  auto value = static_cast<std::uint8_t>(shadow ? 0 : 255);
  if (flags.has(look::ControlState::default_button)) {
    if (flags.has(look::ControlState::disabled)) {
      alpha = static_cast<std::uint8_t>(alpha * 0.3);
      value = static_cast<std::uint8_t>(value * 0.9);
    } else {
      alpha = static_cast<std::uint8_t>(alpha * 0.8);
    }
  } else {
    if (flags.has(look::ControlState::disabled)) {
      alpha = 0;
    }
  }

  return RgbColor{.red = value, .green = value, .blue = value, .alpha = alpha};
}

// Returns the edge color of a frame tinted from its base color.
RgbColor tinted_edge_color(const RgbColor& base, bool shadow,
                           look::ControlStateFlags flags) {
  float tint = shadow ? 1.0735F : 0.59F;
  if (flags.has(look::ControlState::default_button)) {
    if (flags.has(look::ControlState::disabled)) {
      tint = static_cast<float>(look::no_tint + ((tint - look::no_tint) * 0.3));
    } else {
      tint = (tint + 1.245F /* darken "< 2" */) / 2;
    }
  } else {
    if (flags.has(look::ControlState::disabled)) {
      tint = look::no_tint;
    }
  }

  return tint_color(base, tint);
}

}  // namespace

HaikuControlLook::HaikuControlLook(const text::TextSystem& text,
                                   const look::Palette& palette)
    : text_(text), palette_(palette) {}

HaikuControlLook::~HaikuControlLook() = default;

layout::Alignment HaikuControlLook::default_label_alignment() const {
  return layout::Alignment(layout::HorizontalAlignment::left,
                           layout::VerticalAlignment::middle);
}

float HaikuControlLook::default_label_spacing() const {
  return std::ceil(
      static_cast<float>(text_.font_size(text::FontRole::plain) / 2.0));
}

float HaikuControlLook::default_item_spacing() const {
  return std::ceil(
      static_cast<float>(text_.font_size(text::FontRole::plain) * 0.85));
}

// NewGUI: ui_color() reads the palette given to the constructor, the one
// of the DrawContext.
RgbColor HaikuControlLook::ui_color(look::ColorRole which) const {
  return to_rgb_color(palette_.get(which));
}

// NewGUI: ComposeSpacing() of this look, not of be_control_look; the look
// composes only B_USE_ITEM_SPACING. Flags(BControl*) comes with the controls
// (L8).
float HaikuControlLook::compose_spacing(float spacing) const {
  if (static_cast<std::int32_t>(spacing) == use_item_spacing) {
    return default_item_spacing();
  }
  return spacing;
}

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

void HaikuControlLook::draw_status_bar(CompatView* view, Rect& rect,
                                       const Rect& update_rect,
                                       const RgbColor& base,
                                       const RgbColor& bar_color,
                                       float progress_position) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  draw_outer_resessed_frame(view, rect, tint_color(base, 0.6F));

  // colors
  const RgbColor dark1_border_color = tint_color(base, 1.3F);
  const RgbColor dark2_border_color = tint_color(base, 1.2F);
  const RgbColor dark1_filled_border_color = tint_color(bar_color, 1.20F);
  const RgbColor dark2_filled_border_color = tint_color(bar_color, 1.45F);

  Rect filled_rect(rect);
  filled_rect.right = progress_position - 1;

  Rect nonfilled_rect(rect);
  nonfilled_rect.left = progress_position;

  const bool filled_surface = filled_rect.width() > 0;
  const bool nonfilled_surface = nonfilled_rect.width() > 0;

  if (filled_surface) {
    draw_frame(view, filled_rect, dark1_filled_border_color,
               dark1_filled_border_color, dark2_filled_border_color,
               dark2_filled_border_color);

    fill_glossy_gradient(view, filled_rect, bar_color, 0.55F, 0.68F, 0.76F,
                         0.90F);
  }

  if (nonfilled_surface) {
    draw_frame(view, nonfilled_rect, dark1_border_color, dark1_border_color,
               dark2_border_color, dark2_border_color,
               look::Border::top | look::Border::bottom | look::Border::right);

    if (nonfilled_rect.left < nonfilled_rect.right) {
      // shadow from fill bar, or left border
      RgbColor left_border = dark1_border_color;
      if (filled_surface) {
        left_border = tint_color(base, 0.50);
      }
      view->set_high_color(left_border);
      view->stroke_line(nonfilled_rect.left_top(),
                        nonfilled_rect.left_bottom());
      nonfilled_rect.left++;
    }

    fill_gradient(view, nonfilled_rect, base, 0.25F, 0.06F);
  }
}

void HaikuControlLook::draw_check_box(CompatView* view, Rect& rect,
                                      const Rect& update_rect,
                                      const RgbColor& base,
                                      look::ControlStateFlags flags) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  RgbColor dark1_border_color{};
  RgbColor dark2_border_color{};
  const RgbColor navigation_color =
      ui_color(look::ColorRole::keyboard_navigation);

  if (flags.has(look::ControlState::disabled)) {
    draw_outer_resessed_frame(view, rect, base, flags);

    dark1_border_color = tint_color(base, 1.15F);
    dark2_border_color = tint_color(base, 1.15F);
  } else if (flags.has(look::ControlState::clicked)) {
    dark1_border_color = tint_color(base, 1.50);
    dark2_border_color = tint_color(base, 1.48F);

    draw_frame(view, rect, dark1_border_color, dark1_border_color,
               dark2_border_color, dark2_border_color);

    dark2_border_color = dark1_border_color;
  } else {
    draw_outer_resessed_frame(view, rect, base, flags);

    dark1_border_color = tint_color(base, 1.40F);
    dark2_border_color = tint_color(base, 1.38F);
  }

  if (flags.has(look::ControlState::focused)) {
    dark1_border_color = navigation_color;
    dark2_border_color = navigation_color;
  }

  draw_frame(view, rect, dark1_border_color, dark1_border_color,
             dark2_border_color, dark2_border_color);

  if (flags.has(look::ControlState::disabled)) {
    fill_gradient(view, rect, base, 0.4F, 0.2F);
  } else {
    fill_gradient(view, rect, base, 0.15F, 0.0F);
  }

  RgbColor mark_color{};
  if (radio_button_and_check_box_mark_color(base, mark_color, flags)) {
    view->push_state();
    view->set_high_color(mark_color);

    Font font;
    font = view->font();
    const float inset = std::max(2.0F, std::round(font.size() / 6));
    rect.inset_by(inset, inset);

    const float pen_size = std::max(1.0F, std::ceil(rect.width() / 3.5F));
    if (pen_size > 1.0F && fmodf(pen_size, 2.0F) == 0.0F) {
      // Tweak ends to "include" the pixel at the index,
      // we need to do this in order to produce results like R5,
      // where coordinates were inclusive
      rect.right++;
      rect.bottom++;
    }

    view->set_drawing_mode(DrawingMode::over);
    view->set_pen_size(pen_size);
    if (flags.has(look::ControlState::partially_activated)) {
      const float x1 = rect.left;
      const float x2 = rect.right;
      const float y = (rect.top + rect.bottom) / 2;
      view->stroke_line(Point(x1, y), Point(x2, y));
    } else {
      view->stroke_line(rect.left_top(), rect.right_bottom());
      view->stroke_line(rect.left_bottom(), rect.right_top());
    }
    view->pop_state();
  }
}

void HaikuControlLook::draw_radio_button(CompatView* view, Rect& rect,
                                         const Rect& update_rect,
                                         const RgbColor& base,
                                         look::ControlStateFlags flags) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  RgbColor border_color{};
  RgbColor bevel_light{};
  RgbColor bevel_shadow{};
  const RgbColor navigation_color =
      ui_color(look::ColorRole::keyboard_navigation);

  if (flags.has(look::ControlState::disabled)) {
    border_color = tint_color(base, 1.15F);
    bevel_light = base;
    bevel_shadow = base;
  } else if (flags.has(look::ControlState::clicked)) {
    border_color = tint_color(base, 1.50);
    bevel_light = border_color;
    bevel_shadow = border_color;
  } else {
    border_color = tint_color(base, 1.45F);
    bevel_light = tint_color(base, 0.55F);
    bevel_shadow = tint_color(base, 1.11F);
  }

  if (flags.has(look::ControlState::focused)) {
    border_color = navigation_color;
  }

  GradientLinear bevel_gradient;
  bevel_gradient.add_color(bevel_shadow, 0);
  bevel_gradient.add_color(bevel_light, 255);
  bevel_gradient.set_start(rect.left_top());
  bevel_gradient.set_end(rect.right_bottom());

  view->fill_ellipse(rect, bevel_gradient);
  rect.inset_by(1, 1);

  bevel_gradient.make_empty();
  bevel_gradient.add_color(border_color, 0);
  bevel_gradient.add_color(tint_color(border_color, 0.8F), 255);
  view->fill_ellipse(rect, bevel_gradient);
  rect.inset_by(1, 1);

  float top_tint = 0.0F;
  float bottom_tint = 0.0F;
  if (flags.has(look::ControlState::disabled)) {
    top_tint = 0.4F;
    bottom_tint = 0.2F;
  } else {
    top_tint = 0.15F;
    bottom_tint = 0.0;
  }

  GradientLinear gradient;
  make_gradient(gradient, rect, base, top_tint, bottom_tint);
  view->fill_ellipse(rect, gradient);

  RgbColor mark_color{};
  if (radio_button_and_check_box_mark_color(base, mark_color, flags)) {
    view->set_high_color(mark_color);
    Font font;
    font = view->font();
    const float inset = std::round(font.size() / 4);
    rect.inset_by(inset, inset);
    view->fill_ellipse(rect);
  }
}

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

RgbColor HaikuControlLook::slider_bar_color(const RgbColor& /* base*/) {
  return tint_color(ui_color(look::ColorRole::panel_background),
                    look::darken1_tint);
}

void HaikuControlLook::draw_slider_bar(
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
        std::floor(rect.left + 2 + ((rect.width() - 2) * slider_scale));
    left_bar_side.right = slider_position - 1;
    right_bar_side.left = slider_position;
  } else {
    // NOTE: position is reverse of coords
    slider_position = std::floor(static_cast<float>(
        rect.top + 2 + ((rect.height() - 2) * (1.0 - slider_scale))));
    left_bar_side.top = slider_position;
    right_bar_side.bottom = slider_position - 1;
  }

  view->push_state();
  view->clip_to_rect(left_bar_side);
  draw_slider_bar(view, rect, update_rect, base, left_fill_color, flags,
                  orientation);
  view->pop_state();

  view->push_state();
  view->clip_to_rect(right_bar_side);
  draw_slider_bar(view, rect, update_rect, base, right_fill_color, flags,
                  orientation);
  view->pop_state();
}

void HaikuControlLook::draw_slider_bar(CompatView* view, Rect rect,
                                       const Rect& update_rect,
                                       const RgbColor& base,
                                       RgbColor fill_color,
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
    bar_rect.left += std::ceil(bar_rect.height() / 2);
    bar_rect.right -= std::ceil(bar_rect.height() / 2);
  } else {
    left_corner.bottom = left_corner.top + left_corner.width();
    right_corner.top = right_corner.bottom - right_corner.width();
    bar_rect.top += std::ceil(bar_rect.width() / 2);
    bar_rect.bottom -= std::ceil(bar_rect.width() / 2);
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
    edge_light_tint = 1.0;
    edge_shadow_tint = 1.0;
    frame_light_tint = 1.20F;
    frame_shadow_tint = 1.25;
    fill_light_tint = 0.9F;
    fill_shadow_tint = 1.05F;
    edge_light_alpha = 12;
    edge_shadow_alpha = 12;
    frame_light_alpha = 40;
    frame_shadow_alpha = 45;

    fill_color.red =
        static_cast<std::uint8_t>((fill_color.red * 0.4) + (base.red * 0.6));
    fill_color.green = static_cast<std::uint8_t>((fill_color.green * 0.4) +
                                                 (base.green * 0.6));
    fill_color.blue =
        static_cast<std::uint8_t>((fill_color.blue * 0.4) + (base.blue * 0.6));
  } else {
    edge_light_tint = 0.65F;
    edge_shadow_tint = 1.07F;
    frame_light_tint = 1.40F;
    frame_shadow_tint = 1.50;
    fill_light_tint = 0.8F;
    fill_shadow_tint = 1.1F;
    edge_light_alpha = 15;
    edge_shadow_alpha = 15;
    frame_light_alpha = 92;
    frame_shadow_alpha = 107;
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
    draw_round_bar_corner(view, left_corner, update_rect, edge_light_color,
                          edge_shadow_color, frame_light_color,
                          frame_shadow_color, fill_light_color,
                          fill_shadow_color, 1.0, 1.0, 0.0, -1.0, orientation);

    draw_round_bar_corner(view, right_corner, update_rect, edge_light_color,
                          edge_shadow_color, frame_light_color,
                          frame_shadow_color, fill_light_color,
                          fill_shadow_color, 0.0, 1.0, -1.0, -1.0, orientation);
  } else {
    draw_round_bar_corner(view, left_corner, update_rect, edge_light_color,
                          edge_shadow_color, frame_light_color,
                          frame_shadow_color, fill_light_color,
                          fill_shadow_color, 1.0, 1.0, -1.0, 0.0, orientation);

    draw_round_bar_corner(view, right_corner, update_rect, edge_light_color,
                          edge_shadow_color, frame_light_color,
                          frame_shadow_color, fill_light_color,
                          fill_shadow_color, 1.0, 0.0, -1.0, -1.0, orientation);
  }

  view->pop_state();
  if (flags.has(look::ControlState::blend_frame)) {
    view->set_drawing_mode(DrawingMode::alpha);
  }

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

void HaikuControlLook::draw_slider_thumb(CompatView* view, Rect& rect,
                                         const Rect& update_rect,
                                         const RgbColor& base,
                                         look::ControlStateFlags flags,
                                         layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // figure out frame color
  RgbColor frame_light_color{};
  RgbColor frame_shadow_color{};
  auto shadow_color = RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = 60};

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

  Rect original_rect(rect);
  rect.right--;
  rect.bottom--;

  view->push_state();

  draw_frame(view, rect, frame_light_color, frame_light_color,
             frame_shadow_color, frame_shadow_color);

  flags &= ~look::ControlStateFlags(look::ControlState::activated);
  draw_button_background(view, rect, update_rect, base, flags);

  // thumb shadow
  view->set_drawing_mode(DrawingMode::alpha);
  view->set_high_color(shadow_color);
  original_rect.left++;
  original_rect.top++;
  view->stroke_line(original_rect.left_bottom(), original_rect.right_bottom());
  original_rect.bottom--;
  view->stroke_line(original_rect.right_top(), original_rect.right_bottom());

  // thumb edge
  if (orientation == layout::Orientation::horizontal) {
    rect.inset_by(0, std::floor(rect.height() / 4));
    rect.left = std::floor((rect.left + rect.right) / 2);
    rect.right = rect.left + 1;
    shadow_color = tint_color(base, look::darken2_tint);
    shadow_color.alpha = 128;
    view->set_high_color(shadow_color);
    view->stroke_line(rect.left_top(), rect.left_bottom());
    RgbColor light_color = tint_color(base, look::lighten2_tint);
    light_color.alpha = 128;
    view->set_high_color(light_color);
    view->stroke_line(rect.right_top(), rect.right_bottom());
  } else {
    rect.inset_by(std::floor(rect.width() / 4), 0);
    rect.top = std::floor((rect.top + rect.bottom) / 2);
    rect.bottom = rect.top + 1;
    shadow_color = tint_color(base, look::darken2_tint);
    shadow_color.alpha = 128;
    view->set_high_color(shadow_color);
    view->stroke_line(rect.left_top(), rect.right_top());
    RgbColor light_color = tint_color(base, look::lighten2_tint);
    light_color.alpha = 128;
    view->set_high_color(light_color);
    view->stroke_line(rect.left_bottom(), rect.right_bottom());
  }

  view->pop_state();
}

void HaikuControlLook::draw_slider_triangle(CompatView* view, Rect& rect,
                                            const Rect& update_rect,
                                            const RgbColor& base,
                                            look::ControlStateFlags flags,
                                            layout::Orientation orientation) {
  draw_slider_triangle(view, rect, update_rect, base, base, flags, orientation);
}

void HaikuControlLook::draw_slider_triangle(CompatView* view, Rect& rect,
                                            const Rect& update_rect,
                                            const RgbColor& base,
                                            const RgbColor& fill,
                                            look::ControlStateFlags flags,
                                            layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // figure out frame color
  RgbColor frame_light_color{};
  RgbColor frame_shadow_color{};
  auto shadow_color = RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = 60};

  float top_tint = 0.49F;
  float middle_tint1 = 0.62F;
  float middle_tint2 = 0.76F;
  float bottom_tint = 0.90F;

  if (flags.has(look::ControlState::disabled)) {
    top_tint = (top_tint + look::no_tint) / 2;
    middle_tint1 = (middle_tint1 + look::no_tint) / 2;
    middle_tint2 = (middle_tint2 + look::no_tint) / 2;
    bottom_tint = (bottom_tint + look::no_tint) / 2;
  } else if (flags.has(look::ControlState::hover)) {
    top_tint *= hover_tint_factor;
    middle_tint1 *= hover_tint_factor;
    middle_tint2 *= hover_tint_factor;
    bottom_tint *= hover_tint_factor;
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

  // make room for the shadow
  rect.right--;
  rect.bottom--;

  view->push_state();

  const CompatViewFlags view_flags = view->flags();
  view->set_flags(view_flags | CompatViewFlag::subpixel_precise);
  view->set_line_mode(gfx::Paint::Cap::round, gfx::Paint::Join::round);

  const float centerh = (rect.left + rect.right) / 2;
  const float centerv = (rect.top + rect.bottom) / 2;

  Shape shape;
  if (orientation == layout::Orientation::horizontal) {
    shape.move_to(Point(rect.left + 0.5F, rect.bottom + 0.5F));
    shape.line_to(Point(rect.right + 0.5F, rect.bottom + 0.5F));
    shape.line_to(Point(rect.right + 0.5F, rect.bottom - 1 + 0.5F));
    shape.line_to(Point(centerh + 0.5F, rect.top + 0.5F));
    shape.line_to(Point(rect.left + 0.5F, rect.bottom - 1 + 0.5F));
  } else {
    shape.move_to(Point(rect.right + 0.5F, rect.top + 0.5F));
    shape.line_to(Point(rect.right + 0.5F, rect.bottom + 0.5F));
    shape.line_to(Point(rect.right - 1 + 0.5F, rect.bottom + 0.5F));
    shape.line_to(Point(rect.left + 0.5F, centerv + 0.5F));
    shape.line_to(Point(rect.right - 1 + 0.5F, rect.top + 0.5F));
  }
  shape.close();

  view->move_pen_to(Point(1, 1));

  view->set_drawing_mode(DrawingMode::alpha);
  view->set_high_color(shadow_color);
  view->stroke_shape(&shape);

  view->move_pen_to(origin);

  view->set_drawing_mode(DrawingMode::copy);
  view->set_high_color(frame_light_color);
  view->stroke_shape(&shape);

  rect.inset_by(1, 1);
  shape.clear();
  if (orientation == layout::Orientation::horizontal) {
    shape.move_to(Point(rect.left, rect.bottom + 1));
    shape.line_to(Point(rect.right + 1, rect.bottom + 1));
    shape.line_to(Point(centerh + 0.5F, rect.top));
  } else {
    shape.move_to(Point(rect.right + 1, rect.top));
    shape.line_to(Point(rect.right + 1, rect.bottom + 1));
    shape.line_to(Point(rect.left, centerv + 0.5F));
  }
  shape.close();

  GradientLinear gradient;
  if (flags.has(look::ControlState::disabled)) {
    make_gradient(gradient, rect, fill, top_tint, bottom_tint);
  } else {
    make_glossy_gradient(gradient, rect, fill, top_tint, middle_tint1,
                         middle_tint2, bottom_tint);
  }

  view->fill_shape(&shape, gradient);

  view->set_flags(view_flags);
  view->pop_state();
}

void HaikuControlLook::draw_slider_hash_marks(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    std::int32_t count, HashMarkLocation location,
    look::ControlStateFlags flags, layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  RgbColor light_color{};
  RgbColor dark_color{};

  if (flags.has(look::ControlState::disabled)) {
    light_color = tint_color(base, 0.9F);
    dark_color = tint_color(base, 1.07F);
  } else {
    light_color = tint_color(base, 0.8F);
    dark_color = tint_color(base, 1.14F);
  }

  const std::int32_t hash_mark_count = std::max<std::int32_t>(count, 2);
  // draw at least two hash marks at min/max if there are any (Haiku: if
  // fHashMarks != B_HASH_MARKS_NONE)
  float factor = 0.0F;
  float start_pos = 0.0F;
  if (orientation == layout::Orientation::horizontal) {
    factor = (rect.width() - 2) / static_cast<float>(hash_mark_count - 1);
    start_pos = rect.left + 1;
  } else {
    factor = (rect.height() - 2) / static_cast<float>(hash_mark_count - 1);
    start_pos = rect.top + 1;
  }

  if (location == HashMarkLocation::top_or_left ||
      location == HashMarkLocation::both) {
    draw_top_or_left_hash_marks(view, rect, hash_mark_count, start_pos, factor,
                                orientation, light_color, dark_color);
  }

  if ((location == HashMarkLocation::bottom_or_right ||
       location == HashMarkLocation::both)) {
    draw_bottom_or_right_hash_marks(view, rect, hash_mark_count, start_pos,
                                    factor, orientation, light_color,
                                    dark_color);
  }
}

void HaikuControlLook::draw_tab_frame(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    look::ControlStateFlags /* flags*/, look::BorderFlags borders,
    BorderStyle border_style, look::Border side) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  if (side == look::Border::top || side == look::Border::bottom) {
    // draw an inactive tab frame behind all tabs
    borders = look::Border::top | look::Border::bottom;
    if (border_style != BorderStyle::none) {
      borders |= look::Border::left | look::Border::right;
    }

    // DrawInactiveTab draws 2px border
    // draw tab frame wider to align B_PLAIN_BORDER with it
    if (border_style == BorderStyle::plain) {
      rect.inset_by(-1, 0);
    }
  } else if (side == look::Border::left || side == look::Border::right) {
    // draw an inactive tab frame behind all tabs
    borders = look::Border::left | look::Border::right;
    if (border_style != BorderStyle::none) {
      borders |= look::Border::top | look::Border::bottom;
    }

    // DrawInactiveTab draws 2px border
    // draw tab frame wider to align B_PLAIN_BORDER with it
    if (border_style == BorderStyle::plain) {
      rect.inset_by(0, -1);
    }
  }

  draw_inactive_tab(view, rect, rect, base, {}, borders, side);
}

void HaikuControlLook::draw_active_tab(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    look::ControlStateFlags flags, look::BorderFlags borders, look::Border side,
    std::int32_t /*unused*/, std::int32_t /*unused*/, std::int32_t /*unused*/,
    std::int32_t /*unused*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  // Snap the rectangle to pixels to avoid rounding errors.
  rect.left = std::floor(rect.left);
  rect.right = std::floor(rect.right);
  rect.top = std::floor(rect.top);
  rect.bottom = std::floor(rect.bottom);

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
  GradientLinear fill_gradient;
  fill_gradient.set_start(rect.left_top() + Point(3, 3));
  fill_gradient.set_end(rect.left_bottom() + Point(3, -3));

  if (flags.has(look::ControlState::disabled)) {
    edge_light_color = base;
    edge_shadow_color = base;
    frame_light_color = tint_color(base, 1.25);
    frame_shadow_color = tint_color(base, 1.30F);
    bevel_light_color = tint_color(base, 0.8F);
    bevel_shadow_color = tint_color(base, 1.07F);
    fill_gradient.add_color(tint_color(base, 0.85F), 0);
    fill_gradient.add_color(base, 255);
  } else {
    edge_light_color = tint_color(base, 0.80F);
    edge_shadow_color = tint_color(base, 1.03F);
    frame_light_color = tint_color(base, 1.30F);
    frame_shadow_color = tint_color(base, 1.30F);
    bevel_light_color = tint_color(base, 0.6F);
    bevel_shadow_color = tint_color(base, 1.07F);
    fill_gradient.add_color(tint_color(base, 0.75), 0);
    fill_gradient.add_color(tint_color(base, 1.03F), 255);
  }

  const static float round_corner_radius = 4.0F;

  // left top corner dimensions
  Rect left_top_corner(rect);
  left_top_corner.right =
      std::floor(left_top_corner.left + round_corner_radius);
  left_top_corner.bottom = std::floor(rect.top + round_corner_radius);

  // right top corner dimensions
  Rect right_top_corner(rect);
  right_top_corner.left =
      std::floor(right_top_corner.right - round_corner_radius);
  right_top_corner.bottom = std::floor(rect.top + round_corner_radius);

  // left bottom corner dimensions
  Rect left_bottom_corner(rect);
  left_bottom_corner.right =
      std::floor(left_bottom_corner.left + round_corner_radius);
  left_bottom_corner.top = std::floor(rect.bottom - round_corner_radius);

  // right bottom corner dimensions
  Rect right_bottom_corner(rect);
  right_bottom_corner.left =
      std::floor(right_bottom_corner.right - round_corner_radius);
  right_bottom_corner.top = std::floor(rect.bottom - round_corner_radius);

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

void HaikuControlLook::draw_inactive_tab(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    look::ControlStateFlags flags, look::BorderFlags borders, look::Border side,
    std::int32_t /*unused*/, std::int32_t /*unused*/, std::int32_t /*unused*/,
    std::int32_t /*unused*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  RgbColor edge_shadow_color{};
  RgbColor edge_light_color{};
  RgbColor frame_shadow_color{};
  RgbColor frame_light_color{};
  RgbColor bevel_shadow_color{};
  RgbColor bevel_light_color{};
  GradientLinear fill_gradient;
  fill_gradient.set_start(rect.left_top() + Point(3, 3));
  fill_gradient.set_end(rect.left_bottom() + Point(3, -3));

  if (flags.has(look::ControlState::disabled)) {
    edge_light_color = base;
    edge_shadow_color = base;
    frame_light_color = tint_color(base, 1.25);
    frame_shadow_color = tint_color(base, 1.30F);
    bevel_light_color = tint_color(base, 0.8F);
    bevel_shadow_color = tint_color(base, 1.07F);
    fill_gradient.add_color(tint_color(base, 0.85F), 0);
    fill_gradient.add_color(base, 255);
  } else {
    if (base.is_light()) {
      edge_light_color = tint_color(base, 0.80F);
      edge_shadow_color = tint_color(base, 1.03F);
      frame_light_color = tint_color(base, 1.30F);
      frame_shadow_color = tint_color(base, 1.30F);
      bevel_light_color = tint_color(base, 1.10F);
      bevel_shadow_color = tint_color(base, 1.17F);
      fill_gradient.add_color(tint_color(base, 1.12F), 0);
      fill_gradient.add_color(tint_color(base, 1.08F), 255);
    } else {
      edge_light_color = tint_color(base, 1.20F);
      edge_shadow_color = tint_color(base, 0.95F);
      frame_light_color = tint_color(base, 1.08F);
      frame_shadow_color = tint_color(base, 0.94F);
      bevel_light_color = tint_color(base, 1.04F);
      bevel_shadow_color = tint_color(base, 0.92F);
      fill_gradient.add_color(tint_color(base, 0.89F), 0);
      fill_gradient.add_color(tint_color(base, 0.85F), 255);
    }
  }
  Rect background = rect;
  bool is_vertical = false;
  switch (side) {
    default:
    case look::Border::top:
      rect.top += 4;
      background.bottom = rect.top;
      is_vertical = false;
      break;

    case look::Border::bottom:
      rect.bottom -= 4;
      background.top = rect.bottom;
      is_vertical = false;
      break;

    case look::Border::left:
      rect.left += 4;
      background.right = rect.left;
      is_vertical = true;
      break;

    case look::Border::right:
      rect.right -= 4;
      background.left = rect.right;
      is_vertical = true;
      break;
  }

  // active tabs stand out at the top, but this is an inactive tab
  view->set_high_color(base);
  view->fill_rect(background);

  // frame and fill
  // Note that _DrawFrame also insets the rect, so each of the calls here
  // operate on a smaller rect than the previous ones
  draw_frame(view, rect, edge_shadow_color, edge_shadow_color, edge_light_color,
             edge_light_color, borders);

  draw_frame(view, rect, frame_light_color, frame_light_color,
             frame_shadow_color, frame_shadow_color, borders);

  if (rect.is_valid()) {
    if (is_vertical) {
      draw_frame(view, rect, bevel_shadow_color, bevel_shadow_color,
                 bevel_light_color, bevel_light_color,
                 look::BorderFlags(look::Border::top) & ~borders);
    } else {
      draw_frame(view, rect, bevel_shadow_color, bevel_shadow_color,
                 bevel_light_color, bevel_light_color,
                 look::BorderFlags(look::Border::left) & ~borders);
    }
  } else {
    if (is_vertical) {
      if (!borders.has(look::Border::left)) {
        rect.left++;
      }
    } else {
      if (!borders.has(look::Border::top)) {
        rect.top++;
      }
    }
  }

  view->fill_rect(rect, fill_gradient);
}

void HaikuControlLook::draw_splitter(CompatView* view, Rect& rect,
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

  const RgbColor light = tint_color(background, 0.6F);
  const RgbColor shadow = tint_color(background, 1.21F);

  // frame
  if (!borders.is_empty() && rect.width() > 3 && rect.height() > 3) {
    draw_raised_border(view, rect, update_rect, background, flags, borders);
  }

  // dots and rest of background
  if (orientation == layout::Orientation::horizontal) {
    if (rect.width() > 2) {
      // background on left/right
      Region region(rect);
      rect.left = std::floor(((rect.left + rect.right) / 2.0F) - 0.5F);
      rect.right = rect.left + 1;
      region.exclude(rect);
      view->set_high_color(background);
      view->fill_region(&region);
    }

    Point dot = rect.left_top();
    const Point stop = rect.left_bottom();
    std::int32_t num = 1;
    // NewGUI: from 2^24 on a float has no next whole number; adding 1 leaves
    // the position where it is, and the dots end there
    float drawn = -std::numeric_limits<float>::infinity();
    while (dot.y <= stop.y && dot.y > drawn) {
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
      view->stroke_line(dot, dot, Pattern::solid_high);
      view->set_high_color(col2);
      dot.x++;
      view->stroke_line(dot, dot, Pattern::solid_high);
      dot.x -= 1.0F;
      // next pixel
      num++;
      drawn = dot.y;
      dot.y++;
    }
  } else {
    if (rect.height() > 2) {
      // background on left/right
      Region region(rect);
      rect.top = std::floor(((rect.top + rect.bottom) / 2.0F) - 0.5F);
      rect.bottom = rect.top + 1;
      region.exclude(rect);
      view->set_high_color(background);
      view->fill_region(&region);
    }

    Point dot = rect.left_top();
    const Point stop = rect.right_top();
    std::int32_t num = 1;
    // NewGUI: from 2^24 on a float has no next whole number; adding 1 leaves
    // the position where it is, and the dots end there
    float drawn = -std::numeric_limits<float>::infinity();
    while (dot.x <= stop.x && dot.x > drawn) {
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
      view->stroke_line(dot, dot, Pattern::solid_high);
      view->set_high_color(col2);
      dot.y++;
      view->stroke_line(dot, dot, Pattern::solid_high);
      dot.y -= 1.0F;
      // next pixel
      num++;
      drawn = dot.x;
      dot.x++;
    }
  }
}

void HaikuControlLook::draw_border(CompatView* view, Rect& rect,
                                   const Rect& /* updateRect*/,
                                   const RgbColor& base,
                                   BorderStyle border_style,
                                   look::ControlStateFlags flags,
                                   look::BorderFlags borders) {
  if (border_style == BorderStyle::none) {
    return;
  }

  RgbColor scrollbar_frame_color = tint_color(base, look::darken2_tint);
  if (base.red + base.green + base.blue <= 128 * 3) {
    scrollbar_frame_color = tint_color(base, look::lighten1_tint);
  }

  if (flags.has(look::ControlState::focused)) {
    scrollbar_frame_color = ui_color(look::ColorRole::keyboard_navigation);
  }

  if (border_style == BorderStyle::fancy) {
    draw_outer_resessed_frame(view, rect, base, flags, borders);
  }

  draw_frame(view, rect, scrollbar_frame_color, scrollbar_frame_color,
             scrollbar_frame_color, scrollbar_frame_color, borders);
}

void HaikuControlLook::draw_raised_border(CompatView* view, Rect& rect,
                                          const Rect& /* updateRect*/,
                                          const RgbColor& base,
                                          look::ControlStateFlags flags,
                                          look::BorderFlags borders) {
  RgbColor light_color{};
  RgbColor shadow_color{};

  if (flags.has(look::ControlState::disabled)) {
    light_color = base;
    shadow_color = base;
  } else {
    light_color = tint_color(base, 0.85F);
    shadow_color = tint_color(base, 1.07F);
  }

  draw_frame(view, rect, light_color, light_color, shadow_color, shadow_color,
             borders);
}

void HaikuControlLook::draw_text_control_border(CompatView* view, Rect& rect,
                                                const Rect& update_rect,
                                                const RgbColor& base,
                                                look::ControlStateFlags flags,
                                                look::BorderFlags borders) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  RgbColor dark1_border_color{};
  RgbColor dark2_border_color{};
  const RgbColor navigation_color =
      ui_color(look::ColorRole::keyboard_navigation);
  const RgbColor invalid_color = ui_color(look::ColorRole::failure);

  if (flags.has(look::ControlState::disabled)) {
    draw_outer_resessed_frame(view, rect, base, flags, borders);

    if (flags.has(look::ControlState::blend_frame)) {
      dark1_border_color =
          RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = 40};
    } else {
      dark1_border_color = tint_color(base, 1.15F);
    }
    dark2_border_color = dark1_border_color;
  } else if (flags.has(look::ControlState::clicked)) {
    dark1_border_color = tint_color(base, 1.50);
    dark2_border_color = tint_color(base, 1.49F);

    // BCheckBox uses this to indicate the clicked state...
    draw_frame(view, rect, dark1_border_color, dark1_border_color,
               dark2_border_color, dark2_border_color);

    dark2_border_color = dark1_border_color;
  } else {
    draw_outer_resessed_frame(view, rect, base, flags, borders);

    if (flags.has(look::ControlState::blend_frame)) {
      dark1_border_color =
          RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = 102};
      dark2_border_color =
          RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = 97};
    } else {
      dark1_border_color = tint_color(base, 1.40F);
      dark2_border_color = tint_color(base, 1.38F);
    }
  }

  if (!flags.has(look::ControlState::disabled) &&
      flags.has(look::ControlState::focused)) {
    dark1_border_color = navigation_color;
    dark2_border_color = navigation_color;
  }

  if (!flags.has(look::ControlState::disabled) &&
      flags.has(look::ControlState::invalid)) {
    dark1_border_color = invalid_color;
    dark2_border_color = invalid_color;
  }

  if (flags.has(look::ControlState::blend_frame)) {
    const DrawingMode old_mode = view->drawing_mode();
    view->set_drawing_mode(DrawingMode::alpha);

    draw_frame(view, rect, dark1_border_color, dark1_border_color,
               dark2_border_color, dark2_border_color, borders);

    view->set_drawing_mode(old_mode);
  } else {
    draw_frame(view, rect, dark1_border_color, dark1_border_color,
               dark2_border_color, dark2_border_color, borders);
  }
}

void HaikuControlLook::draw_group_frame(CompatView* view, Rect& rect,
                                        const Rect& /* updateRect*/,
                                        const RgbColor& base,
                                        look::BorderFlags borders) {
  const RgbColor frame_color = tint_color(base, 1.30F);
  const RgbColor bevel_light = tint_color(base, 0.8F);
  const RgbColor bevel_shadow = tint_color(base, 1.03F);

  draw_frame(view, rect, bevel_shadow, bevel_shadow, bevel_light, bevel_light,
             borders);

  draw_frame(view, rect, frame_color, frame_color, frame_color, frame_color,
             borders);

  draw_frame(view, rect, bevel_light, bevel_light, bevel_shadow, bevel_shadow,
             borders);
}

void HaikuControlLook::draw_label(CompatView* view, const char* label,
                                  Rect rect, const Rect& update_rect,
                                  const RgbColor& base,
                                  look::ControlStateFlags flags,
                                  const RgbColor* text_color) {
  draw_label(view, label, nullptr, rect, update_rect, base, flags,
             default_label_alignment(), text_color);
}

void HaikuControlLook::draw_label(CompatView* view, const char* label,
                                  Rect rect, const Rect& update_rect,
                                  const RgbColor& base,
                                  look::ControlStateFlags flags,
                                  const layout::Alignment& alignment,
                                  const RgbColor* text_color) {
  draw_label(view, label, nullptr, rect, update_rect, base, flags, alignment,
             text_color);
}

void HaikuControlLook::draw_label(CompatView* view, const char* label,
                                  const RgbColor& base,
                                  look::ControlStateFlags flags,
                                  const Point& where,
                                  const RgbColor* text_color) {
  // setup the text color

  // NewGUI: the halo by look::ControlState::label_halo, with \a base the color
  // of the background (Haiku: a view in its desktop window, the parent's
  // view color); no parent view, so no parent's high color.
  const bool is_desktop = flags.has(look::ControlState::label_halo) &&
                          !flags.has(look::ControlState::ignore_outline);

  RgbColor low{};
  RgbColor color{};
  RgbColor glow_color{};

  if (text_color != nullptr) {
    glow_color = *text_color;
  } else if (flags.has(look::ControlState::is_control)) {
    glow_color = ui_color(look::ColorRole::control_text);
  } else {
    glow_color = ui_color(look::ColorRole::panel_text);
  }

  color = glow_color;

  low = base;

  view->push_state();

  if (is_desktop) {
    // enforce proper use of desktop label colors
    if (low.brightness() <= ui_color(look::ColorRole::desktop).brightness()) {
      color = white;
      glow_color = black;
    } else {
      color = black;
      glow_color = white;
    }

    // NewGUI: the outline is always wanted (Haiku asked the background
    // settings of the current workspace, cached in a mutable member)
    {
      Font font;
      font = view->font();

      view->set_drawing_mode(DrawingMode::alpha);
      view->set_blending_mode(SourceAlpha::constant, AlphaFunction::overlay);

      // Draw glow or outline
      if (glow_color.is_light()) {
        font.set_false_bold_width(2.0);
        view->set_font(&font, text::FontMode::false_bold_width);

        glow_color.alpha = 30;
        view->set_high_color(glow_color);
        view->draw_string(label, where);

        font.set_false_bold_width(1.0);
        view->set_font(&font, text::FontMode::false_bold_width);

        glow_color.alpha = 65;
        view->set_high_color(glow_color);
        view->draw_string(label, where);

        font.set_false_bold_width(0.0);
        view->set_font(&font, text::FontMode::false_bold_width);
      } else {
        font.set_false_bold_width(1.0);
        view->set_font(&font, text::FontMode::false_bold_width);

        glow_color.alpha = 30;
        view->set_high_color(glow_color);
        view->draw_string(label, where);

        font.set_false_bold_width(0.0);
        view->set_font(&font, text::FontMode::false_bold_width);

        glow_color.alpha = 200;
        view->set_high_color(glow_color);
        view->draw_string(label, Point(where.x + 1, where.y + 1));
      }
    }
  }

  if (flags.has(look::ControlState::disabled)) {
    color = disable_color(color, low);
  }

  view->set_high_color(color);
  view->set_drawing_mode(DrawingMode::over);
  view->draw_string(label, where);
  view->pop_state();
}

void HaikuControlLook::draw_label(CompatView* view, const char* label,
                                  const Bitmap* icon, Rect rect,
                                  const Rect& update_rect, const RgbColor& base,
                                  look::ControlStateFlags flags,
                                  const layout::Alignment& alignment,
                                  const RgbColor* text_color) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  if (label == nullptr && icon == nullptr) {
    return;
  }

  if (label == nullptr) {
    // icon only
    const Rect aligned_rect =
        LayoutUtils::align_in_frame(rect, icon->bounds().size(), alignment);
    const DrawingMode old_mode = view->drawing_mode();
    view->set_drawing_mode(DrawingMode::over);
    view->draw_bitmap(icon, aligned_rect.left_top());
    view->set_drawing_mode(old_mode);
    return;
  }

  // label, possibly with icon
  float available_width = rect.width() + 1;
  float width = 0;
  float text_offset = 0;
  float height = 0;

  if (icon != nullptr) {
    width = icon->bounds().width() + default_label_spacing() + 1;
    height = icon->bounds().height() + 1;
    text_offset = width;
    available_width -= text_offset;
  }

  // truncate the label if necessary and get the width and height
  String truncated_label(label);

  Font font;
  font = view->font();

  truncated_label = String(font.truncate_string(
      truncated_label, text::TruncationMode::end, available_width));
  width += std::ceil(font.string_width(truncated_label.c_string()));

  FontHeight font_height{};
  font_height = font.height();
  const float text_height =
      std::ceil(font_height.ascent) + std::ceil(font_height.descent);
  height = std::max(height, text_height);

  // handle alignment
  const Rect aligned_rect(
      LayoutUtils::align_on_rect(rect, Size(width - 1, height - 1), alignment));

  if (icon != nullptr) {
    Point location(aligned_rect.left_top());
    if (icon->bounds().height() + 1 < height) {
      location.y += std::ceil((height - icon->bounds().height() - 1) / 2);
    }

    const DrawingMode old_mode = view->drawing_mode();
    view->set_drawing_mode(DrawingMode::over);
    view->draw_bitmap(icon, location);
    view->set_drawing_mode(old_mode);
  }

  Point location(aligned_rect.left + text_offset,
                 aligned_rect.top + std::ceil(font_height.ascent));
  if (text_height < height) {
    location.y += std::ceil((height - text_height) / 2);
  }

  draw_label(view, truncated_label.c_string(), base, flags, location,
             text_color);
}

void HaikuControlLook::get_frame_insets(look::FrameType frame_type,
                                        look::ControlStateFlags flags,
                                        float& left, float& top, float& right,
                                        float& bottom) {
  // All frames have the same inset on each side.
  float inset = 0;

  switch (frame_type) {
    case look::FrameType::button:
      inset = flags.has(look::ControlState::default_button) ? 5.0F : 2.0F;
      break;
    case look::FrameType::group:
    case look::FrameType::menu_field:
      inset = 3;
      break;
    case look::FrameType::scroll_view:
    case look::FrameType::text_control:
      inset = 2;
      break;
  }

  inset = std::ceil(inset * (text_.font_size(text::FontRole::plain) / 12.0F));

  left = inset;
  top = inset;
  right = inset;
  bottom = inset;
}

void HaikuControlLook::get_background_insets(
    look::BackgroundType background_type, look::ControlStateFlags /* flags*/,
    float& left, float& top, float& right, float& bottom) {
  // Most backgrounds have the same inset on each side.
  float inset = 0;

  switch (background_type) {
    case look::BackgroundType::button:
    case look::BackgroundType::menu:
    case look::BackgroundType::menu_bar:
    case look::BackgroundType::menu_field:
    case look::BackgroundType::menu_item:
      inset = 1;
      break;
    case look::BackgroundType::button_with_pop_up:
      left = 1;
      top = 1;
      right = 1 + compose_spacing(button_pop_up_indicator_width);
      bottom = 1;
      return;
    case look::BackgroundType::horizontal_scroll_bar:
      left = 2;
      top = 0;
      right = 1;
      bottom = 0;
      return;
    case look::BackgroundType::vertical_scroll_bar:
      left = 0;
      top = 2;
      right = 0;
      bottom = 1;
      return;
  }

  left = inset;
  top = inset;
  right = inset;
  bottom = inset;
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

void HaikuControlLook::draw_outer_resessed_frame(CompatView* view, Rect& rect,
                                                 const RgbColor& base,
                                                 look::ControlStateFlags flags,
                                                 look::BorderFlags borders) {
  const RgbColor edge_light_color = edge_color(base, false, flags);
  const RgbColor edge_shadow_color = edge_color(base, true, flags);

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

void HaikuControlLook::draw_frame(CompatView* view, Rect& rect,
                                  const RgbColor& left, const RgbColor& top,
                                  const RgbColor& right, const RgbColor& bottom,
                                  look::BorderFlags borders) {
  view->begin_line_array(4);

  if (borders.has(look::Border::left)) {
    view->add_line(Point(rect.left, rect.bottom), Point(rect.left, rect.top),
                   left);
    rect.left++;
  }
  if (borders.has(look::Border::top)) {
    view->add_line(Point(rect.left, rect.top), Point(rect.right, rect.top),
                   top);
    rect.top++;
  }
  if (borders.has(look::Border::right)) {
    view->add_line(Point(rect.right, rect.top), Point(rect.right, rect.bottom),
                   right);
    rect.right--;
  }
  if (borders.has(look::Border::bottom)) {
    view->add_line(Point(rect.left, rect.bottom),
                   Point(rect.right, rect.bottom), bottom);
    rect.bottom--;
  }

  view->end_line_array();
}

void HaikuControlLook::draw_frame(CompatView* view, Rect& rect,
                                  const RgbColor& left, const RgbColor& top,
                                  const RgbColor& right, const RgbColor& bottom,
                                  const RgbColor& right_top,
                                  const RgbColor& left_bottom,
                                  look::BorderFlags borders) {
  view->begin_line_array(6);

  if (borders.has(look::Border::top)) {
    if (borders.has(look::Border::right)) {
      view->add_line(Point(rect.left, rect.top),
                     Point(rect.right - 1, rect.top), top);
      view->add_line(Point(rect.right, rect.top), Point(rect.right, rect.top),
                     right_top);
    } else {
      view->add_line(Point(rect.left, rect.top), Point(rect.right, rect.top),
                     top);
    }
    rect.top++;
  }

  if (borders.has(look::Border::left)) {
    view->add_line(Point(rect.left, rect.top),
                   Point(rect.left, rect.bottom - 1), left);
    view->add_line(Point(rect.left, rect.bottom), Point(rect.left, rect.bottom),
                   left_bottom);
    rect.left++;
  }

  if (borders.has(look::Border::bottom)) {
    view->add_line(Point(rect.left, rect.bottom),
                   Point(rect.right, rect.bottom), bottom);
    rect.bottom--;
  }

  if (borders.has(look::Border::right)) {
    view->add_line(Point(rect.right, rect.bottom), Point(rect.right, rect.top),
                   right);
    rect.right--;
  }

  view->end_line_array();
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

void HaikuControlLook::draw_round_corner_left_top(
    CompatView* view, Rect& corner_rect, const Rect& update_rect,
    const RgbColor& background, const RgbColor& edge_color,
    const RgbColor& frame_color, const RgbColor& bevel_color,
    const GradientLinear& fill_gradient) {
  draw_round_corner_frame_left_top(view, corner_rect, update_rect, background,
                                   edge_color, frame_color);
  draw_round_corner_background_left_top(view, corner_rect, update_rect,
                                        bevel_color, fill_gradient);
}

void HaikuControlLook::draw_round_corner_frame_left_top(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& background, const RgbColor& edge_color,
    const RgbColor& frame_color) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  // background
  view->set_high_color(background);
  view->fill_rect(corner_rect);

  // outer edge
  Rect ellipse_rect(corner_rect);
  ellipse_rect.right = ellipse_rect.left + ellipse_rect.width() * 2;
  ellipse_rect.bottom = ellipse_rect.top + ellipse_rect.height() * 2;

  view->set_high_color(edge_color);
  view->fill_ellipse(ellipse_rect);

  // frame
  ellipse_rect.inset_by(1, 1);
  corner_rect.left++;
  corner_rect.top++;
  view->set_high_color(frame_color);
  view->fill_ellipse(ellipse_rect);

  // prepare for bevel
  corner_rect.left++;
  corner_rect.top++;

  view->pop_state();
}

void HaikuControlLook::draw_round_corner_background_left_top(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& bevel_color, const GradientLinear& fill_gradient) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  Rect ellipse_rect(corner_rect);
  ellipse_rect.right = ellipse_rect.left + ellipse_rect.width() * 2;
  ellipse_rect.bottom = ellipse_rect.top + ellipse_rect.height() * 2;

  // bevel
  view->set_high_color(bevel_color);
  view->fill_ellipse(ellipse_rect);

  // gradient
  ellipse_rect.inset_by(1, 1);
  view->fill_ellipse(ellipse_rect, fill_gradient);

  view->pop_state();
}

void HaikuControlLook::draw_round_corner_right_top(
    CompatView* view, Rect& corner_rect, const Rect& update_rect,
    const RgbColor& background, const RgbColor& edge_top_color,
    const RgbColor& edge_right_color, const RgbColor& frame_top_color,
    const RgbColor& frame_right_color, const RgbColor& bevel_top_color,
    const RgbColor& bevel_right_color, const GradientLinear& fill_gradient) {
  draw_round_corner_frame_right_top(view, corner_rect, update_rect, background,
                                    edge_top_color, edge_right_color,
                                    frame_top_color, frame_right_color);
  draw_round_corner_background_right_top(view, corner_rect, update_rect,
                                         bevel_top_color, bevel_right_color,
                                         fill_gradient);
}

void HaikuControlLook::draw_round_corner_frame_right_top(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& background, const RgbColor& edge_top_color,
    const RgbColor& edge_right_color, const RgbColor& frame_top_color,
    const RgbColor& frame_right_color) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  // background
  view->set_high_color(background);
  view->fill_rect(corner_rect);

  // outer edge
  Rect ellipse_rect(corner_rect);
  ellipse_rect.left = ellipse_rect.right - ellipse_rect.width() * 2;
  ellipse_rect.bottom = ellipse_rect.top + ellipse_rect.height() * 2;

  GradientLinear gradient;
  gradient.add_color(edge_top_color, 0);
  gradient.add_color(edge_right_color, 255);
  gradient.set_start(corner_rect.left_top());
  gradient.set_end(corner_rect.right_bottom());
  view->fill_ellipse(ellipse_rect, gradient);

  // frame
  ellipse_rect.inset_by(1, 1);
  corner_rect.right--;
  corner_rect.top++;
  if (frame_top_color == frame_right_color) {
    view->set_high_color(frame_top_color);
    view->fill_ellipse(ellipse_rect);
  } else {
    gradient.set_color(0, frame_top_color);
    gradient.set_color(1, frame_right_color);
    gradient.set_start(corner_rect.left_top());
    gradient.set_end(corner_rect.right_bottom());
    view->fill_ellipse(ellipse_rect, gradient);
  }

  // prepare for bevel
  corner_rect.right--;
  corner_rect.top++;

  view->pop_state();
}

void HaikuControlLook::draw_round_corner_background_right_top(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& bevel_top_color, const RgbColor& bevel_right_color,
    const GradientLinear& fill_gradient) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  Rect ellipse_rect(corner_rect);
  ellipse_rect.left = ellipse_rect.right - ellipse_rect.width() * 2;
  ellipse_rect.bottom = ellipse_rect.top + ellipse_rect.height() * 2;

  // bevel
  GradientLinear gradient;
  gradient.add_color(bevel_top_color, 0);
  gradient.add_color(bevel_right_color, 255);
  gradient.set_start(corner_rect.left_top());
  gradient.set_end(corner_rect.right_bottom());
  view->fill_ellipse(ellipse_rect, gradient);

  // gradient
  ellipse_rect.inset_by(1, 1);
  view->fill_ellipse(ellipse_rect, fill_gradient);

  view->pop_state();
}

void HaikuControlLook::draw_round_corner_left_bottom(
    CompatView* view, Rect& corner_rect, const Rect& update_rect,
    const RgbColor& background, const RgbColor& edge_left_color,
    const RgbColor& edge_bottom_color, const RgbColor& frame_left_color,
    const RgbColor& frame_bottom_color, const RgbColor& bevel_left_color,
    const RgbColor& bevel_bottom_color, const GradientLinear& fill_gradient) {
  draw_round_corner_frame_left_bottom(
      view, corner_rect, update_rect, background, edge_left_color,
      edge_bottom_color, frame_left_color, frame_bottom_color);
  draw_round_corner_background_left_bottom(view, corner_rect, update_rect,
                                           bevel_left_color, bevel_bottom_color,
                                           fill_gradient);
}

void HaikuControlLook::draw_round_corner_frame_left_bottom(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& background, const RgbColor& edge_left_color,
    const RgbColor& edge_bottom_color, const RgbColor& frame_left_color,
    const RgbColor& frame_bottom_color) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  // background
  view->set_high_color(background);
  view->fill_rect(corner_rect);

  // outer edge
  Rect ellipse_rect(corner_rect);
  ellipse_rect.right = ellipse_rect.left + ellipse_rect.width() * 2;
  ellipse_rect.top = ellipse_rect.bottom - ellipse_rect.height() * 2;

  GradientLinear gradient;
  gradient.add_color(edge_left_color, 0);
  gradient.add_color(edge_bottom_color, 255);
  gradient.set_start(corner_rect.left_top());
  gradient.set_end(corner_rect.right_bottom());
  view->fill_ellipse(ellipse_rect, gradient);

  // frame
  ellipse_rect.inset_by(1, 1);
  corner_rect.left++;
  corner_rect.bottom--;
  if (frame_left_color == frame_bottom_color) {
    view->set_high_color(frame_left_color);
    view->fill_ellipse(ellipse_rect);
  } else {
    gradient.set_color(0, frame_left_color);
    gradient.set_color(1, frame_bottom_color);
    gradient.set_start(corner_rect.left_top());
    gradient.set_end(corner_rect.right_bottom());
    view->fill_ellipse(ellipse_rect, gradient);
  }

  // prepare for bevel
  corner_rect.left++;
  corner_rect.bottom--;

  view->pop_state();
}

void HaikuControlLook::draw_round_corner_background_left_bottom(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& bevel_left_color, const RgbColor& bevel_bottom_color,
    const GradientLinear& fill_gradient) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  Rect ellipse_rect(corner_rect);
  ellipse_rect.right = ellipse_rect.left + ellipse_rect.width() * 2;
  ellipse_rect.top = ellipse_rect.bottom - ellipse_rect.height() * 2;

  // bevel
  GradientLinear gradient;
  gradient.add_color(bevel_left_color, 0);
  gradient.add_color(bevel_bottom_color, 255);
  gradient.set_start(corner_rect.left_top());
  gradient.set_end(corner_rect.right_bottom());
  view->fill_ellipse(ellipse_rect, gradient);

  // gradient
  ellipse_rect.inset_by(1, 1);
  view->fill_ellipse(ellipse_rect, fill_gradient);

  view->pop_state();
}

void HaikuControlLook::draw_round_corner_right_bottom(
    CompatView* view, Rect& corner_rect, const Rect& update_rect,
    const RgbColor& background, const RgbColor& edge_color,
    const RgbColor& frame_color, const RgbColor& bevel_color,
    const GradientLinear& fill_gradient) {
  draw_round_corner_frame_right_bottom(view, corner_rect, update_rect,
                                       background, edge_color, frame_color);
  draw_round_corner_background_right_bottom(view, corner_rect, update_rect,
                                            bevel_color, fill_gradient);
}

void HaikuControlLook::draw_round_corner_frame_right_bottom(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& background, const RgbColor& edge_color,
    const RgbColor& frame_color) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  // background
  view->set_high_color(background);
  view->fill_rect(corner_rect);

  // outer edge
  Rect ellipse_rect(corner_rect);
  ellipse_rect.left = ellipse_rect.right - ellipse_rect.width() * 2;
  ellipse_rect.top = ellipse_rect.bottom - ellipse_rect.height() * 2;

  view->set_high_color(edge_color);
  view->fill_ellipse(ellipse_rect);

  // frame
  ellipse_rect.inset_by(1, 1);
  corner_rect.right--;
  corner_rect.bottom--;
  view->set_high_color(frame_color);
  view->fill_ellipse(ellipse_rect);

  // prepare for bevel
  corner_rect.right--;
  corner_rect.bottom--;

  view->pop_state();
}

void HaikuControlLook::draw_round_corner_background_right_bottom(
    CompatView* view, Rect& corner_rect, const Rect& /* updateRect*/,
    const RgbColor& bevel_color, const GradientLinear& fill_gradient) {
  view->push_state();

  // constrain clipping region to corner
  view->clip_to_rect(corner_rect);

  Rect ellipse_rect(corner_rect);
  ellipse_rect.left = ellipse_rect.right - ellipse_rect.width() * 2;
  ellipse_rect.top = ellipse_rect.bottom - ellipse_rect.height() * 2;

  // bevel
  view->set_high_color(bevel_color);
  view->fill_ellipse(ellipse_rect);

  // gradient
  ellipse_rect.inset_by(1, 1);
  view->fill_ellipse(ellipse_rect, fill_gradient);

  view->pop_state();
}

void HaikuControlLook::draw_round_bar_corner(
    CompatView* view, Rect& rect, const Rect& update_rect,
    const RgbColor& edge_light_color, const RgbColor& edge_shadow_color,
    const RgbColor& frame_light_color, const RgbColor& frame_shadow_color,
    const RgbColor& fill_light_color, const RgbColor& fill_shadow_color,
    float left_inset, float top_inset, float right_inset, float bottom_inset,
    layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  GradientLinear gradient;
  gradient.add_color(edge_shadow_color, 0);
  gradient.add_color(edge_light_color, 255);
  gradient.set_start(rect.left_top());
  if (orientation == layout::Orientation::horizontal) {
    gradient.set_end(rect.left_bottom());
  } else {
    gradient.set_end(rect.right_top());
  }

  view->fill_ellipse(rect, gradient);

  rect.left += left_inset;
  rect.top += top_inset;
  rect.right += right_inset;
  rect.bottom += bottom_inset;

  gradient.make_empty();
  gradient.add_color(frame_shadow_color, 0);
  gradient.add_color(frame_light_color, 255);
  gradient.set_start(rect.left_top());
  if (orientation == layout::Orientation::horizontal) {
    gradient.set_end(rect.left_bottom());
  } else {
    gradient.set_end(rect.right_top());
  }

  view->fill_ellipse(rect, gradient);

  rect.left += left_inset;
  rect.top += top_inset;
  rect.right += right_inset;
  rect.bottom += bottom_inset;

  gradient.make_empty();
  gradient.add_color(fill_shadow_color, 0);
  gradient.add_color(fill_light_color, 255);
  gradient.set_start(rect.left_top());
  if (orientation == layout::Orientation::horizontal) {
    gradient.set_end(rect.left_bottom());
  } else {
    gradient.set_end(rect.right_top());
  }

  view->fill_ellipse(rect, gradient);
}

RgbColor HaikuControlLook::edge_color(const RgbColor& base, bool shadow,
                                      look::ControlStateFlags flags) {
  RgbColor edge_color{};

  if (flags.has(look::ControlState::blend_frame)) {
    edge_color = blended_edge_color(shadow, flags);
  } else {
    edge_color = tinted_edge_color(base, shadow, flags);
  }

  return edge_color;
}

RgbColor HaikuControlLook::frame_light_color(const RgbColor& base,
                                             look::ControlStateFlags flags) {
  if (flags.has(look::ControlState::focused)) {
    return ui_color(look::ColorRole::keyboard_navigation);
  }

  if (flags.has(look::ControlState::activated)) {
    return frame_shadow_color(
        base, flags & ~look::ControlStateFlags(look::ControlState::activated));
  }

  RgbColor frame_light_color{};

  if (flags.has(look::ControlState::disabled)) {
    // a disabled frame is not blended (blend_frame is ignored, as in Haiku)
    frame_light_color = tint_color(base, 1.145F);

    if (flags.has(look::ControlState::default_button)) {
      frame_light_color = tint_color(frame_light_color, 1.14F);
    }
  } else {
    if (flags.has(look::ControlState::blend_frame)) {
      frame_light_color =
          RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = 75};
    } else {
      frame_light_color = tint_color(base, 1.35F);
    }

    if (flags.has(look::ControlState::default_button)) {
      frame_light_color = tint_color(frame_light_color, 1.35F);
    }
  }

  return frame_light_color;
}

RgbColor HaikuControlLook::frame_shadow_color(const RgbColor& base,
                                              look::ControlStateFlags flags) {
  if (flags.has(look::ControlState::focused)) {
    return ui_color(look::ColorRole::keyboard_navigation);
  }

  if (flags.has(look::ControlState::activated)) {
    return frame_light_color(
        base, flags & ~look::ControlStateFlags(look::ControlState::activated));
  }

  RgbColor frame_shadow_color{};

  if (flags.has(look::ControlState::disabled)) {
    // a disabled frame is not blended (blend_frame is ignored, as in Haiku)
    frame_shadow_color = tint_color(base, 1.26F);

    if (flags.has(look::ControlState::default_button)) {
      frame_shadow_color = tint_color(base, 1.145F);
      frame_shadow_color = tint_color(frame_shadow_color, 1.12F);
    }
  } else {
    if (flags.has(look::ControlState::default_button)) {
      if (flags.has(look::ControlState::blend_frame)) {
        frame_shadow_color =
            RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = 75};
      } else {
        frame_shadow_color = tint_color(base, 1.33F);
      }

      frame_shadow_color = tint_color(frame_shadow_color, 1.5);
    } else {
      if (flags.has(look::ControlState::blend_frame)) {
        frame_shadow_color =
            RgbColor{.red = 0, .green = 0, .blue = 0, .alpha = 95};
      } else {
        frame_shadow_color = tint_color(base, 1.485F);
      }
    }
  }

  return frame_shadow_color;
}

RgbColor HaikuControlLook::bevel_light_color(const RgbColor& base,
                                             look::ControlStateFlags flags) {
  RgbColor bevel_light_color{};

  if (flags.has(look::ControlState::activated)) {
    bevel_light_color = tint_color(base, 1.17F);
  } else if (flags.has(look::ControlState::disabled)) {
    bevel_light_color = tint_color(base, look::lighten1_tint);
  } else {
    bevel_light_color = tint_color(base, 0.2F);
  }

  return bevel_light_color;
}

RgbColor HaikuControlLook::bevel_shadow_color(const RgbColor& base,
                                              look::ControlStateFlags flags) {
  RgbColor bevel_shadow_color{};

  if (flags.has(look::ControlState::activated)) {
    bevel_shadow_color = tint_color(base, 1.17F);
  } else if (flags.has(look::ControlState::disabled)) {
    bevel_shadow_color = base;
  } else {
    bevel_shadow_color = tint_color(base, 1.105F);
  }

  return bevel_shadow_color;
}

void HaikuControlLook::fill_gradient(CompatView* view, const Rect& rect,
                                     const RgbColor& base, float top_tint,
                                     float bottom_tint,
                                     layout::Orientation orientation) {
  GradientLinear gradient;
  make_gradient(gradient, rect, base, top_tint, bottom_tint, orientation);
  view->fill_rect(rect, gradient);
}

void HaikuControlLook::fill_glossy_gradient(CompatView* view, const Rect& rect,
                                            const RgbColor& base,
                                            float top_tint, float middle1_tint,
                                            float middle2_tint,
                                            float bottom_tint,
                                            layout::Orientation orientation) {
  GradientLinear gradient;
  make_glossy_gradient(gradient, rect, base, top_tint, middle1_tint,
                       middle2_tint, bottom_tint, orientation);
  view->fill_rect(rect, gradient);
}

void HaikuControlLook::make_gradient(GradientLinear& gradient, const Rect& rect,
                                     const RgbColor& base, float top_tint,
                                     float bottom_tint,
                                     layout::Orientation orientation) {
  gradient.add_color(tint_color(base, top_tint), 0);
  gradient.add_color(tint_color(base, bottom_tint), 255);
  gradient.set_start(rect.left_top());
  if (orientation == layout::Orientation::horizontal) {
    gradient.set_end(rect.left_bottom());
  } else {
    gradient.set_end(rect.right_top());
  }
}

void HaikuControlLook::make_glossy_gradient(
    GradientLinear& gradient, const Rect& rect, const RgbColor& base,
    float top_tint, float middle1_tint, float middle2_tint, float bottom_tint,
    layout::Orientation orientation) {
  gradient.add_color(tint_color(base, top_tint), 0);
  gradient.add_color(tint_color(base, middle1_tint), 132);
  gradient.add_color(tint_color(base, middle2_tint), 136);
  gradient.add_color(tint_color(base, bottom_tint), 255);
  gradient.set_start(rect.left_top());
  if (orientation == layout::Orientation::horizontal) {
    gradient.set_end(rect.left_bottom());
  } else {
    gradient.set_end(rect.right_top());
  }
}

void HaikuControlLook::make_button_gradient(GradientLinear& gradient,
                                            Rect& rect, const RgbColor& base,
                                            look::ControlStateFlags flags,
                                            layout::Orientation orientation) {
  float top_tint = 0.6F;
  float middle_tint1 = 0.75;
  float middle_tint2 = 0.9F;
  float bottom_tint = 1.01F;

  if (flags.has(look::ControlState::activated)) {
    top_tint = 1.135F;
    bottom_tint = 1.105F;
  }

  if (flags.has(look::ControlState::disabled)) {
    top_tint = (top_tint + look::no_tint) / 2;
    middle_tint1 = (middle_tint1 + look::no_tint) / 2;
    middle_tint2 = (middle_tint2 + look::no_tint) / 2;
    bottom_tint = (bottom_tint + look::no_tint) / 2;
  } else if (flags.has(look::ControlState::hover)) {
    top_tint *= hover_tint_factor;
    middle_tint1 *= hover_tint_factor;
    middle_tint2 *= hover_tint_factor;
    bottom_tint *= hover_tint_factor;
  }

  if (flags.has(look::ControlState::activated)) {
    make_gradient(gradient, rect, base, top_tint, bottom_tint, orientation);
  } else {
    make_glossy_gradient(gradient, rect, base, top_tint, middle_tint1,
                         middle_tint2, bottom_tint, orientation);
  }
}

bool HaikuControlLook::radio_button_and_check_box_mark_color(
    const RgbColor& base, RgbColor& color,
    look::ControlStateFlags flags) const {
  if (!flags.has_any((look::ControlState::activated |
                      look::ControlState::partially_activated |
                      look::ControlState::clicked))) {
    // no mark to be drawn at all
    return false;
  }

  color = ui_color(look::ColorRole::control_mark);

  float mix = 1.0;

  if (flags.has(look::ControlState::disabled)) {
    // activated, but disabled
    mix = 0.4F;
  } else if (flags.has(look::ControlState::clicked)) {
    if (flags.has(look::ControlState::activated)) {
      // losing activation
      mix = 0.7F;
    } else {
      // becoming activated (or losing partial activation)
      mix = 0.3F;
    }
  } else {
    // simply activated or partially activated
  }

  color.red = static_cast<std::uint8_t>((static_cast<float>(color.red) * mix) +
                                        (base.red * (1.0 - mix)));
  color.green = static_cast<std::uint8_t>(
      (static_cast<float>(color.green) * mix) + (base.green * (1.0 - mix)));
  color.blue = static_cast<std::uint8_t>(
      (static_cast<float>(color.blue) * mix) + (base.blue * (1.0 - mix)));

  return true;
}

}  // namespace ngui::compat
