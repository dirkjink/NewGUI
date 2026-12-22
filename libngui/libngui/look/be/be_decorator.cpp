/*
 * Copyright 2001-2014 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/add-ons/decorators/BeDecorator/BeDecorator.cpp
 * (commit b1d497bb69)
 *
 * Authors (of Haiku's BeDecorator):
 *      Stephan Aßmus, superstippi@gmx.de
 *      DarkWyrm, bpmagic@columbus.rr.com
 *      John Scipione, jscipione@gmail.com
 *      Clemens Zeidler, haiku@clemens-zeidler.de
 */

#include <libngui/look/be/private/be_decorator.hpp>

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/font.hpp>
#include <libngui/compat/private/gradient.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/point.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/decorator.hpp>
#include <libngui/look/private/drawing_engine.hpp>
#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ngui::look::details {

using compat::CompatView;
using compat::GradientLinear;
using compat::Point;
using compat::Rect;
using compat::RgbColor;
using decor::fill_rect;
using decor::stroke_line;
using decor::stroke_point;
using decor::stroke_rect;

namespace {

constexpr float border_resize_length = 22.0F;

constexpr unsigned char f = 0xff;  // way to write 0xff shorter

constexpr auto inner_shadow_bits = std::to_array<unsigned char>(
    {f, f, f, f, f, f, f, f, f, 0, f, f, f, f, f, f, 0, f, 0, f,
     f, f, f, f, f, 0, f, 0, f, 0, f, f, f, f, 0, f, 0, 0, 0, 0,
     f, f, f, 0, f, 0, 0, 0, 0, 0, f, f, 0, f, 0, 0, 0, 0, 0, 0,
     f, 0, f, 0, 0, 0, 0, 0, 0, 0, f, f, 0, 0, 0, 0, 0, 0, 0, 0,
     f, 0, f, 0, 0, 0, 0, 0, 0, 0, 0, f, 0, 0, 0, 0, 0, 0, 0, 0});

constexpr auto outer_shadow_bits = std::to_array<unsigned char>(
    {f, f, f, f, f, f, f, f, f, f, f, f, f, f, f, f, f, f, f, f,
     f, f, f, f, f, f, f, f, f, f, f, f, f, f, f, f, f, f, f, f,
     f, f, f, f, f, f, f, f, f, 0, f, f, f, f, f, f, f, 0, 0, 0,
     f, f, f, f, f, f, 0, f, 0, 0, f, f, f, f, f, 0, f, 0, 0, 0,
     f, f, f, f, f, 0, 0, 0, 0, 0, f, f, f, f, 0, 0, 0, 0, 0, 0});

constexpr auto big_inner_shadow_bits = std::to_array<unsigned char>(
    {f, f, f, f, f, f, f, f, f, f, f, f, f, 0, f, f, f, f, f, 0, 0, f, f, f, f,
     0, f, 0, f, f, f, 0, f, 0, 0, f, f, 0, f, 0, 0, 0, f, 0, 0, 0, 0, 0, 0});

constexpr auto big_outer_shadow_bits = std::to_array<unsigned char>(
    {f, f, f, f, f, f, f, f, f, f, f, f, f, 0, f, f, f, f, f, f, 0, f, f, f, f,
     f, f, 0, f, f, f, f, f, f, 0, f, f, f, f, f, f, 0, f, 0, 0, 0, 0, 0, 0});

constexpr auto small_inner_shadow_bits =
    std::to_array<unsigned char>({f, f, f, 0, 0, f, f, 0, f, 0, f, 0, f,
                                  0, 0, 0, f, 0, 0, 0, 0, 0, 0, 0, 0});

constexpr auto small_outer_shadow_bits =
    std::to_array<unsigned char>({f, f, f, f, f, f, f, f, f, f, f, f, f,
                                  f, f, f, f, f, f, 0, f, f, 0, 0, 0});

constexpr auto glint_bits =
    std::to_array<unsigned char>({0, f, 0, f, 0, f, 0, f, f});

// What _GetBitmapForButton() puts into a bitmap of \a side × \a side pixels
// and draws at \a left, \a top: the pixels of \a outer that are 0 in
// \a shadow_color, then those of \a inner (if not empty) that are 0 in
// \a face_color; the others are the background, which lies there already.
// \a rotated reads the bits backwards (turned by 180°).
void draw_bits(CompatView& view, std::span<const unsigned char> outer,
               std::span<const unsigned char> inner, std::size_t side,
               bool rotated, float left, float top, RgbColor shadow_color,
               RgbColor face_color) {
  const std::size_t size = side * side;
  for (std::size_t i = 0; i < size; i++) {
    const std::size_t at = rotated ? size - 1 - i : i;
    const Point point(
        left + static_cast<float>(at % side),
        top + static_cast<float>(
                  at / side));  // NOLINT(bugprone-integer-division): the row
    if (outer[i] == 0) {
      stroke_point(view, point, shadow_color);
    } else if (!inner.empty() && inner[i] == 0) {
      stroke_point(view, point, face_color);
    }
  }
}

}  // namespace

