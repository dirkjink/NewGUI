/*
 * Copyright 2003-2023 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/add-ons/control_look/BeControlLook/BeControlLook.cpp
 * (commit b1d497bb69), BControlLook resembling BeOS R5, line by line over the
 * internal compatibility layer (specification 17, 23.2: M13-Be). The adapter
 * BeLook makes an ngui::look::ControlLook of it.
 *
 * Changes to the original, each marked with "NewGUI:" in the code:
 * - The halo of labels on Haiku's desktop (glow, outline) comes with
 *   look::ControlState::label_halo (B_LABEL_HALO), which the caller sets
 *   (Haiku: views in its desktop window); it is always drawn then, without
 *   Haiku's mutable cache of the workspace's background settings (specification
 *   18.3, L4).
 * - Flags(BControl*) comes with the controls (L8).
 * - B_OP_INVERT for the pressed button is replaced by a darkened, half
 *   transparent rectangle (specification 16).
 * - be_plain_font is the plain font of the TextSystem given to the
 *   constructor.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      DarkWyrm, bpmagic@columbus.rr.com
 *      Marc Flerackers, mflerackers@androme.be
 *      François Revol, revol@free.fr
 *      John Scipione, jscipione@gmail.com
 *      Clemens Zeidler, haiku@clemens-zeidler.de
 */

/*! BControlLook resembling BeOS R5 */

#include <libngui/look/be/private/be_control_look.hpp>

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

static const float button_pop_up_indicator_width = 11;

static const RgbColor black = {.red = 0, .green = 0, .blue = 0, .alpha = 255};
static const RgbColor white = {
    .red = 255, .green = 255, .blue = 255, .alpha = 255};

namespace {

// Positions and colors of a slider's hash marks.
struct HashMarkLines {
  float start_pos;
  float factor;
  std::int32_t count;
  RgbColor dark_color;
  RgbColor light_color;
};

// Draws the hash marks above a horizontal or left of a vertical slider.
void draw_top_or_left_hash_marks(CompatView* view, const Rect& rect,
                                 const HashMarkLines& lines,
                                 layout::Orientation orientation) {
  view->begin_line_array(lines.count * 2);

  if (orientation == layout::Orientation::horizontal) {
    float pos = lines.start_pos;
    for (std::int32_t i = 0; i < lines.count; i++) {
      view->add_line(Point(pos, rect.top), Point(pos, rect.top + 4),
                     lines.dark_color);
      view->add_line(Point(pos + 1, rect.top), Point(pos + 1, rect.top + 4),
                     lines.light_color);

      pos += lines.factor;
    }
  } else {
    float pos = lines.start_pos;
    for (std::int32_t i = 0; i < lines.count; i++) {
      view->add_line(Point(rect.left, pos), Point(rect.left + 4, pos),
                     lines.dark_color);
      view->add_line(Point(rect.left, pos + 1), Point(rect.left + 4, pos + 1),
                     lines.light_color);

      pos += lines.factor;
    }
  }

  view->end_line_array();
}

// Draws the hash marks below a horizontal or right of a vertical slider.
void draw_bottom_or_right_hash_marks(CompatView* view, const Rect& rect,
                                     const HashMarkLines& lines,
                                     layout::Orientation orientation) {
  view->begin_line_array(lines.count * 2);

  if (orientation == layout::Orientation::horizontal) {
    float pos = lines.start_pos;
    for (std::int32_t i = 0; i < lines.count; i++) {
      view->add_line(Point(pos, rect.bottom - 4), Point(pos, rect.bottom),
                     lines.dark_color);
      view->add_line(Point(pos + 1, rect.bottom - 4),
                     Point(pos + 1, rect.bottom), lines.light_color);

      pos += lines.factor;
    }
  } else {
    float pos = lines.start_pos;
    for (std::int32_t i = 0; i < lines.count; i++) {
      view->add_line(Point(rect.right - 4, pos), Point(rect.right, pos),
                     lines.dark_color);
      view->add_line(Point(rect.right - 4, pos + 1), Point(rect.right, pos + 1),
                     lines.light_color);

      pos += lines.factor;
    }
  }

  view->end_line_array();
}

// Adds one line in the given color per requested border and insets the rect
// past it.
void add_border_lines(CompatView* view, Rect& rect, const RgbColor& color,
                      look::BorderFlags borders) {
  if (borders.has(look::Border::left)) {
    view->add_line(rect.left_bottom(), rect.left_top(), color);
    rect.left++;
  }
  if (borders.has(look::Border::top)) {
    view->add_line(rect.left_top(), rect.right_top(), color);
    rect.top++;
  }
  if (borders.has(look::Border::right)) {
    view->add_line(rect.right_top(), rect.right_bottom(), color);
    rect.right--;
  }
  if (borders.has(look::Border::bottom)) {
    view->add_line(rect.right_bottom(), rect.left_bottom(), color);
    rect.bottom--;
  }
}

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

BeControlLook::BeControlLook(const text::TextSystem& text,
                             const look::Palette& palette)
    : text_(text), palette_(palette) {}

BeControlLook::~BeControlLook() = default;

layout::Alignment BeControlLook::default_label_alignment() const {
  return layout::Alignment(layout::HorizontalAlignment::left,
                           layout::VerticalAlignment::middle);
}

float BeControlLook::default_label_spacing() const {
  return std::ceil(
      static_cast<float>(text_.font_size(text::FontRole::plain) / 2.0));
}

float BeControlLook::default_item_spacing() const {
  return std::ceil(
      static_cast<float>(text_.font_size(text::FontRole::plain) * 0.85));
}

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

void BeControlLook::draw_check_box(CompatView* view, Rect& rect,
                                   const Rect& update_rect,
                                   const RgbColor& base,
                                   look::ControlStateFlags flags) {
  if (!rect.intersects(update_rect)) {
    return;
  }

  const bool is_enabled = !flags.has(look::ControlState::disabled);
  const bool is_activated = flags.has(look::ControlState::activated);
  const bool is_focused = flags.has(look::ControlState::focused);
  const bool is_clicked = flags.has(look::ControlState::clicked);

  const RgbColor lighten1 = tint_color(base, look::lighten1_tint);
  const RgbColor lighten_max = tint_color(base, look::lighten_max_tint);
  const RgbColor darken1 = tint_color(base, look::darken1_tint);
  const RgbColor darken2 = tint_color(base, look::darken2_tint);
  const RgbColor darken3 = tint_color(base, look::darken3_tint);
  const RgbColor darken4 = tint_color(base, look::darken4_tint);

  view->set_low_color(base);

  if (is_enabled) {
    // Filling
    view->set_high_color(lighten_max);
    view->fill_rect(rect);

    // Box
    if (is_clicked) {
      view->set_high_color(darken3);
      view->stroke_rect(rect);

      rect.inset_by(1, 1);

      view->begin_line_array(6);

      view->add_line(Point(rect.left, rect.bottom), Point(rect.left, rect.top),
                     darken2);
      view->add_line(Point(rect.left, rect.top), Point(rect.right, rect.top),
                     darken2);
      view->add_line(Point(rect.left, rect.bottom),
                     Point(rect.right, rect.bottom), darken4);
      view->add_line(Point(rect.right, rect.bottom),
                     Point(rect.right, rect.top), darken4);

      view->end_line_array();
    } else {
      view->begin_line_array(6);

      view->add_line(Point(rect.left, rect.bottom), Point(rect.left, rect.top),
                     darken1);
      view->add_line(Point(rect.left, rect.top), Point(rect.right, rect.top),
                     darken1);

      rect.inset_by(1, 1);
      view->add_line(Point(rect.left, rect.bottom), Point(rect.left, rect.top),
                     darken4);
      view->add_line(Point(rect.left, rect.top), Point(rect.right, rect.top),
                     darken4);
      view->add_line(Point(rect.left + 1, rect.bottom),
                     Point(rect.right, rect.bottom), base);
      view->add_line(Point(rect.right, rect.bottom),
                     Point(rect.right, rect.top + 1), base);

      view->end_line_array();
    }

    // Focus
    if (is_focused) {
      view->set_drawing_mode(DrawingMode::over);
      view->set_high_color(
          view->ui_color(look::ColorRole::keyboard_navigation));
      view->stroke_rect(rect);
      view->set_drawing_mode(DrawingMode::copy);
    }
  } else {
    // Filling
    view->set_high_color(lighten1);
    view->fill_rect(rect);

    // Box
    view->begin_line_array(6);

    view->add_line(Point(rect.left, rect.bottom), Point(rect.left, rect.top),
                   base);
    view->add_line(Point(rect.left, rect.top), Point(rect.right, rect.top),
                   base);

    rect.inset_by(1, 1);
    view->add_line(Point(rect.left, rect.bottom), Point(rect.left, rect.top),
                   darken2);
    view->add_line(Point(rect.left, rect.top), Point(rect.right, rect.top),
                   darken2);
    view->add_line(Point(rect.left + 1, rect.bottom),
                   Point(rect.right, rect.bottom), darken1);
    view->add_line(Point(rect.right, rect.bottom),
                   Point(rect.right, rect.top + 1), darken1);

    view->end_line_array();
  }

  // Checkmark
  if (is_activated) {
    rect.inset_by(4, 4);

    const float pen_size = std::max(1.0F, 2.0F);
    if (pen_size > 1 && std::fmod(pen_size, 2.0F) == 0) {
      // Tweak ends to "include" the pixel at the index,
      // we need to do this in order to produce results like R5,
      // where coordinates were inclusive
      rect.right++;
      rect.bottom++;
    }

    view->set_pen_size(pen_size);
    view->set_drawing_mode(DrawingMode::over);
    if (is_enabled) {
      view->set_high_color(view->ui_color(look::ColorRole::control_mark));
    } else {
      view->set_high_color(
          tint_color(view->ui_color(look::ColorRole::control_mark),
                     look::disabled_mark_tint));
    }
    view->stroke_line(rect.left_top(), rect.right_bottom());
    view->stroke_line(rect.left_bottom(), rect.right_top());
  }
}

void BeControlLook::draw_radio_button(CompatView* view, Rect& rect,
                                      const Rect& update_rect,
                                      const RgbColor& /* base*/,
                                      look::ControlStateFlags flags) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  const bool is_enabled = !flags.has(look::ControlState::disabled);
  const bool is_activated = flags.has(look::ControlState::activated);
  const bool is_focused = flags.has(look::ControlState::focused);

