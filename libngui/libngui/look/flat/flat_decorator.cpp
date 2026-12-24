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
// SPDX-FileContributor: Nahuel Tello <nhtello@unarix.com.ar>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/add-ons/decorators/FlatDecorator/FlatDecorator.cpp
// (commit b1d497bb69)

#include <libngui/look/flat/private/flat_decorator.hpp>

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

namespace ngui::look::details {

namespace {

constexpr float border_resize_length = 22.0F;

}  // namespace

FlatDecorator::FlatDecorator(const text::TextSystem& text) : Decorator(text) {}

Decorator::ComponentColors FlatDecorator::component_colors(
    Component component) const {
  // FlatDecorator::GetComponentColors() without the highlights of stack and
  // tile and of resizing.
  // The lines of the frame from outside in: 0 the outer edge, 1 to 3 the
  // frame itself, 4 the inner edge, 5 the edge at the menu; 6 for the
  // sides, their top where the tab joins the frame.
  const gfx::Color& frame = frame_color();
  const gfx::Color& tab = tab_color();
  switch (component) {
    case Component::tab: {
      ComponentColors colors = tab_colors();
      colors[color_tab_frame_light] = tab;
      colors[color_tab_frame_dark] = tint_color(tab, 1.2F);
      return colors;
    }

    case Component::close_button:
    case Component::zoom_button:
      return button_colors();

    case Component::top_border:
      return {tint_color(tab, 1.2F),  tab, tab, tab, tint_color(frame, 1.1F),
              tint_color(frame, 1.1F)};

    case Component::resize_corner:
      return {tint_color(frame, 1.25F),
              frame,
              frame,
              is_focus() ? tab : frame,
              tint_color(frame, 1.1F),
              tint_color(frame, 1.1F)};

    case Component::left_border:
    case Component::right_border:
      return {tint_color(frame, 1.25F),
              frame,
              frame,
              frame,
              tint_color(frame, 1.05F),
              is_focus() ? tint_color(frame, 1.1F) : frame,
              tint_color(tab, 1.2F)};

    case Component::bottom_border:
      break;
  }
  return {
      tint_color(frame, 1.25F), frame, frame, frame, tint_color(frame, 1.1F),
      tint_color(frame, 1.1F)};
}

void FlatDecorator::draw_titled_border(gfx::Canvas& canvas,
                                       const gfx::Rect& border) const {
  const float right = border.x1 - 1;
  for (const Component side : {Component::left_border, Component::bottom_border,
                               Component::right_border}) {
    const ComponentColors colors = component_colors(side);
    for (int i = 0; i < 5; i++) {
      draw_border_line(canvas, side, border, i,
                       colors.at(static_cast<std::size_t>(i)));
    }
    if (side != Component::bottom_border) {
      // redraw line to be part of tab title
      const float x = side == Component::left_border ? border.x0 : right;
      stroke_line(canvas, {x, border.y0}, {x, border.y0 + 4}, colors[6]);
    }
  }

  // the top between the outer lines of the sides
  const ComponentColors colors = component_colors(Component::top_border);
  for (int i = 0; i < 5; i++) {
    const auto step = static_cast<float>(i);
    const gfx::Color color =
        i < 4 ? tint_color(colors.at(static_cast<std::size_t>(i)),
                           (step * 0.01F) + 1)
              : tint_color(colors[3], 1.1F);
    stroke_line(canvas, {border.x0 + 1, border.y0 + step},
                {right - 1, border.y0 + step}, color);
  }
}

void FlatDecorator::draw_floating_border(gfx::Canvas& canvas,
                                         const gfx::Rect& border) const {
  for (const Component side : borders) {
    const ComponentColors colors = component_colors(side);
    for (int i = 0; i < 3; i++) {
      const int from_inside = i == 0 ? 5 : (2 - i) * 2;
      const int index = side == Component::left_border ? i * 2 : from_inside;
      draw_border_line(canvas, side, border, i,
                       side == Component::top_border
                           ? tint_color(colors[1], 0.95F)
                           : colors.at(static_cast<std::size_t>(index)));
    }
    if (side == Component::top_border) {
      // gray along the bottom of the tab (overwrites "white" from frame)
      draw_tab_bottom(canvas, 1, colors[2]);
    }
  }
}

void FlatDecorator::draw_resize_knob(gfx::Canvas& canvas) const {
  const ComponentColors colors = component_colors(Component::resize_corner);
  // the knob's first and last pixel
  const gfx::Point last{resize_rect_.x1 - 4, resize_rect_.y1 - 4};
  const gfx::Point first{last.x - 15, last.y - 15};

  fill_gradient(canvas, {first.x, first.y, last.x + 1, last.y + 1}, first, last,
                std::to_array<gfx::GradientStop>(
                    {{.offset = 0, .color = tint_color(colors[1], 1.05F)},
                     {.offset = 1, .color = colors[1]}}));

  stroke_line(canvas, first, {first.x, last.y - 1}, colors[4]);
  stroke_line(canvas, first, {last.x - 1, first.y}, colors[4]);
  if (is_focus()) {
    draw_knob_dots(canvas, last, tint_color(colors[1], 1.5F),
                   tint_color(colors[1], 0.75F));
  }
}

void FlatDecorator::draw_resize_corner_lines(gfx::Canvas& canvas) const {
  const ComponentColors colors = component_colors(Component::resize_corner);
  draw_corner_cuts(canvas, border_resize_length, tint_color(colors[1], 1.2F));

  // the grip in the tab's color, along the right and the bottom border
  const float right = border_rect_.x1 - 1;
  const float bottom = border_rect_.y1 - 1;
  for (int i = 1; i < 4; i++) {
    const auto step = static_cast<float>(i);
    stroke_line(canvas,
                {right_border_.x0 + step, bottom - border_resize_length + 1},
                {right_border_.x0 + step, bottom - 1},
                tint_color(colors[3], (step * 0.06F) + 1));
  }
  for (int i = 1; i < 4; i++) {
    const auto step = static_cast<float>(i);
    stroke_line(canvas, {right - border_resize_length + 1, bottom - step},
                {right - step, bottom - step},
                tint_color(colors[3], ((4 - step) * 0.06F) + 1));
  }
}

void FlatDecorator::draw_tab_background(gfx::Canvas& canvas) const {
  const ComponentColors colors = component_colors(Component::tab);
  const gfx::Color& face = colors[color_tab];
  // the same with and without the focus
  draw_tab_lines(canvas, {.outer_left_top = colors[color_tab_frame_dark],
                          .outer_right = colors[color_tab_frame_dark],
                          .inner_left = face,
                          .inner_top = tint_color(face, 0.9F),
                          .inner_right = face});

  const gfx::Rect& tab = tab_.tab_rect;
  const auto stops = std::to_array<gfx::GradientStop>(
      {{.offset = 0, .color = tint_color(face, is_focus() ? 0.6F : 0.9F)},
       {.offset = is_focus() ? gfx::haiku_gradient_offset(200)
                             : gfx::haiku_gradient_offset(150),
        .color = face}});
  fill_gradient(canvas, tab_interior(), tab.left_top(), {tab.x0, tab.y1 - 1},
                stops);
}

void FlatDecorator::draw_close(gfx::Canvas& canvas,
                               const gfx::Rect& rect) const {
  // _GetBitmapForButton() of COMPONENT_CLOSE_BUTTON, drawn in place
  draw_blended_rect(canvas, rect,
                    !is_focus() || is_pressed(Region::close_button));
}

void FlatDecorator::draw_zoom(gfx::Canvas& canvas,
                              const gfx::Rect& rect) const {
  // _GetBitmapForButton() of COMPONENT_ZOOM_BUTTON, drawn in place on a
  // transparent background: a box at the right bottom, over it one at the
  // left top
  const bool down = !is_focus() || is_pressed(Region::zoom_button);

  float inset = std::floor(rect.width() / 4.0F);
  draw_blended_rect(canvas,
                    {rect.x0 + inset, rect.y0 + inset, rect.x1, rect.y1}, down);

  inset = std::floor(rect.width() / 2.1F);
  draw_blended_rect(canvas,
                    {rect.x0, rect.y0, rect.x1 - inset, rect.y1 - inset}, down);
}

void FlatDecorator::draw_blended_rect(gfx::Canvas& canvas,
                                      const gfx::Rect& rect, bool down) const {
  const gfx::Color& face = tab_color();

  // fill, from the bottom up
  const gfx::Rect interior = rect.inset_by_copy(1, 1);
  fill_gradient(
      canvas, interior, {interior.x0, interior.y1 - 1}, interior.left_top(),
      std::to_array<gfx::GradientStop>(
          {{.offset = 0, .color = down ? face : tint_color(face, 0.95F)},
           {.offset = gfx::haiku_gradient_offset(250),
            .color = tint_color(face, down ? 0.9F : 0.5F)}}));

  // outline
  stroke_rect(canvas, rect, tint_color(face, 1.25F));
}

}  // namespace ngui::look::details