BeDecorator::BeDecorator(const text::TextSystem& text) : Decorator(text) {}

void BeDecorator::get_component_colors(Component component,
                                       ComponentColors& colors,
                                       const Tab* tab) const {
  // BeDecorator::GetComponentColors() without the highlights of stack and
  // tile and of resizing
  switch (component) {
    case Component::tab:
      if (tab != nullptr && tab->button_focus) {
        colors[color_tab_frame_light] =
            compat::tint_color(focus_frame_color_, look::darken2_tint);
        colors[color_tab_frame_dark] =
            compat::tint_color(focus_frame_color_, look::darken3_tint);
        colors[color_tab] = focus_tab_color_;
        colors[color_tab_light] = focus_tab_color_light_;
        colors[color_tab_bevel] = focus_tab_color_bevel_;
        colors[color_tab_shadow] = focus_tab_color_shadow_;
        colors[color_tab_text] = focus_text_color_;
      } else {
        colors[color_tab_frame_light] =
            compat::tint_color(non_focus_frame_color_, look::darken2_tint);
        colors[color_tab_frame_dark] =
            compat::tint_color(non_focus_frame_color_, look::darken3_tint);
        colors[color_tab] = non_focus_tab_color_;
        colors[color_tab_light] = non_focus_tab_color_light_;
        colors[color_tab_bevel] = non_focus_tab_color_bevel_;
        colors[color_tab_shadow] = non_focus_tab_color_shadow_;
        colors[color_tab_text] = non_focus_text_color_;
      }
      break;

    case Component::close_button:
    case Component::zoom_button:
      if (tab != nullptr && tab->button_focus) {
        colors[color_button] = focus_tab_color_;
        colors[color_button_light] = focus_tab_color_light_;
      } else {
        colors[color_button] = non_focus_tab_color_;
        colors[color_button_light] = non_focus_tab_color_light_;
      }
      break;

    case Component::left_border:
    case Component::right_border:
    case Component::top_border:
    case Component::bottom_border:
    case Component::resize_corner:
    default: {
      const RgbColor base = tab != nullptr && tab->button_focus
                                ? focus_frame_color_
                                : non_focus_frame_color_;
      const auto shade = [&base](int delta) {
        const auto channel = [delta](std::uint8_t value) {
          return static_cast<std::uint8_t>(std::clamp(value + delta, 0, 255));
        };
        return RgbColor{.red = channel(base.red),
                        .green = channel(base.green),
                        .blue = channel(base.blue),
                        .alpha = 255};
      };
      colors[0] = shade(-72);
      colors[1] = shade(64);
      colors[2] = shade(-8);
      colors[3] = shade(-88);
      colors[4] = shade(-72);
      colors[5] = shade(-128);
      break;
    }
  }
}