  // colors
  const RgbColor bg = view->ui_color(look::ColorRole::panel_background);
  RgbColor lightenmax{};
  RgbColor lighten1{};
  RgbColor darken1{};
  RgbColor darken2{};
  RgbColor darken3{};

  const RgbColor mark_color = view->ui_color(look::ColorRole::control_mark);
  RgbColor knob{};
  RgbColor knob_dark{};
  RgbColor knob_light{};

  if (is_enabled) {
    lightenmax = tint_color(bg, look::lighten_max_tint);
    lighten1 = tint_color(bg, look::lighten1_tint);
    darken1 = tint_color(bg, look::darken1_tint);
    darken2 = tint_color(bg, look::darken2_tint);
    darken3 = tint_color(bg, look::darken3_tint);

    knob = mark_color;
    knob_dark = tint_color(mark_color, look::darken3_tint);
    knob_light = tint_color(mark_color, 0.15F);
  } else {
    lightenmax = tint_color(bg, look::lighten2_tint);
    lighten1 = bg;
    darken1 = bg;
    darken2 = tint_color(bg, look::darken1_tint);
    darken3 = tint_color(bg, look::darken2_tint);

    knob = tint_color(mark_color, look::lighten2_tint);
    knob_dark = tint_color(mark_color, look::lighten1_tint);
    knob_light = tint_color(
        mark_color, (look::lighten2_tint + look::lighten_max_tint) / 2.0);
  }

  rect.inset_by(2, 2);

  view->set_low_color(bg);

  // dot
  if (is_activated) {
    // full
    view->set_high_color(knob_dark);
    view->fill_ellipse(rect);

    view->set_high_color(knob);
    view->fill_ellipse(
        Rect(rect.left + 2, rect.top + 2, rect.right - 3, rect.bottom - 3));

    view->set_high_color(knob_light);
    view->fill_ellipse(
        Rect(rect.left + 3, rect.top + 3, rect.right - 5, rect.bottom - 5));
  } else {
    // empty
    view->set_high_color(lightenmax);
    view->fill_ellipse(rect);
  }

  rect.inset_by(-1, -1);

  // outer circle
  if (is_focused) {
    // indicating "about to change value"
    view->set_high_color(view->ui_color(look::ColorRole::keyboard_navigation));
    view->set_pen_size(2);
    view->set_drawing_mode(DrawingMode::over);
    view->stroke_ellipse(rect.inset_by_copy(1, 1));
    view->set_drawing_mode(DrawingMode::copy);
    view->set_pen_size(1);
  } else {
    view->set_high_color(darken1);
    view->stroke_arc(rect, 45.0, 180.0);
    view->set_high_color(lightenmax);
    view->stroke_arc(rect, 45.0, -180.0);
  }

