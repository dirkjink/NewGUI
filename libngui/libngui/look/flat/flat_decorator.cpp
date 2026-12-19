/*
 * Copyright 2001-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Authors (of Haiku's FlatDecorator):
 *      Stephan Aßmus, superstippi@gmx.de
 *      DarkWyrm, bpmagic@columbus.rr.com
 *      Ryan Leavengood, leavengood@gmail.com
 *      Philippe Saint-Pierre, stpere@gmail.com
 *      John Scipione, jscipione@gmail.com
 *      Ingo Weinhold, ingo_weinhold@gmx.de
 *      Clemens Zeidler, haiku@clemens-zeidler.de
 *      Joseph Groover <looncraz@looncraz.net>
 *      Nahuel Tello <nhtello@unarix.com.ar>
 */

#include <libngui/look/flat/private/flat_decorator.hpp>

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

#include <array>
#include <cmath>
#include <cstddef>

namespace ngui::look::details {

using compat::CompatView;
using compat::GradientLinear;
using compat::Point;
using compat::Rect;
using compat::RgbColor;
using compat::tint_color;
using decor::fill_rect;
using decor::stroke_line;
using decor::stroke_point;
using decor::stroke_rect;

namespace {

constexpr float border_resize_length = 22.0F;

}  // namespace

FlatDecorator::FlatDecorator(const text::TextSystem& text) : Decorator(text) {}

void FlatDecorator::get_component_colors(Component component,
                                         ComponentColors& colors,
                                         const Tab* tab) const {
  // FlatDecorator::GetComponentColors() without the highlights of stack and
  // tile and of resizing
  const bool focus = tab != nullptr && tab->button_focus;
  switch (component) {
    case Component::tab:
      if (focus) {
        colors[color_tab_frame_light] = tint_color(focus_tab_color_, 1.0F);
        colors[color_tab_frame_dark] = tint_color(focus_tab_color_, 1.2F);
        colors[color_tab] = focus_tab_color_;
        colors[color_tab_light] = focus_tab_color_light_;
        colors[color_tab_bevel] = focus_tab_color_bevel_;
        colors[color_tab_shadow] = focus_tab_color_shadow_;
        colors[color_tab_text] = focus_text_color_;
      } else {
        colors[color_tab_frame_light] = tint_color(non_focus_tab_color_, 1.0F);
        colors[color_tab_frame_dark] = tint_color(non_focus_tab_color_, 1.2F);
        colors[color_tab] = non_focus_tab_color_;
        colors[color_tab_light] = non_focus_tab_color_light_;
        colors[color_tab_bevel] = non_focus_tab_color_bevel_;
        colors[color_tab_shadow] = non_focus_tab_color_shadow_;
        colors[color_tab_text] = non_focus_text_color_;
      }
      break;

    case Component::close_button:
    case Component::zoom_button:
      if (focus) {
        colors[color_button] = focus_tab_color_;
        colors[color_button_light] = focus_tab_color_light_;
      } else {
        colors[color_button] = non_focus_tab_color_;
        colors[color_button_light] = non_focus_tab_color_light_;
      }
      break;

    case Component::top_border: {
      const RgbColor tab_color =
          focus ? focus_tab_color_ : non_focus_tab_color_;
      const RgbColor frame_color =
          focus ? focus_frame_color_ : non_focus_frame_color_;
      colors[0] = tint_color(tab_color, 1.2F);    // borde exterior
      colors[1] = tint_color(tab_color, 1.0F);    // borde top
      colors[2] = tint_color(tab_color, 1.0F);    // borde top
      colors[3] = tint_color(tab_color, 1.0F);    // borde top
      colors[4] = tint_color(frame_color, 1.1F);  // borde interior
      colors[5] = tint_color(frame_color, 1.1F);  // borde menu 1
      break;
    }
    case Component::resize_corner:
      if (focus) {
        colors[0] = tint_color(focus_frame_color_, 1.25F);  // borde exterior
        colors[1] = tint_color(focus_frame_color_, 1.0F);   // borde top
        colors[2] = tint_color(focus_frame_color_, 1.0F);   // borde top
        colors[3] = tint_color(focus_tab_color_, 1.0F);     // borde top
        colors[4] = tint_color(focus_frame_color_, 1.1F);   // borde interior
        colors[5] = tint_color(focus_frame_color_, 1.1F);   // borde menu 1
      } else {
        colors[0] =
            tint_color(non_focus_frame_color_, 1.25F);  // borde exterior
        colors[1] = tint_color(non_focus_frame_color_, look::no_tint);
        colors[2] = tint_color(non_focus_frame_color_, look::no_tint);
        colors[3] = tint_color(non_focus_frame_color_, look::no_tint);
        colors[4] = tint_color(non_focus_frame_color_, 1.1F);  // borde interior
        colors[5] = tint_color(non_focus_frame_color_, 1.1F);  // borde menu 1
      }
      break;
    case Component::left_border:
    case Component::right_border:
      if (focus) {
        colors[0] = tint_color(focus_frame_color_, 1.25F);  // borde exterior
        colors[1] = tint_color(focus_frame_color_, look::no_tint);
        colors[2] = tint_color(focus_frame_color_, look::no_tint);
        colors[3] = tint_color(focus_frame_color_, look::no_tint);
        colors[4] = tint_color(focus_frame_color_, 1.05F);  // borde interior
        colors[5] = tint_color(focus_frame_color_, 1.1F);   // borde menu 1
        colors[6] =
            tint_color(focus_tab_color_, 1.2F);  // border tab to be part
      } else {
        colors[0] =
            tint_color(non_focus_frame_color_, 1.25F);  // borde exterior
        colors[1] = tint_color(non_focus_frame_color_, look::no_tint);
        colors[2] = tint_color(non_focus_frame_color_, look::no_tint);
        colors[3] = tint_color(non_focus_frame_color_, look::no_tint);
        colors[4] =
            tint_color(non_focus_frame_color_, 1.05F);         // borde interior
        colors[5] = tint_color(non_focus_frame_color_, 1.0F);  // borde menu 1
        colors[6] =
            tint_color(non_focus_tab_color_, 1.2F);  // border tab to be part
      }
      break;
    case Component::bottom_border:
    default: {
      const RgbColor base = focus ? focus_frame_color_ : non_focus_frame_color_;
      colors[0] = tint_color(base, 1.25F);  // borde exterior
      colors[1] = tint_color(base, look::no_tint);
      colors[2] = tint_color(base, look::no_tint);
      colors[3] = tint_color(base, look::no_tint);
      colors[4] = tint_color(base, 1.1F);  // borde interior
      colors[5] = tint_color(base, 1.1F);  // borde menu 1
      break;
    }
  }
}

void FlatDecorator::draw_frame(CompatView& view, Rect rect) {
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
      draw_titled_border(view, rect, r);
      break;
    }