void BeDecorator::draw_frame(CompatView& view, Rect invalid) {
  if (top_tab_->look == Look::no_border) {
    return;
  }

  if (border_width_ <= 0) {
    return;
  }

  // Draw the border frame
  const Rect r = Rect(top_border_.left_top(), bottom_border_.right_bottom());
  switch (top_tab_->look) {
    case Look::titled:
    case Look::document:
    case Look::modal: {
      draw_titled_border(view, invalid, r);
      break;
    }

    case Look::floating: {
      draw_floating_border(view, invalid, r);
      break;
    }

    case Look::bordered: {
      // all four borders as one frame in the left border's color
      ComponentColors colors;
      get_component_colors(Component::left_border, colors, top_tab_);

      stroke_rect(view, r, colors[5]);
      break;
    }

    case Look::no_border:
      // don't draw a border frame
      break;
  }

  // Draw the resize knob if we're supposed to: a document window's in
  // the content's corner
  if (resizable_ && top_tab_->look == Look::document &&
      invalid.intersects(resize_rect_)) {
    draw_resize_knob(view);
  }
  if (resizable_ &&
      (top_tab_->look == Look::titled || top_tab_->look == Look::floating ||
       top_tab_->look == Look::modal)) {
    draw_resize_corner_lines(view, invalid);
  }
}

// Draws the border frame of a titled, document or modal window.
void BeDecorator::draw_titled_border(CompatView& view, Rect invalid,
                                     Rect r) const {
  // top
  if (invalid.intersects(top_border_)) {
    ComponentColors colors;
    get_component_colors(Component::top_border, colors, top_tab_);

    for (int i = 0; i < 5; i++) {
      const auto step = static_cast<float>(i);
      stroke_line(view, Point(r.left + step, r.top + step),
                  Point(r.right - step, r.top + step),
                  colors.at(static_cast<std::size_t>(i)));
    }
    if (title_bar_rect_.is_valid()) {
      // gray along the bottom of the tab
      // (overwrites "white" from frame)
      stroke_line(view,
                  Point(title_bar_rect_.left + 2, title_bar_rect_.bottom + 1),
                  Point(title_bar_rect_.right - 2, title_bar_rect_.bottom + 1),
                  colors[2]);
    }
  }
  // left
  if (invalid.intersects(
          left_border_.inset_by_copy(0, -static_cast<float>(border_width_)))) {
    ComponentColors colors;
    get_component_colors(Component::left_border, colors, top_tab_);

    for (int i = 0; i < 5; i++) {
      const auto step = static_cast<float>(i);
      stroke_line(view, Point(r.left + step, r.top + step),
                  Point(r.left + step, r.bottom - step),
                  colors.at(static_cast<std::size_t>(i)));
    }
  }
  // bottom
  if (invalid.intersects(bottom_border_)) {
    ComponentColors colors;
    get_component_colors(Component::bottom_border, colors, top_tab_);

    for (int i = 0; i < 5; i++) {
      const auto step = static_cast<float>(i);
      stroke_line(
          view, Point(r.left + step, r.bottom - step),
          Point(r.right - step, r.bottom - step),
          colors.at(static_cast<std::size_t>((4 - i) == 4 ? 5 : (4 - i))));
    }
  }
  // right
  if (invalid.intersects(
          right_border_.inset_by_copy(0, -static_cast<float>(border_width_)))) {
    ComponentColors colors;
    get_component_colors(Component::right_border, colors, top_tab_);

    for (int i = 0; i < 5; i++) {
      const auto step = static_cast<float>(i);
      stroke_line(
          view, Point(r.right - step, r.top + step),
          Point(r.right - step, r.bottom - step),
          colors.at(static_cast<std::size_t>((4 - i) == 4 ? 5 : (4 - i))));
    }
  }
}