  // inner circle
  view->set_high_color(darken3);
  view->stroke_arc(rect, 45.0, 180.0);
  view->set_high_color(bg);
  view->stroke_arc(rect, 45.0, -180.0);

  // for faster font rendering, we restore B_OP_COPY
  view->set_drawing_mode(DrawingMode::copy);
}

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

void BeControlLook::draw_status_bar(CompatView* view, Rect& rect,
                                    const Rect& update_rect,
                                    const RgbColor& base,
                                    const RgbColor& bar_color,
                                    float progress_position) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->push_state();

  // draw background
  view->set_high_color(base);
  view->fill_rect(rect);

  // draw frame around bar
  draw_text_control_border(view, rect, update_rect,
                           tint_color(base, look::darken1_tint));

  // filled and nonfilled rects
  Rect filled_rect(rect);
  filled_rect.right = progress_position - 1;
  Rect nonfilled_rect(rect);
  nonfilled_rect.left = progress_position;

  const bool draw_filled = filled_rect.width() > 0;
  const bool draw_nonfilled = nonfilled_rect.width() > 0;

  // filled
  if (draw_filled) {
    const RgbColor light = tint_color(bar_color, 0.6F);
    const RgbColor dark = tint_color(bar_color, 1.4F);
    // Light top and left, dark right and bottom.
    // NOLINTNEXTLINE(readability-suspicious-call-argument)
    draw_frame(view, filled_rect, light, light, dark, dark);

    view->set_high_color(bar_color);
    view->fill_rect(filled_rect);
  }

  // nonfilled
  if (draw_nonfilled) {
    view->set_high_color(view->ui_color(look::ColorRole::control_background));
    view->fill_rect(nonfilled_rect);
  }

  view->pop_state();
}

RgbColor BeControlLook::slider_bar_color(const RgbColor& /* base*/) {
  // NewGUI: ui_color() without a view reads the palette of the caller.
  return tint_color(
      to_rgb_color(palette_.get(look::ColorRole::panel_background)),
      look::darken1_tint);
}

void BeControlLook::draw_slider_bar(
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

void BeControlLook::draw_slider_bar(CompatView* view, Rect rect,
                                    const Rect& update_rect,
                                    const RgbColor& base, RgbColor fill_color,
                                    look::ControlStateFlags /* flags*/,
                                    layout::Orientation /* orientation*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->set_high_color(fill_color);
  view->fill_rect(rect);

  const RgbColor lightenmax = tint_color(base, look::lighten_max_tint);
  const RgbColor darken1 = tint_color(base, look::darken1_tint);
  const RgbColor darken2 = tint_color(base, look::darken2_tint);
  const RgbColor darkenmax = tint_color(base, look::darken_max_tint);

  view->begin_line_array(9);

  view->add_line(Point(rect.left, rect.top), Point(rect.left + 1, rect.top),
                 darken1);
  view->add_line(Point(rect.left, rect.bottom),
                 Point(rect.left + 1, rect.bottom), darken1);
  view->add_line(Point(rect.right - 1, rect.top), Point(rect.right, rect.top),
                 darken1);

  view->add_line(Point(rect.left + 1, rect.top),
                 Point(rect.right - 1, rect.top), darken2);
  view->add_line(Point(rect.left, rect.bottom - 1),
                 Point(rect.left, rect.top + 1), darken2);

  view->add_line(Point(rect.left + 1, rect.bottom),
                 Point(rect.right, rect.bottom), lightenmax);
  view->add_line(Point(rect.right, rect.top + 1),
                 Point(rect.right, rect.bottom), lightenmax);

  rect.inset_by(1, 1);

  view->add_line(Point(rect.left, rect.top), Point(rect.left, rect.bottom),
                 darkenmax);
  view->add_line(Point(rect.left, rect.top), Point(rect.right, rect.top),
                 darkenmax);

  view->end_line_array();
}

void BeControlLook::draw_slider_thumb(CompatView* view, Rect& rect,
                                      const Rect& update_rect,
                                      const RgbColor& base,
                                      look::ControlStateFlags /* flags*/,
                                      layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  const RgbColor lighten2 = tint_color(base, look::lighten2_tint);
  const RgbColor dark = tint_color(base, 1.333F);    // 144
  const RgbColor darker = tint_color(base, 1.444F);  // 120
  const RgbColor darkenmax = tint_color(base, look::darken_max_tint);

  view->begin_line_array(14);

  // outline
  view->add_line(Point(rect.left, rect.bottom - 2),
                 Point(rect.left, rect.top + 1), darker);
  view->add_line(Point(rect.left + 1, rect.top),
                 Point(rect.right - 2, rect.top), darker);
  view->add_line(Point(rect.right, rect.top + 2),
                 Point(rect.right, rect.bottom - 1), darker);
  view->add_line(Point(rect.left + 2, rect.bottom),
                 Point(rect.right - 1, rect.bottom), darker);

  // first bevel
  rect.inset_by(1, 1);

  view->set_high_color(lighten2);
  view->fill_rect(rect);

  view->add_line(Point(rect.left, rect.bottom),
                 Point(rect.right - 1, rect.bottom), darkenmax);
  view->add_line(Point(rect.right, rect.bottom - 1),
                 Point(rect.right, rect.top), darkenmax);

  rect.inset_by(1, 1);

  // second bevel and center dots
  view->set_high_color(dark);
  view->add_line(Point(rect.left, rect.bottom), Point(rect.right, rect.bottom),
                 dark);
  view->add_line(Point(rect.right, rect.top), Point(rect.right, rect.bottom),
                 dark);

  // center dots
  const float h_center = rect.width() / 2;
  const float v_middle = rect.height() / 2;
  if (orientation == layout::Orientation::horizontal) {
    view->add_line(Point(rect.left + h_center, rect.top + 1),
                   Point(rect.left + h_center, rect.top + 1), dark);
    view->add_line(Point(rect.left + h_center, rect.top + 3),
                   Point(rect.left + h_center, rect.top + 3), dark);
    view->add_line(Point(rect.left + h_center, rect.top + 5),
                   Point(rect.left + h_center, rect.top + 5), dark);
  } else {
    view->add_line(Point(rect.left + 1, rect.top + v_middle),
                   Point(rect.left + 1, rect.top + v_middle), dark);
    view->add_line(Point(rect.left + 3, rect.top + v_middle),
                   Point(rect.left + 3, rect.top + v_middle), dark);
    view->add_line(Point(rect.left + 5, rect.top + v_middle - 1),
                   Point(rect.left + 5, rect.top + v_middle), dark);
  }

  view->add_line(Point(rect.right + 1, rect.bottom + 1),
                 Point(rect.right + 1, rect.bottom + 1), dark);

  rect.inset_by(1, 1);

  // third bevel
  view->add_line(Point(rect.left, rect.bottom), Point(rect.right, rect.bottom),
                 base);
  view->add_line(Point(rect.right, rect.top), Point(rect.right, rect.bottom),
                 base);

  view->end_line_array();
}

void BeControlLook::draw_slider_triangle(CompatView* view, Rect& rect,
                                         const Rect& update_rect,
                                         const RgbColor& base,
                                         look::ControlStateFlags flags,
                                         layout::Orientation orientation) {
  draw_slider_triangle(view, rect, update_rect, base, base, flags, orientation);
}

void BeControlLook::draw_slider_triangle(CompatView* view, Rect& rect,
                                         const Rect& update_rect,
                                         const RgbColor& base,
                                         const RgbColor& /* fill*/,
                                         look::ControlStateFlags /* flags*/,
                                         layout::Orientation orientation) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  const RgbColor lighten1 = tint_color(base, look::lighten1_tint);
  const RgbColor darken2 = tint_color(base, look::darken2_tint);
  const RgbColor darkenmax = tint_color(base, look::darken_max_tint);

  if (orientation == layout::Orientation::horizontal) {
    view->set_high_color(lighten1);
    view->fill_triangle(Point(rect.left, rect.bottom - 1),
                        Point(rect.left + 6, rect.top),
                        Point(rect.right, rect.bottom - 1));

    view->set_high_color(darkenmax);
    view->stroke_line(Point(rect.right, rect.bottom + 1),
                      Point(rect.left, rect.bottom + 1));
    view->stroke_line(Point(rect.right, rect.bottom),
                      Point(rect.left + 6, rect.top));

    view->set_high_color(darken2);
    view->stroke_line(Point(rect.right - 1, rect.bottom),
                      Point(rect.left, rect.bottom));
    view->stroke_line(Point(rect.left, rect.bottom),
                      Point(rect.left + 5, rect.top + 1));

    view->set_high_color(base);
    view->stroke_line(Point(rect.right - 2, rect.bottom - 1),
                      Point(rect.left + 3, rect.bottom - 1));
    view->stroke_line(Point(rect.right - 3, rect.bottom - 2),
                      Point(rect.left + 6, rect.top + 1));
  } else {
    view->set_high_color(lighten1);
    view->fill_triangle(Point(rect.left + 1, rect.top),
                        Point(rect.left + 7, rect.top + 6),
                        Point(rect.left + 1, rect.bottom));

    view->set_high_color(darkenmax);
    view->stroke_line(Point(rect.left, rect.top + 1),
                      Point(rect.left, rect.bottom));
    view->stroke_line(Point(rect.left + 1, rect.bottom),
                      Point(rect.left + 7, rect.top + 6));

    view->set_high_color(darken2);
    view->stroke_line(Point(rect.left, rect.top),
                      Point(rect.left, rect.bottom - 1));
    view->stroke_line(Point(rect.left + 1, rect.top),
                      Point(rect.left + 6, rect.top + 5));

    view->set_high_color(base);
    view->stroke_line(Point(rect.left + 1, rect.top + 2),
                      Point(rect.left + 1, rect.bottom - 1));
    view->stroke_line(Point(rect.left + 2, rect.bottom - 2),
                      Point(rect.left + 6, rect.top + 6));
  }
}

