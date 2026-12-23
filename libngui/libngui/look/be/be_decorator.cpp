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

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/look/private/decorator.hpp>
#include <libngui/look/private/pixel_drawing.hpp>
#include <libngui/text/text_system.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

namespace ngui::look::details {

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
// and draws at \a left_top: the pixels of \a outer that are 0 in
// \a shadow_color, then those of \a inner (if not empty) that are 0 in
// \a face_color; the others are the background, which lies there already.
// \a rotated reads the bits backwards (turned by 180°).
void draw_bits(gfx::Canvas& canvas, std::span<const unsigned char> outer,
               std::span<const unsigned char> inner, std::size_t side,
               bool rotated, gfx::Point left_top,
               const gfx::Color& shadow_color, const gfx::Color& face_color) {
  const std::size_t size = side * side;
  for (std::size_t i = 0; i < size; i++) {
    const std::size_t at = rotated ? size - 1 - i : i;
    const std::size_t row = at / side;
    const gfx::Point point{left_top.x + static_cast<float>(at % side),
                           left_top.y + static_cast<float>(row)};
    if (outer[i] == 0) {
      fill_pixel(canvas, point, shadow_color);
    } else if (!inner.empty() && inner[i] == 0) {
      fill_pixel(canvas, point, face_color);
    }
  }
}

// \a color with \a red, \a green and \a blue added to its 8-bit components.
gfx::Color shifted(const gfx::Color& color, int red, int green, int blue) {
  const auto component = [](float value, int delta) {
    return static_cast<std::uint8_t>(
        std::clamp(to_byte(value) + delta, 0, 255));
  };
  return gfx::Color::from_rgba8(component(color.r, red),
                                component(color.g, green),
                                component(color.b, blue), to_byte(color.a));
}

// The colors of a button: its face, two lighter and two darker ones.
struct ButtonColors {
  gfx::Color face;
  gfx::Color light1;
  gfx::Color light2;
  gfx::Color shadow1;
  gfx::Color shadow2;
};

// The colors on the tab color \a face; \a shadow is the step to the darker
// shadow.
ButtonColors button_shades(const gfx::Color& face, int shadow) {
  // grayscale color stays grayscale
  const bool is_grayscale = face.r == face.g && face.g == face.b;
  return {.face = face,
          .light1 = shifted(face, 35, 35, is_grayscale ? 35 : 0),
          .light2 = shifted(face, 52, 52, 26),
          .shadow1 = shifted(face, -21, -21, -21),
          .shadow2 = shifted(face, shadow, shadow, shadow)};
}

// Where a square of \a side pixels lies in the right bottom corner of \a rect.
gfx::Point right_bottom_square(const gfx::Rect& rect, float side) {
  return {rect.x1 - side, rect.y1 - side};
}

}  // namespace

BeDecorator::BeDecorator(const text::TextSystem& text) : Decorator(text) {}

Decorator::ComponentColors BeDecorator::component_colors(
    Component component) const {
  // BeDecorator::GetComponentColors() without the highlights of stack and
  // tile and of resizing
  switch (component) {
    case Component::tab:
      return tab_colors();

    case Component::close_button:
    case Component::zoom_button:
      return button_colors();

    case Component::left_border:
    case Component::right_border:
    case Component::top_border:
    case Component::bottom_border:
    case Component::resize_corner:
      break;
  }
  gfx::Color base = frame_color();
  base.a = 1;
  const auto shade = [&base](int delta) {
    return shifted(base, delta, delta, delta);
  };
  return {shade(-72), shade(64),  shade(-8),
          shade(-88), shade(-72), shade(-128)};
}

void BeDecorator::draw_titled_border(gfx::Canvas& canvas,
                                     const gfx::Rect& border) const {
  for (const Component side : borders) {
    const ComponentColors colors = component_colors(side);
    const bool dark =
        side == Component::bottom_border || side == Component::right_border;
    for (int i = 0; i < 5; i++) {
      const int from_inside = i == 0 ? 5 : 4 - i;
      draw_border_line(
          canvas, side, border, i,
          colors.at(static_cast<std::size_t>(dark ? from_inside : i)));
    }
    if (side == Component::top_border) {
      // gray along the bottom of the tab (overwrites "white" from frame)
      draw_tab_bottom(canvas, 1, colors[2]);
    }
  }
}