// Draws the border frame of a floating window.
void BeDecorator::draw_floating_border(CompatView& view, Rect invalid,
                                       Rect r) const {
  // top
  if (invalid.intersects(top_border_)) {
    ComponentColors colors;
    get_component_colors(Component::top_border, colors, top_tab_);

    for (int i = 0; i < 3; i++) {
      const auto step = static_cast<float>(i);
      stroke_line(view, Point(r.left + step, r.top + step),
                  Point(r.right - step, r.top + step),
                  colors.at(static_cast<std::size_t>(i) * 2));
    }
    if (title_bar_rect_.is_valid()) {
      // gray along the bottom of the tab
      // (overwrites "white" from frame)
      stroke_line(view,
                  Point(title_bar_rect_.left + 2, title_bar_rect_.bottom + 1),
                  Point(title_bar_rect_.right - 2, title_bar_rect_.bottom + 1),
                  colors[2]);
    }
  }
  // left
  if (invalid.intersects(
          left_border_.inset_by_copy(0, -static_cast<float>(border_width_)))) {
    ComponentColors colors;
    get_component_colors(Component::left_border, colors, top_tab_);

    for (int i = 0; i < 3; i++) {
      const auto step = static_cast<float>(i);
      stroke_line(view, Point(r.left + step, r.top + step),
                  Point(r.left + step, r.bottom - step),
                  colors.at(static_cast<std::size_t>(i) * 2));
    }
  }
  // bottom
  if (invalid.intersects(bottom_border_)) {
    ComponentColors colors;
    get_component_colors(Component::bottom_border, colors, top_tab_);

    for (int i = 0; i < 3; i++) {
      const auto step = static_cast<float>(i);
      stroke_line(
          view, Point(r.left + step, r.bottom - step),
          Point(r.right - step, r.bottom - step),
          colors.at(static_cast<std::size_t>((2 - i) == 2 ? 5 : (2 - i) * 2)));
    }
  }
  // right
  if (invalid.intersects(
          right_border_.inset_by_copy(0, -static_cast<float>(border_width_)))) {
    ComponentColors colors;
    get_component_colors(Component::right_border, colors, top_tab_);

    for (int i = 0; i < 3; i++) {
      const auto step = static_cast<float>(i);
      stroke_line(
          view, Point(r.right - step, r.top + step),
          Point(r.right - step, r.bottom - step),
          colors.at(static_cast<std::size_t>((2 - i) == 2 ? 5 : (2 - i) * 2)));
    }
  }
}

// Draws the resize knob of a document window in the content's corner.
void BeDecorator::draw_resize_knob(CompatView& view) const {
  ComponentColors colors;
  get_component_colors(Component::resize_corner, colors, top_tab_);
  const float x = resize_rect_.right - 3;
  const float y = resize_rect_.bottom - 3;
  const Rect background(x - 13, y - 13, x, y);

  GradientLinear gradient;
  gradient.set_start(background.left_top());
  gradient.set_end(background.right_bottom());
  gradient.add_color(colors[1], 0);
  gradient.add_color(colors[2], 255);
  fill_rect(view, background, gradient);

  stroke_line(view, Point(x - 15, y - 15), Point(x - 15, y - 2), colors[0]);
  stroke_line(view, Point(x - 14, y - 14), Point(x - 14, y - 1), colors[1]);
  stroke_line(view, Point(x - 15, y - 15), Point(x - 2, y - 15), colors[0]);
  stroke_line(view, Point(x - 14, y - 14), Point(x - 1, y - 14), colors[1]);
  if (has_focus(top_tab_)) {
    const compat::RgbColor white = {
        .red = 255, .green = 255, .blue = 255, .alpha = 255};
    for (int i = 1; i <= 4; i++) {
      for (int j = 1; j <= i; j++) {
        const auto fj = static_cast<float>(j);
        const auto fi = static_cast<float>(5 - i);
        stroke_point(view, Point(x - (3 * fj) + 1, y - (3 * fi) + 1),
                     colors[0]);
        stroke_point(view, Point(x - (3 * fj) + 2, y - (3 * fi) + 2), white);
      }
    }
  }
}

// Draws the two resize lines in the bottom right corner of the border.
void BeDecorator::draw_resize_corner_lines(CompatView& view,
                                           Rect invalid) const {
  ComponentColors colors;
  get_component_colors(Component::resize_corner, colors, top_tab_);

  if (invalid.intersects(Rect(right_border_.right - border_resize_length,
                              bottom_border_.bottom - border_resize_length,
                              right_border_.right - 1,
                              bottom_border_.bottom - 1))) {
    stroke_line(
        view,
        Point(right_border_.left, bottom_border_.bottom - border_resize_length),
        Point(right_border_.right - 1,
              bottom_border_.bottom - border_resize_length),
        colors[0]);
    stroke_line(
        view,
        Point(right_border_.right - border_resize_length, bottom_border_.top),
        Point(right_border_.right - border_resize_length,
              bottom_border_.bottom - 1),
        colors[0]);
  }
}