void BeControlLook::draw_slider_hash_marks(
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

  const HashMarkLines lines{.start_pos = start_pos,
                            .factor = factor,
                            .count = hash_mark_count,
                            .dark_color = dark_color,
                            .light_color = light_color};

  if (location == HashMarkLocation::top_or_left ||
      location == HashMarkLocation::both) {
    draw_top_or_left_hash_marks(view, rect, lines, orientation);
  }

  if ((location == HashMarkLocation::bottom_or_right ||
       location == HashMarkLocation::both)) {
    draw_bottom_or_right_hash_marks(view, rect, lines, orientation);
  }
}

void BeControlLook::draw_tab_frame(CompatView* view, Rect& rect,
                                   const Rect& /* updateRect*/,
                                   const RgbColor& base,
                                   look::ControlStateFlags /* flags*/,
                                   look::BorderFlags /* borders*/,
                                   BorderStyle /* borderStyle*/,
                                   look::Border side) {
  view->set_high_color(base);
  view->fill_rect(rect);

  const RgbColor lightenmax = tint_color(base, look::lighten_max_tint);

  view->begin_line_array(1);

  switch (side) {
    case look::Border::left:
      view->add_line(Point(rect.right, rect.top),
                     Point(rect.right, rect.bottom), lightenmax);
      break;

    case look::Border::right:
      view->add_line(Point(rect.left, rect.top), Point(rect.left, rect.bottom),
                     lightenmax);
      break;

    default:
    case look::Border::top:
      view->add_line(Point(rect.left, rect.bottom),
                     Point(rect.right, rect.bottom), lightenmax);
      break;

    case look::Border::bottom:
      view->add_line(Point(rect.left, rect.top), Point(rect.right, rect.top),
                     lightenmax);
      break;
  }

  view->end_line_array();
}

