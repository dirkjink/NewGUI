// SPDX-FileCopyrightText: 2001-2020 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
// SPDX-FileContributor: DarkWyrm <bpmagic@columbus.rr.com>
// SPDX-FileContributor: Ryan Leavengood <leavengood@gmail.com>
// SPDX-FileContributor: Philippe Saint-Pierre <stpere@gmail.com>
// SPDX-FileContributor: John Scipione <jscipione@gmail.com>
// SPDX-FileContributor: Ingo Weinhold <ingo_weinhold@gmx.de>
// SPDX-FileContributor: Clemens Zeidler <haiku@clemens-zeidler.de>
// SPDX-FileContributor: Joseph Groover <looncraz@looncraz.net>
// SPDX-FileContributor: Tri-Edge AI
// SPDX-FileContributor: Jacob Secunda <secundja@gmail.com>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/servers/app/decorator/DefaultDecorator.cpp (commit
// b1d497bb69)

#include <libngui/look/haiku/private/haiku_decorator.hpp>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/decorator.hpp>
#include <libngui/look/private/pixel_drawing.hpp>
#include <libngui/text/text_system.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace ngui::look::details {

namespace {

// COLORS_INDEX(): the color of the line \a i of a border \a border_width
// wide, out of \a nominal_limit.
int colors_index(int i, std::int32_t border_width, int nominal_limit) {
  return static_cast<int>(
      (static_cast<float>(i) / static_cast<float>(border_width)) *
      static_cast<float>(nominal_limit));
}

}  // namespace

HaikuDecorator::HaikuDecorator(const text::TextSystem& text)
    : Decorator(text) {}

Decorator::ComponentColors HaikuDecorator::component_colors(
    Component component) const {
  // DefaultDecorator::GetComponentColors() without the highlight of
  // resizing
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
  const gfx::Color& base = frame_color();
  return {tint_color(base, darken2_tint),
          tint_color(base, lighten2_tint),
          base,
          tint_color(base, (darken1_tint + no_tint) / 2),
          tint_color(base, darken2_tint),
          tint_color(base, darken3_tint)};
}

void HaikuDecorator::draw_titled_border(gfx::Canvas& canvas,
                                        const gfx::Rect& border) const {
  for (const Component side : borders) {
    const ComponentColors colors = component_colors(side);
    const bool dark =
        side == Component::bottom_border || side == Component::right_border;
    for (int i = 0; i < border_width_; i++) {
      const int index = colors_index(i, border_width_, 5);
      const int from_inside = index == 0 ? 5 : 4 - index;
      draw_border_line(
          canvas, side, border, i,
          colors.at(static_cast<std::size_t>(dark ? from_inside : index)));
    }
    if (side == Component::top_border) {
      draw_tab_bottom(canvas, tab_bottom_rows(), colors[2]);
    }
  }
}

void HaikuDecorator::draw_floating_border(gfx::Canvas& canvas,
                                          const gfx::Rect& border) const {
  for (const Component side : borders) {
    const ComponentColors colors = component_colors(side);
    const bool dark =
        side == Component::bottom_border || side == Component::right_border;
    for (int i = 0; i < border_width_; i++) {
      const int index = colors_index(i, border_width_, 3);
      const int from_inside = index == 0 ? 5 : (2 - index) * 2;
      draw_border_line(
          canvas, side, border, i,
          colors.at(static_cast<std::size_t>(dark ? from_inside : index * 2)));
    }
    if (side == Component::top_border) {
      draw_tab_bottom(canvas, tab_bottom_rows(), colors[2]);
    }
  }
}

int HaikuDecorator::tab_bottom_rows() const {
  return static_cast<int>(std::ceil(static_cast<float>(border_width_) / 5.0F));
}