    case Look::floating: {
      draw_floating_border(view, rect, r);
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
      rect.intersects(resize_rect_)) {
    draw_resize_knob(view);
  }
  if (resizable_ &&
      (top_tab_->look == Look::titled || top_tab_->look == Look::floating ||
       top_tab_->look == Look::modal)) {
    draw_resize_corner_lines(view, rect);
  }
}

// Draws the border frame of a titled, document or modal window.
void FlatDecorator::draw_titled_border(CompatView& view, Rect rect,
                                       Rect r) const {
  // left
  if (rect.intersects(
          left_border_.inset_by_copy(0, -static_cast<float>(border_width_)))) {
    ComponentColors colors;
    get_component_colors(Component::left_border, colors, top_tab_);

    for (int i = 0; i < 5; i++) {
      const auto step = static_cast<float>(i);
      stroke_line(view, Point(r.left + step, r.top + step),
                  Point(r.left + step, r.bottom - step),
                  colors.at(static_cast<std::size_t>(i)));
    }
    // redraw line to be part of tab title
    stroke_line(view, Point(r.left, r.top), Point(r.left, r.top + 4),
                colors[6]);
  }
  // bottom
  if (rect.intersects(bottom_border_)) {
    ComponentColors colors;
    get_component_colors(Component::bottom_border, colors, top_tab_);

    for (int i = 0; i < 5; i++) {
      const auto step = static_cast<float>(i);
      stroke_line(view, Point(r.left + step, r.bottom - step),
                  Point(r.right - step, r.bottom - step),
                  colors.at(static_cast<std::size_t>(i)));
    }
  }
  // right
  if (rect.intersects(
          right_border_.inset_by_copy(0, -static_cast<float>(border_width_)))) {
    ComponentColors colors;
    get_component_colors(Component::right_border, colors, top_tab_);

    for (int i = 0; i < 5; i++) {
      const auto step = static_cast<float>(i);
      stroke_line(view, Point(r.right - step, r.top + step),
                  Point(r.right - step, r.bottom - step),
                  colors.at(static_cast<std::size_t>(i)));
    }
    // redraw line to be part of tab title
    stroke_line(view, Point(r.right, r.top), Point(r.right, r.top + 4),
                colors[6]);
  }
  // top
  if (rect.intersects(top_border_)) {
    ComponentColors colors;
    get_component_colors(Component::top_border, colors, top_tab_);

    for (int i = 0; i < 5; i++) {
      const auto step = static_cast<float>(i);
      if (i < 4) {
        stroke_line(view, Point(r.left + 1, r.top + step),
                    Point(r.right - 1, r.top + step),
                    tint_color(colors.at(static_cast<std::size_t>(i)),
                               (step * 0.01F) + 1));
      } else {
        stroke_line(view, Point(r.left + 1, r.top + step),
                    Point(r.right - 1, r.top + step),
                    tint_color(colors[3], 1.1F));
      }
    }
  }
}