void BeControlLook::draw_active_tab(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    look::ControlStateFlags /* flags*/, look::BorderFlags /* borders*/,
    look::Border side, std::int32_t /*unused*/, std::int32_t /*unused*/,
    std::int32_t /*unused*/, std::int32_t /*unused*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->push_state();

  // clip draw rect to rect plus 2px
  view->clip_to_rect(rect.inset_by_copy(-2, -2));

  // set colors and draw

  const RgbColor lightenmax = tint_color(base, look::lighten_max_tint);
  const RgbColor darken4 = tint_color(base, look::darken4_tint);
  const RgbColor darkenmax = tint_color(base, look::darken_max_tint);

  view->set_high_color(darkenmax);
  view->set_low_color(base);

  view->begin_line_array(12);

  switch (side) {
    case look::Border::left:
      // before going left
      view->add_line(Point(rect.right - 1, rect.top - 1),
                     Point(rect.right - 1, rect.top - 1), lightenmax);
      view->add_line(Point(rect.right - 2, rect.top),
                     Point(rect.right - 3, rect.top), lightenmax);

      // going left
      view->add_line(Point(rect.right - 4, rect.top + 1),
                     Point(rect.left + 5, rect.top + 1), lightenmax);

      // before going down
      view->add_line(Point(rect.left + 2, rect.top + 2),
                     Point(rect.left + 4, rect.top + 2), lightenmax);
      view->add_line(Point(rect.left + 1, rect.top + 3),
                     Point(rect.left + 1, rect.top + 4), lightenmax);

      // going down
      view->add_line(Point(rect.left, rect.top + 5),
                     Point(rect.left, rect.bottom - 5), lightenmax);

      // after going down
      view->add_line(Point(rect.left + 1, rect.bottom - 4),
                     Point(rect.left + 1, rect.bottom - 3), lightenmax);
      view->add_line(Point(rect.left + 2, rect.bottom - 2),
                     Point(rect.left + 3, rect.bottom - 2), darken4);

      // going right
      view->add_line(Point(rect.left + 4, rect.bottom - 1),
                     Point(rect.right - 4, rect.bottom - 1), darken4);

      // after going right
      view->add_line(Point(rect.right - 3, rect.bottom),
                     Point(rect.right - 2, rect.bottom), darken4);
      view->add_line(Point(rect.right - 1, rect.bottom + 1),
                     Point(rect.right - 1, rect.bottom + 1), darken4);
      view->add_line(Point(rect.right, rect.bottom + 2),
                     Point(rect.right, rect.bottom + 2), darken4);
      break;

    case look::Border::right:
      // before going right
      view->add_line(Point(rect.left - 1, rect.top - 1),
                     Point(rect.left - 1, rect.top - 1), lightenmax);
      view->add_line(Point(rect.left - 2, rect.top),
                     Point(rect.left - 3, rect.top), lightenmax);

      // going right
      view->add_line(Point(rect.left - 4, rect.top + 1),
                     Point(rect.right + 5, rect.top + 1), lightenmax);

      // before going down
      view->add_line(Point(rect.right + 2, rect.top + 2),
                     Point(rect.right + 4, rect.top + 2), lightenmax);
      view->add_line(Point(rect.right + 1, rect.top + 3),
                     Point(rect.right + 1, rect.top + 4), lightenmax);

      // going down
      view->add_line(Point(rect.right, rect.top + 5),
                     Point(rect.right, rect.bottom - 5), lightenmax);

      // after going down
      view->add_line(Point(rect.right + 1, rect.bottom - 4),
                     Point(rect.right + 1, rect.bottom - 3), lightenmax);
      view->add_line(Point(rect.right + 2, rect.bottom - 2),
                     Point(rect.right + 3, rect.bottom - 2), darken4);

      // going left
      view->add_line(Point(rect.right + 4, rect.bottom - 1),
                     Point(rect.left - 4, rect.bottom - 1), darken4);

      // after going left
      view->add_line(Point(rect.left - 3, rect.bottom),
                     Point(rect.left - 2, rect.bottom), darken4);
      view->add_line(Point(rect.left - 1, rect.bottom + 1),
                     Point(rect.left - 1, rect.bottom + 1), darken4);
      view->add_line(Point(rect.left, rect.bottom + 2),
                     Point(rect.left, rect.bottom + 2), darken4);
      break;

    default:
    case look::Border::top:
      // before going up
      view->add_line(Point(rect.left - 1, rect.bottom - 1),
                     Point(rect.left - 1, rect.bottom - 1), lightenmax);
      view->add_line(Point(rect.left, rect.bottom - 2),
                     Point(rect.left, rect.bottom - 3), lightenmax);

      // going up
      view->add_line(Point(rect.left + 1, rect.bottom - 4),
                     Point(rect.left + 1, rect.top + 5), lightenmax);

      // before going right
      view->add_line(Point(rect.left + 2, rect.top + 4),
                     Point(rect.left + 2, rect.top + 2), lightenmax);
      view->add_line(Point(rect.left + 3, rect.top + 1),
                     Point(rect.left + 4, rect.top + 1), lightenmax);

      // going right
      view->add_line(Point(rect.left + 5, rect.top),
                     Point(rect.right - 5, rect.top), lightenmax);

      // after going right
      view->add_line(Point(rect.right - 4, rect.top + 1),
                     Point(rect.right - 3, rect.top + 1), lightenmax);
      view->add_line(Point(rect.right - 2, rect.top + 2),
                     Point(rect.right - 2, rect.top + 3), darken4);

      // going down
      view->add_line(Point(rect.right - 1, rect.top + 4),
                     Point(rect.right - 1, rect.bottom - 4), darken4);

      // after going down
      view->add_line(Point(rect.right, rect.bottom - 3),
                     Point(rect.right, rect.bottom - 2), darken4);
      view->add_line(Point(rect.right + 1, rect.bottom - 1),
                     Point(rect.right + 1, rect.bottom - 1), darken4);
      view->add_line(Point(rect.right + 2, rect.bottom),
                     Point(rect.right + 2, rect.bottom), darken4);
      break;

    case look::Border::bottom:
      // before going down
      view->add_line(Point(rect.left - 1, rect.top - 1),
                     Point(rect.left - 1, rect.top - 1), lightenmax);
      view->add_line(Point(rect.left, rect.top - 2),
                     Point(rect.left, rect.top - 3), lightenmax);

      // going down
      view->add_line(Point(rect.left + 1, rect.top - 4),
                     Point(rect.left + 1, rect.bottom + 5), lightenmax);

      // before going right
      view->add_line(Point(rect.left + 2, rect.bottom + 4),
                     Point(rect.left + 2, rect.bottom + 2), lightenmax);
      view->add_line(Point(rect.left + 3, rect.bottom + 1),
                     Point(rect.left + 4, rect.bottom + 1), lightenmax);

      // going right
      view->add_line(Point(rect.left + 5, rect.bottom),
                     Point(rect.right - 5, rect.bottom), lightenmax);

      // after going right
      view->add_line(Point(rect.right - 4, rect.bottom + 1),
                     Point(rect.right - 3, rect.bottom + 1), lightenmax);
      view->add_line(Point(rect.right - 2, rect.bottom + 2),
                     Point(rect.right - 2, rect.bottom + 3), darken4);

      // going up
      view->add_line(Point(rect.right - 1, rect.bottom + 4),
                     Point(rect.right - 1, rect.top - 4), darken4);

      // after going up
      view->add_line(Point(rect.right, rect.top - 3),
                     Point(rect.right, rect.top - 2), darken4);
      view->add_line(Point(rect.right + 1, rect.top - 1),
                     Point(rect.right + 1, rect.top - 1), darken4);
      view->add_line(Point(rect.right + 2, rect.top),
                     Point(rect.right + 2, rect.top), darken4);
      break;
  }
  view->end_line_array();

  // undraw white line
  view->begin_line_array(1);
  switch (side) {
    case look::Border::left:
      view->add_line(Point(rect.right, rect.top - 1),
                     Point(rect.right, rect.bottom + 1), base);
      break;

    case look::Border::right:
      view->add_line(Point(rect.left, rect.top - 1),
                     Point(rect.left, rect.bottom + 1), base);
      break;

    default:
    case look::Border::top:
      view->add_line(Point(rect.left - 1, rect.bottom),
                     Point(rect.right + 1, rect.bottom), base);
      break;

    case look::Border::bottom:
      view->add_line(Point(rect.left - 1, rect.top),
                     Point(rect.right + 1, rect.top), base);
      break;
  }
  view->end_line_array();

  // inset rect for view contents
  rect.inset_by(2, 2);

  view->pop_state();
}

void BeControlLook::draw_inactive_tab(
    CompatView* view, Rect& rect, const Rect& update_rect, const RgbColor& base,
    look::ControlStateFlags /* flags*/, look::BorderFlags /* borders*/,
    look::Border side, std::int32_t index, std::int32_t selected,
    std::int32_t first, std::int32_t /* last*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  const bool is_first = index == first;
  const bool is_full = index != selected - 1;

  view->push_state();

  // clip draw rect to rect plus 2px
  view->clip_to_rect(rect.inset_by_copy(-2, -2));

  // set colors and draw

  const RgbColor lightenmax = tint_color(base, look::lighten_max_tint);
  const RgbColor darken4 = tint_color(base, look::darken4_tint);
  const RgbColor darkenmax = tint_color(base, look::darken_max_tint);

  view->set_high_color(darkenmax);
  view->set_low_color(base);

  view->begin_line_array(12);

  switch (side) {
    case look::Border::left:
      // only draw if first tab is unselected
      if (is_first) {
        // before going left
        view->add_line(Point(rect.right - 1, rect.top - 1),
                       Point(rect.right - 1, rect.top - 1), lightenmax);
        view->add_line(Point(rect.right - 2, rect.top),
                       Point(rect.right - 3, rect.top), lightenmax);
      }

      // going left
      view->add_line(Point(rect.right - 4, rect.top + 1),
                     Point(rect.left + 5, rect.top + 1), lightenmax);

      // before going down
      view->add_line(Point(rect.left + 2, rect.top + 2),
                     Point(rect.left + 4, rect.top + 2), lightenmax);
      view->add_line(Point(rect.left + 1, rect.top + 3),
                     Point(rect.left + 1, rect.top + 4), lightenmax);

      // going down
      view->add_line(Point(rect.left, rect.top + 5),
                     Point(rect.left, rect.bottom - 5), lightenmax);

      // after going down
      view->add_line(Point(rect.left + 1, rect.bottom - 4),
                     Point(rect.left + 1, rect.bottom - 3), lightenmax);
      view->add_line(Point(rect.left + 2, rect.bottom - 2),
                     Point(rect.left + 3, rect.bottom - 2), darken4);

      // going right
      view->add_line(Point(rect.left + 4, rect.bottom - 1),
                     Point(rect.right - 4, rect.bottom - 1), darken4);

      // only draw if not before selected tab
      if (is_full) {
        // after going right
        view->add_line(Point(rect.right - 3, rect.bottom),
                       Point(rect.right - 2, rect.bottom), darken4);
        view->add_line(Point(rect.right - 1, rect.bottom + 1),
                       Point(rect.right - 1, rect.bottom + 1), darken4);
      }
      break;

    case look::Border::right:
      // only draw if first tab is unselected
      if (is_first) {
        // before going right
        view->add_line(Point(rect.left - 1, rect.top - 1),
                       Point(rect.left - 1, rect.top - 1), lightenmax);
        view->add_line(Point(rect.left - 2, rect.top),
                       Point(rect.left - 3, rect.top), lightenmax);
      }

      // going right
      view->add_line(Point(rect.left - 4, rect.top + 1),
                     Point(rect.right + 5, rect.top + 1), lightenmax);

      // before going down
      view->add_line(Point(rect.right + 2, rect.top + 2),
                     Point(rect.right + 4, rect.top + 2), lightenmax);
      view->add_line(Point(rect.right + 1, rect.top + 3),
                     Point(rect.right + 1, rect.top + 4), lightenmax);

      // going down
      view->add_line(Point(rect.right, rect.top + 5),
                     Point(rect.right, rect.bottom - 5), lightenmax);

      // after going down
      view->add_line(Point(rect.right + 1, rect.bottom - 4),
                     Point(rect.right + 1, rect.bottom - 3), lightenmax);
      view->add_line(Point(rect.right + 2, rect.bottom - 2),
                     Point(rect.right + 3, rect.bottom - 2), darken4);

      // going left
      view->add_line(Point(rect.right + 4, rect.bottom - 1),
                     Point(rect.left - 4, rect.bottom - 1), darken4);

      // only draw if not before selected tab
      if (is_full) {
        // after going left
        view->add_line(Point(rect.left - 3, rect.bottom),
                       Point(rect.left - 2, rect.bottom), darken4);
        view->add_line(Point(rect.left - 1, rect.bottom + 1),
                       Point(rect.left - 1, rect.bottom + 1), darken4);
      }
      break;

    default:
    case look::Border::top:
      // only draw if first tab is unselected
      if (is_first) {
        // before going up
        view->add_line(Point(rect.left - 1, rect.bottom - 1),
                       Point(rect.left - 1, rect.bottom - 1), lightenmax);
        view->add_line(Point(rect.left, rect.bottom - 2),
                       Point(rect.left, rect.bottom - 3), lightenmax);
        ;
      }

      // going up
      view->add_line(Point(rect.left + 1, rect.bottom - 4),
                     Point(rect.left + 1, rect.top + 5), lightenmax);

      // before going right
      view->add_line(Point(rect.left + 2, rect.top + 4),
                     Point(rect.left + 2, rect.top + 2), lightenmax);
      view->add_line(Point(rect.left + 3, rect.top + 1),
                     Point(rect.left + 4, rect.top + 1), lightenmax);

      // going right
      view->add_line(Point(rect.left + 5, rect.top),
                     Point(rect.right - 5, rect.top), lightenmax);

      // after going right
      view->add_line(Point(rect.right - 4, rect.top + 1),
                     Point(rect.right - 3, rect.top + 1), lightenmax);
      view->add_line(Point(rect.right - 2, rect.top + 2),
                     Point(rect.right - 2, rect.top + 3), darken4);

      // going down
      view->add_line(Point(rect.right - 1, rect.top + 4),
                     Point(rect.right - 1, rect.bottom - 4), darken4);

      // only draw if not before selected tab
      if (is_full) {
        // after going down
        view->add_line(Point(rect.right, rect.bottom - 3),
                       Point(rect.right, rect.bottom - 2), darken4);
        view->add_line(Point(rect.right + 1, rect.bottom - 1),
                       Point(rect.right + 1, rect.bottom - 1), darken4);
      }
      break;

    case look::Border::bottom:
      // only draw if first tab is unselected
      if (is_first) {
        // before going down
        view->add_line(Point(rect.left - 1, rect.top - 1),
                       Point(rect.left - 1, rect.top - 1), lightenmax);
        view->add_line(Point(rect.left, rect.top - 2),
                       Point(rect.left, rect.top - 3), lightenmax);
      }

      // before going down
      view->add_line(Point(rect.left + 1, rect.top - 4),
                     Point(rect.left + 1, rect.bottom + 5), lightenmax);

      // before going right
      view->add_line(Point(rect.left + 2, rect.bottom + 4),
                     Point(rect.left + 2, rect.bottom + 2), lightenmax);
      view->add_line(Point(rect.left + 3, rect.bottom + 1),
                     Point(rect.left + 4, rect.bottom + 1), lightenmax);

      // going right
      view->add_line(Point(rect.left + 5, rect.bottom),
                     Point(rect.right - 5, rect.bottom), lightenmax);

      // after going right
      view->add_line(Point(rect.right - 4, rect.bottom + 1),
                     Point(rect.right - 3, rect.bottom + 1), lightenmax);
      view->add_line(Point(rect.right - 2, rect.bottom + 2),
                     Point(rect.right - 2, rect.bottom + 3), darken4);

      // going up
      view->add_line(Point(rect.right - 1, rect.bottom + 4),
                     Point(rect.right - 1, rect.top - 4), darken4);

      // only draw if not before selected tab
      if (is_full) {
        // after going up
        view->add_line(Point(rect.right, rect.top - 3),
                       Point(rect.right, rect.top - 2), darken4);
        view->add_line(Point(rect.right + 1, rect.top - 1),
                       Point(rect.right + 1, rect.top - 1), darken4);
      }
      break;
  }

  view->end_line_array();

  // inset rect for view contents
  rect.inset_by(2, 2);

  view->pop_state();
}

void BeControlLook::draw_splitter(CompatView* view, Rect& rect,
                                  const Rect& update_rect, const RgbColor& base,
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
      rect.left = std::floor(
          static_cast<float>(((rect.left + rect.right) / 2.0) - 0.5));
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
      rect.top = std::floor(
          static_cast<float>(((rect.top + rect.bottom) / 2.0) - 0.5));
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

void BeControlLook::draw_border(CompatView* view, Rect& rect,
                                const Rect& update_rect, const RgbColor& base,
                                BorderStyle border_style,
                                look::ControlStateFlags /* flags*/,
                                look::BorderFlags borders) {
  if (border_style == BorderStyle::none) {
    return;
  }

  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->push_state();

  view->clip_to_rect(rect);

  RgbColor light_color{};
  RgbColor shadow_color{};
  if (base.is_light()) {
    light_color = tint_color(base, look::darken2_tint);
    shadow_color = tint_color(base, look::lighten2_tint);
  } else {
    light_color = tint_color(base, look::lighten_max_tint);
    shadow_color = tint_color(base, look::darken3_tint);
  }

  view->begin_line_array(8);

  // NOLINTNEXTLINE(bugprone-branch-clone): identical branches as in Haiku
  if (border_style == BorderStyle::fancy) {
    add_border_lines(view, rect, shadow_color, borders);
    add_border_lines(view, rect, light_color, borders);
  } else if (border_style == BorderStyle::plain) {
    add_border_lines(view, rect, shadow_color, borders);
    add_border_lines(view, rect, light_color, borders);
  }

  view->end_line_array();

  view->pop_state();
}