void BeDecorator::draw_floating_border(gfx::Canvas& canvas,
                                       const gfx::Rect& border) const {
  for (const Component side : borders) {
    const ComponentColors colors = component_colors(side);
    const bool dark =
        side == Component::bottom_border || side == Component::right_border;
    for (int i = 0; i < 3; i++) {
      const int from_inside = i == 0 ? 5 : (2 - i) * 2;
      draw_border_line(
          canvas, side, border, i,
          colors.at(static_cast<std::size_t>(dark ? from_inside : i * 2)));
    }
    if (side == Component::top_border) {
      // gray along the bottom of the tab (overwrites "white" from frame)
      draw_tab_bottom(canvas, 1, colors[2]);
    }
  }
}

void BeDecorator::draw_resize_knob(gfx::Canvas& canvas) const {
  const ComponentColors colors = component_colors(Component::resize_corner);
  // the knob's last pixel
  const float x = resize_rect_.x1 - 4;
  const float y = resize_rect_.y1 - 4;

  fill_gradient(
      canvas, {x - 13, y - 13, x + 1, y + 1}, {x - 13, y - 13}, {x, y},
      std::to_array<gfx::GradientStop>({{.offset = 0, .color = colors[1]},
                                        {.offset = 1, .color = colors[2]}}));

  stroke_line(canvas, {x - 15, y - 15}, {x - 15, y - 2}, colors[0]);
  stroke_line(canvas, {x - 14, y - 14}, {x - 14, y - 1}, colors[1]);
  stroke_line(canvas, {x - 15, y - 15}, {x - 2, y - 15}, colors[0]);
  stroke_line(canvas, {x - 14, y - 14}, {x - 1, y - 14}, colors[1]);
  if (is_focus()) {
    draw_knob_dots(canvas, {x, y}, colors[0],
                   gfx::Color::from_rgba8(255, 255, 255));
  }
}

void BeDecorator::draw_resize_corner_lines(gfx::Canvas& canvas) const {
  draw_corner_cuts(canvas, border_resize_length,
                   component_colors(Component::resize_corner)[0]);
}

void BeDecorator::draw_tab_background(gfx::Canvas& canvas) const {
  const ComponentColors colors = component_colors(Component::tab);
  draw_tab_lines(canvas, {.outer_left_top = colors[color_tab_frame_light],
                          .outer_right = colors[color_tab_frame_dark],
                          .inner_left = colors[color_tab_bevel],
                          .inner_top = colors[color_tab_bevel],
                          .inner_right = colors[color_tab_shadow]});
  fill_rect(canvas, tab_interior(), colors[color_tab]);
}

void BeDecorator::draw_close(gfx::Canvas& canvas, const gfx::Rect& rect) const {
  // _GetBitmapForButton() of COMPONENT_CLOSE_BUTTON, drawn in place; BeOS R5's
  // darker shadow: active 183, 131, 0, inactive 160, 160, 160
  const ButtonColors colors = button_shades(tab_color(), -72);

  // fill the background
  fill_rect(canvas, rect, colors.face);

  // draw outer bevel
  draw_bevel_rect(canvas, rect, is_pressed(Region::close_button), colors.light2,
                  colors.shadow2);

  // fill bg, inset by bevel
  const gfx::Rect inner = rect.inset_by_copy(2, 2);
  fill_rect(canvas, inner, colors.light1);

  if (is_pressed(Region::close_button)) {
    // Draw glint in bottom right, then combined inner and outer
    // shadow in top left, the bitmaps turned by 180°.
    draw_bits(canvas, glint_bits, {}, 3, true, right_bottom_square(inner, 3),
              colors.light2, colors.light2);
    draw_bits(canvas, outer_shadow_bits, inner_shadow_bits, 10, true,
              inner.left_top(), colors.shadow1, colors.face);
  } else {
    // draw glint, then draw combined outer and inner shadows
    draw_bits(canvas, glint_bits, {}, 3, false, inner.left_top(), colors.light2,
              colors.light2);
    draw_bits(canvas, outer_shadow_bits, inner_shadow_bits, 10, false,
              right_bottom_square(inner, 10), colors.shadow1, colors.face);
  }
}