// Draws the border frame of a floating window.
void FlatDecorator::draw_floating_border(CompatView& view, Rect rect,
                                         Rect r) const {
  // top
  if (rect.intersects(top_border_)) {
    ComponentColors colors;
    get_component_colors(Component::top_border, colors, top_tab_);

    for (int i = 0; i < 3; i++) {
      const auto step = static_cast<float>(i);
      stroke_line(view, Point(r.left + step, r.top + step),
                  Point(r.right - step, r.top + step),
                  tint_color(colors[1], 0.95F));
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
  if (rect.intersects(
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
  if (rect.intersects(bottom_border_)) {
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
  if (rect.intersects(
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
void FlatDecorator::draw_resize_knob(CompatView& view) const {
  ComponentColors colors;
  get_component_colors(Component::resize_corner, colors, top_tab_);
  const float x = resize_rect_.right - 3;
  const float y = resize_rect_.bottom - 3;
  const Rect background(x - 15, y - 15, x, y);

  GradientLinear gradient;
  gradient.set_start(background.left_top());
  gradient.set_end(background.right_bottom());
  gradient.add_color(tint_color(colors[1], 1.05F), 0);
  gradient.add_color(tint_color(colors[1], 1.0F), 255);
  fill_rect(view, background, gradient);

  stroke_line(view, Point(x - 15, y - 15), Point(x - 15, y - 1), colors[4]);
  stroke_line(view, Point(x - 15, y - 15), Point(x - 1, y - 15), colors[4]);
  if (has_focus(top_tab_)) {
    for (int i = 1; i <= 4; i++) {
      for (int j = 1; j <= i; j++) {
        const auto fj = static_cast<float>(j);
        const auto fi = static_cast<float>(5 - i);
        stroke_point(view, Point(x - (3 * fj) + 1, y - (3 * fi) + 1),
                     tint_color(colors[1], 1.5F));
        stroke_point(view, Point(x - (3 * fj) + 2, y - (3 * fi) + 2),
                     tint_color(colors[1], 0.75F));
      }
    }
  }
}

// Draws the resize lines and the grip in the bottom right corner of the
// border.
void FlatDecorator::draw_resize_corner_lines(CompatView& view,
                                             Rect rect) const {
  ComponentColors colors;
  get_component_colors(Component::resize_corner, colors, top_tab_);

  if (rect.intersects(Rect(right_border_.right - border_resize_length,
                           bottom_border_.bottom - border_resize_length,
                           right_border_.right - 1,
                           bottom_border_.bottom - 1))) {
    stroke_line(
        view,
        Point(right_border_.left, bottom_border_.bottom - border_resize_length),
        Point(right_border_.right - 1,
              bottom_border_.bottom - border_resize_length),
        tint_color(colors[1], 1.2F));
    stroke_line(
        view,
        Point(right_border_.right - border_resize_length, bottom_border_.top),
        Point(right_border_.right - border_resize_length,
              bottom_border_.bottom - 1),
        tint_color(colors[1], 1.2F));

    // Try to draw line in yellow to the resize place
    for (int i = 1; i < 4; i++) {
      const auto step = static_cast<float>(i);
      stroke_line(view,
                  Point(right_border_.left + step,
                        bottom_border_.bottom - border_resize_length + 1),
                  Point(right_border_.left + step, bottom_border_.bottom - 1),
                  tint_color(colors[3], (step * 0.06F) + 1));
    }
    const auto rez = std::to_array<int>({4, 3, 2, 1});
    for (std::size_t i = 1; i < 4; i++) {
      const auto step = static_cast<float>(i);
      stroke_line(
          view,
          Point(right_border_.right - border_resize_length + 1,
                bottom_border_.bottom - step),
          Point(right_border_.right - step, bottom_border_.bottom - step),
          tint_color(colors[3], (static_cast<float>(rez.at(i)) * 0.06F) + 1));
    }
  }
}

void FlatDecorator::draw_tab(CompatView& view, Tab* tab, Rect invalid) {
  const Rect& tab_rect = tab->tab_rect;
  // If a window has a tab, this will draw it and any buttons which are
  // in it.
  if (!tab_rect.is_valid() || !invalid.intersects(tab_rect)) {
    return;
  }

  ComponentColors colors;
  get_component_colors(Component::tab, colors, tab);

  // outer frame (the same with and without the focus)
  stroke_line(view, tab_rect.left_top(), tab_rect.left_bottom(),
              colors[color_tab_frame_dark]);
  stroke_line(view, tab_rect.left_top(), tab_rect.right_top(),
              colors[color_tab_frame_dark]);
  stroke_line(view, tab_rect.right_top(), tab_rect.right_bottom(),
              colors[color_tab_frame_dark]);

  const float tab_bottom = tab_rect.bottom;

  // bevel
  stroke_line(view, Point(tab_rect.left + 1, tab_rect.top + 1),
              Point(tab_rect.left + 1, tab_bottom), colors[color_tab]);
  stroke_line(view, Point(tab_rect.left + 1, tab_rect.top + 1),
              Point(tab_rect.right - 1, tab_rect.top + 1),
              tint_color(colors[color_tab], 0.9F));

  stroke_line(view, Point(tab_rect.right - 1, tab_rect.top + 2),
              Point(tab_rect.right - 1, tab_bottom), colors[color_tab]);

  // fill
  GradientLinear gradient;
  gradient.set_start(tab_rect.left_top());
  if (tab->button_focus) {
    gradient.add_color(tint_color(colors[color_tab], 0.6F), 0);
    gradient.add_color(tint_color(colors[color_tab], 1.0F), 200);
  } else {
    gradient.add_color(tint_color(colors[color_tab], 0.9F), 0);
    gradient.add_color(tint_color(colors[color_tab], 1.0F), 150);
  }

  gradient.set_end(tab_rect.left_bottom());
  fill_rect(
      view,
      Rect(tab_rect.left + 2, tab_rect.top + 2, tab_rect.right - 2, tab_bottom),
      gradient);

  draw_title(view, tab, tab_rect);

  draw_buttons(view, tab, invalid);
}

void FlatDecorator::draw_title(CompatView& view, Tab* tab, Rect /* rect*/) {
  const Rect& tab_rect = tab->tab_rect;
  const Rect& close_rect = tab->close_rect;

  ComponentColors colors;
  get_component_colors(Component::tab, colors, tab);

  view.set_drawing_mode(compat::DrawingMode::over);
  view.set_high_color(colors[color_tab_text]);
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

void FlatDecorator::draw_close(CompatView& view, Tab* tab, Rect frame) {
  // _GetBitmapForButton() of COMPONENT_CLOSE_BUTTON, drawn in place
  const auto width = static_cast<float>(frame.integer_width());
  const auto height = static_cast<float>(frame.integer_height());
  if (width < 1 || height < 1) {
    return;
  }

  ComponentColors colors;
  get_component_colors(Component::close_button, colors, tab);

  const Rect rect(frame.left, frame.top, frame.left + width - 1,
                  frame.top + height - 1);
  draw_blended_rect(view, rect, tab->button_focus ? tab->close_pressed : true,
                    colors);
}

void FlatDecorator::draw_zoom(CompatView& view, Tab* tab, Rect frame) {
  if (frame.integer_width() < 1) {
    return;
  }

  // _GetBitmapForButton() of COMPONENT_ZOOM_BUTTON, drawn in place on a
  // transparent background
  const auto width = static_cast<float>(frame.integer_width());
  const auto height = static_cast<float>(frame.integer_height());
  if (height < 1) {
    return;
  }

  ComponentColors colors;
  get_component_colors(Component::zoom_button, colors, tab);

  const Rect rect(frame.left, frame.top, frame.left + width - 1,
                  frame.top + height - 1);
  const bool down = tab->button_focus ? tab->zoom_pressed : true;

  float inset = std::floor(width / 4.0F);
  Rect zoom_rect(rect);
  zoom_rect.left += inset;
  zoom_rect.top += inset;
  draw_blended_rect(view, zoom_rect, down, colors);

  inset = std::floor(width / 2.1F);
  zoom_rect = rect;
  zoom_rect.right -= inset;
  zoom_rect.bottom -= inset;
  draw_blended_rect(view, zoom_rect, down, colors);
}

void FlatDecorator::draw_blended_rect(CompatView& view, const Rect rect,
                                      bool down,
                                      const ComponentColors& colors) {
  // (the bitmap's background is transparent: nothing to fill)

  // figure out which colors to use
  RgbColor start_color{};
  RgbColor end_color{};
  if (down) {
    start_color = tint_color(colors[color_button], 1.0F);
    end_color = tint_color(colors[color_button], 0.9F);
  } else {
    start_color = tint_color(colors[color_button], 0.95F);
    end_color = tint_color(colors[color_button], 0.5F);
  }

  // fill
  const Rect interior(rect.inset_by_copy(1.0F, 1.0F));

  GradientLinear gradient;
  gradient.set_start(interior.left_bottom());
  gradient.set_end(interior.left_top());
  gradient.add_color(start_color, 0);
  gradient.add_color(end_color, 250);

  fill_rect(view, interior, gradient);

  // outline
  stroke_rect(view, rect, tint_color(colors[color_button], 1.25F));
}

}  // namespace ngui::look::details