void HaikuDecorator::draw_resize_knob(gfx::Canvas& canvas) const {
  const ComponentColors colors = component_colors(Component::resize_corner);
  // the knob's first and last pixel
  const gfx::Point first = resize_rect_.left_top();
  const gfx::Point last{resize_rect_.x1 - 4, resize_rect_.y1 - 4};

  fill_gradient(
      canvas, {first.x, first.y, last.x + 1, last.y + 1}, first, last,
      std::to_array<gfx::GradientStop>({{.offset = 0, .color = colors[1]},
                                        {.offset = 1, .color = colors[2]}}));

  const gfx::Point inner{first.x + 1, first.y + 1};
  stroke_line(canvas, first, {first.x, last.y - 2}, colors[0]);
  stroke_line(canvas, inner, {inner.x, last.y - 1}, colors[1]);
  stroke_line(canvas, first, {last.x - 2, first.y}, colors[0]);
  stroke_line(canvas, inner, {last.x - 1, inner.y}, colors[1]);
  if (is_focus()) {
    draw_knob_dots(canvas, last, colors[0],
                   gfx::Color::from_rgba8(255, 255, 255));
  }
}

void HaikuDecorator::draw_resize_corner_lines(gfx::Canvas& canvas) const {
  draw_corner_cuts(canvas, border_resize_length_,
                   component_colors(Component::resize_corner)[0]);
}

void HaikuDecorator::draw_tab_background(gfx::Canvas& canvas) const {
  const ComponentColors colors = component_colors(Component::tab);
  draw_tab_lines(canvas, {.outer_left_top = colors[color_tab_frame_light],
                          .outer_right = colors[color_tab_frame_dark],
                          .inner_left = colors[color_tab_bevel],
                          .inner_top = colors[color_tab_bevel],
                          .inner_right = colors[color_tab_shadow]});

  const gfx::Rect& tab = tab_.tab_rect;
  fill_gradient(canvas, tab_interior(), tab.left_top(), {tab.x0, tab.y1 - 1},
                std::to_array<gfx::GradientStop>(
                    {{.offset = 0, .color = colors[color_tab_light]},
                     {.offset = 1, .color = colors[color_tab]}}));
}

void HaikuDecorator::draw_close(gfx::Canvas& canvas,
                                const gfx::Rect& rect) const {
  // _GetBitmapForButton() of COMPONENT_CLOSE_BUTTON, drawn in place
  draw_blended_rect(canvas, rect, is_pressed(Region::close_button));
}

void HaikuDecorator::draw_zoom(gfx::Canvas& canvas,
                               const gfx::Rect& rect) const {
  // _GetBitmapForButton() of COMPONENT_ZOOM_BUTTON, drawn in place on a
  // transparent background: a box at the right bottom, over it one at the
  // left top
  float inset = std::floor(rect.width() / 4.0F);
  draw_blended_rect(canvas,
                    {rect.x0 + inset, rect.y0 + inset, rect.x1, rect.y1},
                    is_pressed(Region::zoom_button));

  inset = std::floor(rect.width() / 2.1F);
  draw_blended_rect(canvas,
                    {rect.x0, rect.y0, rect.x1 - inset, rect.y1 - inset},
                    is_pressed(Region::zoom_button));
}

void HaikuDecorator::draw_blended_rect(gfx::Canvas& canvas,
                                       const gfx::Rect& rect, bool down) const {
  const ComponentColors colors = button_colors();
  const gfx::Color& face = colors[color_button];
  const gfx::Color start =
      tint_color(face, down ? darken1_tint : lighten_max_tint);
  const gfx::Color& end = down ? colors[color_button_light] : face;

  // fill
  const gfx::Rect interior = rect.inset_by_copy(1, 1);
  fill_gradient(
      canvas, interior, interior.left_top(), {interior.x1 - 1, interior.y1 - 1},
      std::to_array<gfx::GradientStop>(
          {{.offset = 0, .color = start}, {.offset = 1, .color = end}}));

  // outline
  stroke_rect(canvas, rect, tint_color(face, darken2_tint));
}

}  // namespace ngui::look::details