void BeControlLook::draw_raised_border(CompatView* view, Rect& rect,
                                       const Rect& update_rect,
                                       const RgbColor& base,
                                       look::ControlStateFlags flags,
                                       look::BorderFlags borders) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->push_state();

  view->clip_to_rect(rect);

  RgbColor light_color{};
  RgbColor shadow_color{};

  if (flags.has(look::ControlState::disabled)) {
    light_color = base;
    shadow_color = base;
  } else {
    light_color = tint_color(base, 0.85F);
    shadow_color = tint_color(base, 1.07F);
  }

  view->begin_line_array(8);

  if (borders.has(look::Border::left)) {
    view->add_line(rect.left_bottom(), rect.left_top(), light_color);
    rect.left++;
  }
  if (borders.has(look::Border::top)) {
    view->add_line(rect.left_top(), rect.right_top(), light_color);
    rect.top++;
  }
  if (borders.has(look::Border::right)) {
    view->add_line(rect.right_top(), rect.right_bottom(), light_color);
    rect.right--;
  }
  if (borders.has(look::Border::bottom)) {
    view->add_line(rect.right_bottom(), rect.left_bottom(), light_color);
    rect.bottom--;
  }

  if (borders.has(look::Border::left)) {
    view->add_line(rect.left_bottom(), rect.left_top(), shadow_color);
    rect.left++;
  }
  if (borders.has(look::Border::top)) {
    view->add_line(rect.left_top(), rect.right_top(), shadow_color);
    rect.top++;
  }
  if (borders.has(look::Border::right)) {
    view->add_line(rect.right_top(), rect.right_bottom(), shadow_color);
    rect.right--;
  }
  if (borders.has(look::Border::bottom)) {
    view->add_line(rect.right_bottom(), rect.left_bottom(), shadow_color);
    rect.bottom--;
  }

  view->end_line_array();

  view->pop_state();
}