void BeDecorator::draw_tab(CompatView& view, Tab* tab, Rect invalid) {
  const Rect& tab_rect = tab->tab_rect;
  // If a window has a tab, this will draw it and any buttons which are
  // in it.
  if (!tab_rect.is_valid() || !invalid.intersects(tab_rect)) {
    return;
  }

  ComponentColors colors;
  get_component_colors(Component::tab, colors, tab);

  // outer frame
  stroke_line(view, tab_rect.left_top(), tab_rect.left_bottom(),
              colors[color_tab_frame_light]);
  stroke_line(view, tab_rect.left_top(), tab_rect.right_top(),
              colors[color_tab_frame_light]);
  stroke_line(view, tab_rect.right_top(), tab_rect.right_bottom(),
              colors[color_tab_frame_dark]);

  const float tab_bottom = tab_rect.bottom;

  // bevel
  stroke_line(view, Point(tab_rect.left + 1, tab_rect.top + 1),
              Point(tab_rect.left + 1, tab_bottom), colors[color_tab_bevel]);
  stroke_line(view, Point(tab_rect.left + 1, tab_rect.top + 1),
              Point(tab_rect.right - 1, tab_rect.top + 1),
              colors[color_tab_bevel]);

  stroke_line(view, Point(tab_rect.right - 1, tab_rect.top + 2),
              Point(tab_rect.right - 1, tab_bottom), colors[color_tab_shadow]);

  // fill
  fill_rect(view,
            Rect(tab_rect.left + 2, tab_rect.top + 2, tab_rect.right - 2,
                 tab_rect.bottom),
            colors[color_tab]);

  draw_title(view, tab, tab_rect);

  draw_buttons(view, tab, invalid);
}

void BeDecorator::draw_title(CompatView& view, Tab* tab, Rect /* r*/) {
  const Rect& tab_rect = tab->tab_rect;
  const Rect& close_rect = tab->close_rect;

  ComponentColors colors;
  get_component_colors(Component::tab, colors, tab);

  view.set_drawing_mode(compat::DrawingMode::over);
  view.set_high_color(colors[color_tab_text]);
  view.set_low_color(colors[color_tab]);
  view.set_font(&font_);

  // figure out position of text
  compat::FontHeight font_height{};
  font_height = font_.height();

  Point title_pos;
  title_pos.x = close_rect.is_valid() ? close_rect.right + tab->text_offset
                                      : tab_rect.left + tab->text_offset;
  title_pos.y = std::floor((((tab_rect.top + 2.0F) + tab_rect.bottom +
                             font_height.ascent + font_height.descent) /
                            2.0F) -
                           font_height.descent + 0.5F);

  view.draw_string(tab->truncated_title.c_str(), title_pos);

  view.set_drawing_mode(compat::DrawingMode::copy);
}