void BeDecorator::draw_zoom(gfx::Canvas& canvas, const gfx::Rect& rect) const {
  // _GetBitmapForButton() of COMPONENT_ZOOM_BUTTON, drawn in place; BeOS R5's
  // darker shadow: active 210, 158, 0, inactive 187, 187, 187
  const ButtonColors colors = button_shades(tab_color(), -45);
  const bool pressed = is_pressed(Region::zoom_button);

  // fill the background
  fill_rect(canvas, rect, colors.face);

  gfx::Rect big_rect = rect;
  big_rect.x0 += std::floor(rect.width() * 3.0F / 14.0F);
  big_rect.y0 += std::floor(rect.height() * 3.0F / 14.0F);

  gfx::Rect small_rect = rect;
  small_rect.x1 -= std::floor(rect.width() * 5.0F / 14.0F);
  small_rect.y1 -= std::floor(rect.height() * 5.0F / 14.0F);

  // draw big rect bevel, fill big rect bg
  draw_bevel_rect(canvas, big_rect, pressed, colors.light2, colors.shadow2);
  big_rect.inset_by(2, 2);
  fill_rect(canvas, big_rect, colors.light1);

  // some elements are covered by the small rect
  // so only draw the parts that get shown
  if (pressed) {
    // draw glint, turned by 180°
    draw_bits(canvas, glint_bits, {}, 3, true, right_bottom_square(big_rect, 3),
              colors.light2, colors.light2);
  } else {
    // draw combined inner and outer shadow
    draw_bits(canvas, big_outer_shadow_bits, big_inner_shadow_bits, 7, false,
              right_bottom_square(big_rect, 7), colors.shadow1, colors.face);
  }

  // draw small rect bevel
  draw_bevel_rect(canvas, small_rect, pressed, colors.light2, colors.shadow2);

  if (!pressed) {
    // undraw bottom left and top right corners
    fill_pixel(canvas, {small_rect.x0, small_rect.y1 - 1}, colors.face);
    fill_pixel(canvas, {small_rect.x1 - 1, small_rect.y0}, colors.face);
  }

  // fill small rect bg, inset past bevel
  small_rect.inset_by(2, 2);
  fill_rect(canvas, small_rect, colors.light1);

  // draw combined inner and outer shadow, turned by 180° when pressed, and the
  // glint last (single pixel)
  const gfx::Point right_bottom = right_bottom_square(small_rect, 1);
  draw_bits(
      canvas, small_outer_shadow_bits, small_inner_shadow_bits, 5, pressed,
      pressed ? small_rect.left_top() : right_bottom_square(small_rect, 5),
      colors.shadow1, colors.face);
  fill_pixel(canvas, pressed ? right_bottom : small_rect.left_top(),
             colors.light2);
}

void BeDecorator::get_button_size_and_offset(const gfx::Rect& tab_rect,
                                             float* offset, float* size,
                                             float* inset) const {
  *offset = 5.0F;
  *inset = 0.0F;

  *size = std::max(0.0F, tab_rect.height() - 8.0F);
}

void BeDecorator::draw_bevel_rect(gfx::Canvas& canvas, const gfx::Rect& rect,
                                  bool down, const gfx::Color& light,
                                  const gfx::Color& shadow) {
  if (down) {
    // two frames of lines, dark at the left and the top
    const auto draw_lines = [&canvas, &rect](float inset, bool left_top,
                                             const gfx::Color& color) {
      const float left = rect.x0 + inset;
      const float top = rect.y0 + inset;
      const float right = rect.x1 - 1 - inset;
      const float bottom = rect.y1 - 1 - inset;
      if (left_top) {
        stroke_line(canvas, {left, bottom}, {left, top}, color);
        stroke_line(canvas, {left, top}, {right, top}, color);
      } else {
        stroke_line(canvas, {right, top}, {right, bottom}, color);
        stroke_line(canvas, {right, bottom}, {left, bottom}, color);
      }
    };
    draw_lines(0, true, shadow);
    draw_lines(1, true, shadow);
    draw_lines(0, false, light);
    draw_lines(1, false, light);
  } else {
    // inner dark box, outer dark box, light box
    stroke_rect(canvas, {rect.x0, rect.y0, rect.x1 - 1, rect.y1 - 1}, shadow);
    stroke_rect(canvas, rect, shadow);
    stroke_rect(canvas, {rect.x0 + 1, rect.y0 + 1, rect.x1, rect.y1}, light);
  }
}

}  // namespace ngui::look::details