void BeControlLook::draw_text_control_border(CompatView* view, Rect& rect,
                                             const Rect& update_rect,
                                             const RgbColor& base,
                                             look::ControlStateFlags flags,
                                             look::BorderFlags /* borders*/) {
  if (!should_draw(view, rect, update_rect)) {
    return;
  }

  view->push_state();

  view->clip_to_rect(rect);

  const bool is_enabled = !flags.has(look::ControlState::disabled);
  const bool is_focused = flags.has(look::ControlState::focused);

  RgbColor dark{};
  RgbColor light{};

  // outer bevel

  dark =
      tint_color(base, (is_enabled ? look::darken1_tint : look::darken2_tint));
  light = tint_color(
      base, (is_enabled ? look::lighten_max_tint : look::lighten2_tint));

  draw_frame(view, rect, dark, dark, light, light);

  // inner bevel

  if (is_enabled && is_focused) {
    view->set_high_color(view->ui_color(look::ColorRole::keyboard_navigation));
    view->stroke_rect(rect);
    rect.inset_by(1, 1);
  } else {
    dark = tint_color(base,
                      (is_enabled ? look::darken4_tint : look::lighten2_tint));
    light = base;

    draw_frame(view, rect, dark, dark, light, light);
  }

  view->pop_state();
}