void BeDecorator::draw_close(CompatView& view, Tab* tab, Rect frame) {
  // _GetBitmapForButton() of COMPONENT_CLOSE_BUTTON, drawn in place: a
  // bitmap of rect.IntegerWidth() × rect.IntegerHeight() pixels
  const auto width = static_cast<float>(frame.integer_width());
  const auto height = static_cast<float>(frame.integer_height());
  if (width < 1 || height < 1) {
    return;
  }

  ComponentColors colors;
  get_component_colors(Component::close_button, colors, tab);

  const RgbColor button_color(colors[color_button]);
  const bool is_grayscale = button_color.red == button_color.green &&
                            button_color.green == button_color.blue;
  const auto plus = [](std::uint8_t value, int delta) {
    return static_cast<std::uint8_t>(std::clamp(value + delta, 0, 255));
  };

  RgbColor button_color_light1(button_color);
  button_color_light1.red = plus(button_color.red, 35);
  button_color_light1.green = plus(button_color.green, 35);
  button_color_light1.blue = plus(button_color.blue, is_grayscale ? 35 : 0);
  // grayscale color stays grayscale

  RgbColor button_color_light2(button_color);
  button_color_light2.red = plus(button_color.red, 52);
  button_color_light2.green = plus(button_color.green, 52);
  button_color_light2.blue = plus(button_color.blue, 26);

  RgbColor button_color_shadow1(button_color);
  button_color_shadow1.red = plus(button_color.red, -21);
  button_color_shadow1.green = plus(button_color.green, -21);
  button_color_shadow1.blue = plus(button_color.blue, -21);

  // BeOS R5 shadow2: active: 183, 131, 0 inactive: 160, 160, 160
  RgbColor button_color_shadow2(button_color);
  button_color_shadow2.red = plus(button_color.red, -72);
  button_color_shadow2.green = plus(button_color.green, -72);
  button_color_shadow2.blue = plus(button_color.blue, -72);

  Rect rect(frame.left, frame.top, frame.left + width - 1,
            frame.top + height - 1);

  // fill the background
  fill_rect(view, rect, button_color);

  // draw outer bevel
  draw_bevel_rect(view, rect, tab->close_pressed, button_color_light2,
                  button_color_shadow2);

  // inset by bevel
  rect.inset_by(2, 2);

  // fill bg
  fill_rect(view, rect, button_color_light1);

  if (tab->close_pressed) {
    // Draw glint in bottom right, then combined inner and outer
    // shadow in top left, the bitmaps turned by 180°.
    draw_bits(view, glint_bits, {}, 3, true, rect.right - 2, rect.bottom - 2,
              button_color_light2, button_color_light2);
    draw_bits(view, outer_shadow_bits, inner_shadow_bits, 10, true, rect.left,
              rect.top, button_color_shadow1, button_color);
  } else {
    // draw glint, then draw combined outer and inner shadows
    draw_bits(view, glint_bits, {}, 3, false, rect.left, rect.top,
              button_color_light2, button_color_light2);
    draw_bits(view, outer_shadow_bits, inner_shadow_bits, 10, false,
              rect.right - 9, rect.bottom - 9, button_color_shadow1,
              button_color);
  }
}

void BeDecorator::draw_zoom(CompatView& view, Tab* tab, Rect frame) {
  if (frame.integer_width() < 1) {
    return;
  }

  // _GetBitmapForButton() of COMPONENT_ZOOM_BUTTON, drawn in place
  const auto width = static_cast<float>(frame.integer_width());
  const auto height = static_cast<float>(frame.integer_height());
  if (height < 1) {
    return;
  }

  ComponentColors colors;
  get_component_colors(Component::zoom_button, colors, tab);

  const RgbColor button_color(colors[color_button]);
  const bool is_grayscale = button_color.red == button_color.green &&
                            button_color.green == button_color.blue;
  const auto plus = [](std::uint8_t value, int delta) {
    return static_cast<std::uint8_t>(std::clamp(value + delta, 0, 255));
  };

  RgbColor button_color_light1(button_color);
  button_color_light1.red = plus(button_color.red, 35);
  button_color_light1.green = plus(button_color.green, 35);
  button_color_light1.blue = plus(button_color.blue, is_grayscale ? 35 : 0);

  RgbColor button_color_light2(button_color);
  button_color_light2.red = plus(button_color.red, 52);
  button_color_light2.green = plus(button_color.green, 52);
  button_color_light2.blue = plus(button_color.blue, 26);

  RgbColor button_color_shadow1(button_color);
  button_color_shadow1.red = plus(button_color.red, -21);
  button_color_shadow1.green = plus(button_color.green, -21);
  button_color_shadow1.blue = plus(button_color.blue, -21);

  // BeOS R5 shadow2: active: 210, 158, 0 inactive: 187, 187, 187
  RgbColor button_color_shadow2(button_color);
  button_color_shadow2.red = plus(button_color.red, -45);
  button_color_shadow2.green = plus(button_color.green, -45);
  button_color_shadow2.blue = plus(button_color.blue, -45);

  const Rect rect(frame.left, frame.top, frame.left + width - 1,
                  frame.top + height - 1);

  // fill the background
  fill_rect(view, rect, button_color);

  // big rect
  Rect big_rect(rect);
  big_rect.left += std::floor(width * 3.0F / 14.0F);
  big_rect.top += std::floor(height * 3.0F / 14.0F);

  // small rect
  Rect small_rect(rect);
  small_rect.right -= std::floor(width * 5.0F / 14.0F);
  small_rect.bottom -= std::floor(height * 5.0F / 14.0F);

  // draw big rect bevel
  draw_bevel_rect(view, big_rect, tab->zoom_pressed, button_color_light2,
                  button_color_shadow2);

  // inset past bevel
  big_rect.inset_by(2, 2);

  // fill big rect bg
  fill_rect(view, big_rect, button_color_light1);

  // some elements are covered by the small rect
  // so only draw the parts that get shown
  if (tab->zoom_pressed) {
    // draw glint, turned by 180°
    draw_bits(view, glint_bits, {}, 3, true, big_rect.right - 2,
              big_rect.bottom - 2, button_color_light2, button_color_light2);
  } else {
    // draw combined inner and outer shadow
    draw_bits(view, big_outer_shadow_bits, big_inner_shadow_bits, 7, false,
              big_rect.right - 6, big_rect.bottom - 6, button_color_shadow1,
              button_color);
  }

  // draw small rect bevel
  draw_bevel_rect(view, small_rect, tab->zoom_pressed, button_color_light2,
                  button_color_shadow2);

  if (!tab->zoom_pressed) {
    // undraw bottom left and top right corners
    stroke_point(view, small_rect.left_bottom(), button_color);
    stroke_point(view, small_rect.right_top(), button_color);
  }

  // inset past bevel
  small_rect.inset_by(2, 2);

  // fill small rect bg
  fill_rect(view, small_rect, button_color_light1);

  // draw small bitmap
  if (tab->zoom_pressed) {
    // draw combined inner and outer shadow, turned by 180°
    draw_bits(view, small_outer_shadow_bits, small_inner_shadow_bits, 5, true,
              small_rect.left, small_rect.top, button_color_shadow1,
              button_color);
  } else {
    // draw combined inner and outer shadow
    draw_bits(view, small_outer_shadow_bits, small_inner_shadow_bits, 5, false,
              small_rect.right - 4, small_rect.bottom - 4, button_color_shadow1,
              button_color);
  }

  // draw glint last (single pixel)
  stroke_point(
      view,
      tab->zoom_pressed ? small_rect.right_bottom() : small_rect.left_top(),
      button_color_light2);
}

void BeDecorator::get_button_size_and_offset(const Rect& tab_rect,
                                             float* offset, float* size,
                                             float* inset) const {
  const float tab_size = tab_rect.height();

  *offset = 5.0F;
  *inset = 0.0F;

  *size = std::max(0.0F, tab_size - 7.0F);
}

void BeDecorator::draw_bevel_rect(CompatView& view, const Rect rect, bool down,
                                  RgbColor light, RgbColor shadow) {
  if (down) {
    const Rect inner(rect.inset_by_copy(1.0F, 1.0F));

    stroke_line(view, rect.left_bottom(), rect.left_top(), shadow);
    stroke_line(view, rect.left_top(), rect.right_top(), shadow);
    stroke_line(view, inner.left_bottom(), inner.left_top(), shadow);
    stroke_line(view, inner.left_top(), inner.right_top(), shadow);

    stroke_line(view, rect.right_top(), rect.right_bottom(), light);
    stroke_line(view, rect.right_bottom(), rect.left_bottom(), light);
    stroke_line(view, inner.right_top(), inner.right_bottom(), light);
    stroke_line(view, inner.right_bottom(), inner.left_bottom(), light);
  } else {
    Rect r1(rect);
    r1.left += 1.0F;
    r1.top += 1.0F;

    Rect r2(rect);
    r2.bottom -= 1.0F;
    r2.right -= 1.0F;

    stroke_rect(view, r2, shadow);
    // inner dark box
    stroke_rect(view, rect, shadow);
    // outer dark box
    stroke_rect(view, r1, light);
    // light box
  }
}

}  // namespace ngui::look::details