void BeControlLook::draw_group_frame(CompatView* view, Rect& rect,
                                     const Rect& update_rect,
                                     const RgbColor& base,
                                     look::BorderFlags borders) {
  draw_border(view, rect, update_rect, base, BorderStyle::fancy, {}, borders);
}

void BeControlLook::draw_label(CompatView* view, const char* label, Rect rect,
                               const Rect& update_rect, const RgbColor& base,
                               look::ControlStateFlags flags,
                               const RgbColor* text_color) {
  draw_label(view, label, nullptr, rect, update_rect, base, flags,
             default_label_alignment(), text_color);
}

void BeControlLook::draw_label(CompatView* view, const char* label, Rect rect,
                               const Rect& update_rect, const RgbColor& base,
                               look::ControlStateFlags flags,
                               const layout::Alignment& alignment,
                               const RgbColor* text_color) {
  draw_label(view, label, nullptr, rect, update_rect, base, flags, alignment,
             text_color);
}

void BeControlLook::draw_label(CompatView* view, const char* label,
                               const RgbColor& base,
                               look::ControlStateFlags flags,
                               const Point& where, const RgbColor* text_color) {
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
    glow_color = view->ui_color(look::ColorRole::control_text);
  } else {
    glow_color = view->ui_color(look::ColorRole::panel_text);
  }

  color = glow_color;

  low = base;

  view->push_state();

  if (is_desktop) {
    // enforce proper use of desktop label colors
    if (low.brightness() <=
        view->ui_color(look::ColorRole::desktop).brightness()) {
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

  const bool is_button = flags.has(look::ControlState::flat) ||
                         flags.has(look::ControlState::hover) ||
                         flags.has(look::ControlState::default_button);
  if (is_button && !flags.has(look::ControlState::disabled) &&
      flags.has(look::ControlState::activated)) {
    // only for enabled and activated buttons
    color.red = 255 - color.red;
    color.green = 255 - color.green;
    color.blue = 255 - color.blue;
  }

  view->set_low_color(color);
  view->set_high_color(color);
  view->set_drawing_mode(DrawingMode::over);
  view->draw_string(label, where);
  view->pop_state();
}

void BeControlLook::draw_label(CompatView* view, const char* label,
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

  if (label == nullptr && icon != nullptr) {
    // icon only
    const Rect aligned_rect = LayoutUtils::align_in_frame(
        rect.offset_by_copy(-2, -2), icon->bounds().size(), alignment);
    view->set_drawing_mode(DrawingMode::over);
    view->draw_bitmap(icon, aligned_rect.left_top());
    view->set_drawing_mode(DrawingMode::copy);
    return;
  }

  view->push_state();

  // label, possibly with icon
  float available_width = rect.width() + 1;
  float width = 0;
  float text_offset = 0;
  float height = 0;

  if (icon != nullptr && label != nullptr) {
    // move text over to fit icon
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
      truncated_label, text::TruncationMode::middle, available_width));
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

    view->set_drawing_mode(DrawingMode::over);
    view->draw_bitmap(icon, location);
    view->set_drawing_mode(DrawingMode::copy);
  }

  Point location(aligned_rect.left + text_offset,
                 aligned_rect.top + std::ceil(font_height.ascent));
  if (text_height < height) {
    location.y += std::ceil((height - text_height) / 2);
  }

  if (flags.has(look::ControlState::focused)) {
    // draw underline under label
    const float x = location.x;
    const float y = location.y + std::ceil(font_height.descent);
    view->set_high_color(view->ui_color(look::ColorRole::keyboard_navigation));
    view->stroke_line(
        Point(x, y),
        Point(x + view->string_width(truncated_label.c_string()), y));
  }

  draw_label(view, truncated_label.c_string(), base, flags, location,
             text_color);

  view->pop_state();
}

void BeControlLook::get_frame_insets(look::FrameType frame_type,
                                     look::ControlStateFlags flags, float& left,
                                     float& top, float& right, float& bottom) {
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

  left = inset;
  top = inset;
  right = inset;
  bottom = inset;
}

void BeControlLook::get_background_insets(look::BackgroundType background_type,
                                          look::ControlStateFlags /* flags*/,
                                          float& left, float& top, float& right,
                                          float& bottom) {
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
      right = 1 + button_pop_up_indicator_width;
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

void BeControlLook::draw_frame(CompatView* view, Rect& rect,
                               const RgbColor& left, const RgbColor& top,
                               const RgbColor& right, const RgbColor& bottom,
                               look::BorderFlags borders) {
  view->begin_line_array(4);

  // draw in reverse so that bottom and right corners cover top and left

  if (borders.has(look::Border::bottom)) {
    view->add_line(Point(rect.left, rect.bottom),
                   Point(rect.right, rect.bottom), bottom);
    rect.bottom--;
  }
  if (borders.has(look::Border::right)) {
    view->add_line(Point(rect.right, rect.top), Point(rect.right, rect.bottom),
                   right);
    rect.right--;
  }
  if (borders.has(look::Border::top)) {
    view->add_line(Point(rect.left, rect.top), Point(rect.right, rect.top),
                   top);
    rect.top++;
  }
  if (borders.has(look::Border::left)) {
    view->add_line(Point(rect.left, rect.bottom), Point(rect.left, rect.top),
                   left);
    rect.left++;
  }

  view->end_line_array();
}

}  // namespace ngui::compat
