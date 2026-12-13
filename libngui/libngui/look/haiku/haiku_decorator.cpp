/*
 * Copyright 2001-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Authors (of Haiku's DefaultDecorator):
 *      Stephan Aßmus, superstippi@gmx.de
 *      DarkWyrm, bpmagic@columbus.rr.com
 *      Ryan Leavengood, leavengood@gmail.com
 *      Philippe Saint-Pierre, stpere@gmail.com
 *      John Scipione, jscipione@gmail.com
 *      Ingo Weinhold, ingo_weinhold@gmx.de
 *      Clemens Zeidler, haiku@clemens-zeidler.de
 *      Joseph Groover, looncraz@looncraz.net
 *      Tri-Edge AI
 *      Jacob Secunda, secundja@gmail.com
 */

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/font.hpp>
#include <libngui/compat/private/gradient.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/point.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/look/haiku/private/haiku_decorator.hpp>
#include <libngui/look/private/decorator.hpp>
#include <libngui/text/text_system.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>

#include <libngui/look/private/drawing_engine.hpp>

namespace ngui::look::details {

using compat::BGradientLinear;
using compat::BPoint;
using compat::BRect;
using compat::CompatView;
using compat::rgb_color;
using compat::tint_color;
using decor::fill_rect;
using decor::stroke_line;
using decor::stroke_point;
using decor::stroke_rect;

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

void HaikuDecorator::get_component_colors(Component component,
                                          ComponentColors& colors,
                                          const Tab* tab) const {
  // DefaultDecorator::GetComponentColors() without the highlight of
  // resizing
  switch (component) {
    case component_tab:
      if (tab != nullptr && tab->button_focus) {
        colors[color_tab_frame_light] =
            tint_color(focus_frame_color_, compat::B_DARKEN_2_TINT);
        colors[color_tab_frame_dark] =
            tint_color(focus_frame_color_, compat::B_DARKEN_3_TINT);
        colors[color_tab] = focus_tab_color_;
        colors[color_tab_light] = focus_tab_color_light_;
        colors[color_tab_bevel] = focus_tab_color_bevel_;
        colors[color_tab_shadow] = focus_tab_color_shadow_;
        colors[color_tab_text] = focus_text_color_;
      } else {
        colors[color_tab_frame_light] =
            tint_color(non_focus_frame_color_, compat::B_DARKEN_2_TINT);
        colors[color_tab_frame_dark] =
            tint_color(non_focus_frame_color_, compat::B_DARKEN_3_TINT);
        colors[color_tab] = non_focus_tab_color_;
        colors[color_tab_light] = non_focus_tab_color_light_;
        colors[color_tab_bevel] = non_focus_tab_color_bevel_;
        colors[color_tab_shadow] = non_focus_tab_color_shadow_;
        colors[color_tab_text] = non_focus_text_color_;
      }
      break;

    case component_close_button:
    case component_zoom_button:
      if (tab != nullptr && tab->button_focus) {
        colors[color_button] = focus_tab_color_;
        colors[color_button_light] = focus_tab_color_light_;
      } else {
        colors[color_button] = non_focus_tab_color_;
        colors[color_button_light] = non_focus_tab_color_light_;
      }
      break;

    case component_left_border:
    case component_right_border:
    case component_top_border:
    case component_bottom_border:
    case component_resize_corner:
    default: {
      const rgb_color base = tab != nullptr && tab->button_focus
                                 ? focus_frame_color_
                                 : non_focus_frame_color_;
      colors[0] = tint_color(base, compat::B_DARKEN_2_TINT);
      colors[1] = tint_color(base, compat::B_LIGHTEN_2_TINT);
      colors[2] = base;
      colors[3] =
          tint_color(base, (compat::B_DARKEN_1_TINT + compat::B_NO_TINT) / 2);
      colors[4] = tint_color(base, compat::B_DARKEN_2_TINT);
      colors[5] = tint_color(base, compat::B_DARKEN_3_TINT);
      break;
    }
  }
}

void HaikuDecorator::draw_frame(CompatView& view, BRect rect) {
  if (top_tab_->look == Look::no_border) {
    return;
  }

  if (border_width_ <= 0) {
    return;
  }

  // TODO: While this works, it does not look so crisp at higher resolutions.

  // Draw the border frame
  const BRect border =
      BRect(top_border_.LeftTop(), bottom_border_.RightBottom());
  switch (top_tab_->look) {
    case Look::titled:
    case Look::document:
    case Look::modal: {
      draw_titled_border(view, rect, border);
      break;
    }

    case Look::floating: {
      draw_floating_border(view, rect, border);
      break;
    }

    case Look::bordered: {
      // TODO: Draw the borders individually!
      ComponentColors colors;
      get_component_colors(component_left_border, colors, top_tab_);

      stroke_rect(view, border, colors[5]);
      break;
    }

    case Look::no_border:
      // don't draw a border frame
      break;
  }

  // Draw the resize knob if we're supposed to: a document window's
  // (DefaultDecorator::_DrawResizeKnob()) in the content's corner
  if (resizable_ && top_tab_->look == Look::document &&
      rect.Intersects(resize_rect_)) {
    draw_resize_knob(view);
  }
  if (resizable_ &&
      (top_tab_->look == Look::titled || top_tab_->look == Look::floating ||
       top_tab_->look == Look::modal)) {
    draw_resize_corner_lines(view, rect);
  }
}

// Draws the gray along the bottom of the tab over the top border.
void HaikuDecorator::draw_tab_bottom_overdraw(
    CompatView& view, const ComponentColors& colors) const {
  if (title_bar_rect_.IsValid()) {
    // gray along the bottom of the tab
    // (overwrites "white" from frame)
    const int overdraw =
        static_cast<int>(std::ceil(static_cast<float>(border_width_) / 5.0F));
    for (int i = 1; i <= overdraw; i++) {
      const auto step = static_cast<float>(i);
      stroke_line(
          view, BPoint(title_bar_rect_.left + 2, title_bar_rect_.bottom + step),
          BPoint(title_bar_rect_.right - 2, title_bar_rect_.bottom + step),
          colors[2]);
    }
  }
}

// Draws the border frame of a titled, document or modal window.
void HaikuDecorator::draw_titled_border(CompatView& view, BRect rect,
                                        BRect border) const {
  // top
  if (rect.Intersects(top_border_)) {
    ComponentColors colors;
    get_component_colors(component_top_border, colors, top_tab_);

    for (int i = 0; i < border_width_; i++) {
      const int color_index = colors_index(i, border_width_, 5);
      const auto step = static_cast<float>(i);
      stroke_line(view, BPoint(border.left + step, border.top + step),
                  BPoint(border.right - step, border.top + step),
                  colors[static_cast<std::size_t>(color_index)]);
    }
    draw_tab_bottom_overdraw(view, colors);
  }
  // left
  if (rect.Intersects(
          left_border_.InsetByCopy(0, -static_cast<float>(border_width_)))) {
    ComponentColors colors;
    get_component_colors(component_left_border, colors, top_tab_);

    for (int i = 0; i < border_width_; i++) {
      const int color_index = colors_index(i, border_width_, 5);
      const auto step = static_cast<float>(i);
      stroke_line(view, BPoint(border.left + step, border.top + step),
                  BPoint(border.left + step, border.bottom - step),
                  colors[static_cast<std::size_t>(color_index)]);
    }
  }
  // bottom
  if (rect.Intersects(bottom_border_)) {
    ComponentColors colors;
    get_component_colors(component_bottom_border, colors, top_tab_);

    for (int i = 0; i < border_width_; i++) {
      const int color_index = colors_index(i, border_width_, 5);
      const auto step = static_cast<float>(i);
      stroke_line(view, BPoint(border.left + step, border.bottom - step),
                  BPoint(border.right - step, border.bottom - step),
                  colors[static_cast<std::size_t>(
                      (4 - color_index) == 4 ? 5 : (4 - color_index))]);
    }
  }
  // right
  if (rect.Intersects(
          right_border_.InsetByCopy(0, -static_cast<float>(border_width_)))) {
    ComponentColors colors;
    get_component_colors(component_right_border, colors, top_tab_);

    for (int i = 0; i < border_width_; i++) {
      const int color_index = colors_index(i, border_width_, 5);
      const auto step = static_cast<float>(i);
      stroke_line(view, BPoint(border.right - step, border.top + step),
                  BPoint(border.right - step, border.bottom - step),
                  colors[static_cast<std::size_t>(
                      (4 - color_index) == 4 ? 5 : (4 - color_index))]);
    }
  }
}

// Draws the border frame of a floating window.
void HaikuDecorator::draw_floating_border(CompatView& view, BRect rect,
                                          BRect border) const {
  // top
  if (rect.Intersects(top_border_)) {
    ComponentColors colors;
    get_component_colors(component_top_border, colors, top_tab_);

    for (int i = 0; i < border_width_; i++) {
      const int color_index = colors_index(i, border_width_, 3);
      const auto step = static_cast<float>(i);
      stroke_line(view, BPoint(border.left + step, border.top + step),
                  BPoint(border.right - step, border.top + step),
                  colors[static_cast<std::size_t>(color_index) * 2]);
    }
    draw_tab_bottom_overdraw(view, colors);
  }
  // left
  if (rect.Intersects(
          left_border_.InsetByCopy(0, -static_cast<float>(border_width_)))) {
    ComponentColors colors;
    get_component_colors(component_left_border, colors, top_tab_);

    for (int i = 0; i < border_width_; i++) {
      const int color_index = colors_index(i, border_width_, 3);
      const auto step = static_cast<float>(i);
      stroke_line(view, BPoint(border.left + step, border.top + step),
                  BPoint(border.left + step, border.bottom - step),
                  colors[static_cast<std::size_t>(color_index) * 2]);
    }
  }
  // bottom
  if (rect.Intersects(bottom_border_)) {
    ComponentColors colors;
    get_component_colors(component_bottom_border, colors, top_tab_);

    for (int i = 0; i < border_width_; i++) {
      const int color_index = colors_index(i, border_width_, 3);
      const auto step = static_cast<float>(i);
      stroke_line(view, BPoint(border.left + step, border.bottom - step),
                  BPoint(border.right - step, border.bottom - step),
                  colors[static_cast<std::size_t>(
                      (2 - color_index) == 2 ? 5 : (2 - color_index) * 2)]);
    }
  }
  // right
  if (rect.Intersects(
          right_border_.InsetByCopy(0, -static_cast<float>(border_width_)))) {
    ComponentColors colors;
    get_component_colors(component_right_border, colors, top_tab_);

    for (int i = 0; i < border_width_; i++) {
      const int color_index = colors_index(i, border_width_, 3);
      const auto step = static_cast<float>(i);
      stroke_line(view, BPoint(border.right - step, border.top + step),
                  BPoint(border.right - step, border.bottom - step),
                  colors[static_cast<std::size_t>(
                      (2 - color_index) == 2 ? 5 : (2 - color_index) * 2)]);
    }
  }
}

// Draws the resize knob of a document window in the content's corner.
void HaikuDecorator::draw_resize_knob(CompatView& view) const {
  ComponentColors colors;
  get_component_colors(component_resize_corner, colors, top_tab_);
  BRect knob = resize_rect_;
  const float x = knob.right -= 3;
  const float y = knob.bottom -= 3;

  BGradientLinear gradient;
  gradient.SetStart(knob.LeftTop());
  gradient.SetEnd(knob.RightBottom());
  gradient.AddColor(colors[1], 0);
  gradient.AddColor(colors[2], 255);
  fill_rect(view, knob, gradient);

  const BPoint offset1(knob.Width(), knob.Height());
  const BPoint offset2(knob.Width() - 1, knob.Height() - 1);
  stroke_line(view, BPoint(x - offset1.x, y - offset1.y),
              BPoint(x - offset1.x, y - 2), colors[0]);
  stroke_line(view, BPoint(x - offset2.x, y - offset2.y),
              BPoint(x - offset2.x, y - 1), colors[1]);
  stroke_line(view, BPoint(x - offset1.x, y - offset1.y),
              BPoint(x - 2, y - offset1.y), colors[0]);
  stroke_line(view, BPoint(x - offset2.x, y - offset2.y),
              BPoint(x - 1, y - offset2.y), colors[1]);
  if (has_focus(top_tab_)) {
    const compat::rgb_color white = {
        .red = 255, .green = 255, .blue = 255, .alpha = 255};
    for (int i = 1; i <= 4; i++) {
      for (int j = 1; j <= i; j++) {
        const auto fj = static_cast<float>(j);
        const auto fi = static_cast<float>(5 - i);
        stroke_point(view, BPoint(x - (3 * fj) + 1, y - (3 * fi) + 1),
                     colors[0]);
        stroke_point(view, BPoint(x - (3 * fj) + 2, y - (3 * fi) + 2), white);
      }
    }
  }
}

// Draws the two resize lines in the bottom right corner of the border.
void HaikuDecorator::draw_resize_corner_lines(CompatView& view,
                                              BRect rect) const {
  ComponentColors colors;
  get_component_colors(component_resize_corner, colors, top_tab_);

  if (rect.Intersects(BRect(right_border_.right - border_resize_length_,
                            bottom_border_.bottom - border_resize_length_,
                            right_border_.right - 1,
                            bottom_border_.bottom - 1))) {
    stroke_line(view,
                BPoint(right_border_.left,
                       bottom_border_.bottom - border_resize_length_),
                BPoint(right_border_.right - 1,
                       bottom_border_.bottom - border_resize_length_),
                colors[0]);
    stroke_line(
        view,
        BPoint(right_border_.right - border_resize_length_, bottom_border_.top),
        BPoint(right_border_.right - border_resize_length_,
               bottom_border_.bottom - 1),
        colors[0]);
  }
}

void HaikuDecorator::draw_tab(CompatView& view, Tab* tab, BRect invalid) {
  const BRect& tab_rect = tab->tab_rect;
  // If a window has a tab, this will draw it and any buttons which are
  // in it.
  if (!tab_rect.IsValid() || !invalid.Intersects(tab_rect)) {
    return;
  }

  ComponentColors colors;
  get_component_colors(component_tab, colors, tab);

  // outer frame
  stroke_line(view, tab_rect.LeftTop(), tab_rect.LeftBottom(),
              colors[color_tab_frame_light]);
  stroke_line(view, tab_rect.LeftTop(), tab_rect.RightTop(),
              colors[color_tab_frame_light]);
  stroke_line(view, tab_rect.RightTop(), tab_rect.RightBottom(),
              colors[color_tab_frame_dark]);

  const float tab_bottom = tab_rect.bottom;

  // bevel
  stroke_line(view, BPoint(tab_rect.left + 1, tab_rect.top + 1),
              BPoint(tab_rect.left + 1, tab_bottom), colors[color_tab_bevel]);
  stroke_line(view, BPoint(tab_rect.left + 1, tab_rect.top + 1),
              BPoint(tab_rect.right - 1, tab_rect.top + 1),
              colors[color_tab_bevel]);

  stroke_line(view, BPoint(tab_rect.right - 1, tab_rect.top + 2),
              BPoint(tab_rect.right - 1, tab_bottom), colors[color_tab_shadow]);

  // fill
  BGradientLinear gradient;
  gradient.SetStart(tab_rect.LeftTop());
  gradient.AddColor(colors[color_tab_light], 0);
  gradient.AddColor(colors[color_tab], 255);

  gradient.SetEnd(tab_rect.LeftBottom());
  fill_rect(view,
            BRect(tab_rect.left + 2, tab_rect.top + 2, tab_rect.right - 2,
                  tab_bottom),
            gradient);

  draw_title(view, tab, tab_rect);

  draw_buttons(view, tab, invalid);
}

void HaikuDecorator::draw_title(CompatView& view, Tab* tab, BRect /* rect*/) {
  const BRect& tab_rect = tab->tab_rect;
  const BRect& close_rect = tab->close_rect;

  ComponentColors colors;
  get_component_colors(component_tab, colors, tab);

  view.SetDrawingMode(compat::B_OP_OVER);
  view.SetHighColor(colors[color_tab_text]);
  view.SetFont(&font_);

  // figure out position of text
  compat::font_height font_height{};
  font_.GetHeight(&font_height);

  BPoint title_pos;
  title_pos.x = close_rect.IsValid() ? close_rect.right + tab->text_offset
                                     : tab_rect.left + tab->text_offset;
  title_pos.y = std::floor((((tab_rect.top + 2.0F) + tab_rect.bottom +
                             font_height.ascent + font_height.descent) /
                            2.0F) -
                           font_height.descent + 0.5F);

  view.DrawString(tab->truncated_title.c_str(), title_pos);

  view.SetDrawingMode(compat::B_OP_COPY);
}

void HaikuDecorator::draw_close(CompatView& view, Tab* tab, BRect frame) {
  // _GetBitmapForButton() of COMPONENT_CLOSE_BUTTON, drawn in place: a
  // bitmap of rect.IntegerWidth() × rect.IntegerHeight() pixels
  const auto width = static_cast<float>(frame.IntegerWidth());
  const auto height = static_cast<float>(frame.IntegerHeight());
  if (width < 1 || height < 1) {
    return;
  }

  ComponentColors colors;
  get_component_colors(component_close_button, colors, tab);

  const BRect rect(frame.left, frame.top, frame.left + width - 1,
                   frame.top + height - 1);
  draw_blended_rect(view, rect, tab->close_pressed, colors);
}

void HaikuDecorator::draw_zoom(CompatView& view, Tab* tab, BRect frame) {
  if (frame.IntegerWidth() < 1) {
    return;
  }

  // _GetBitmapForButton() of COMPONENT_ZOOM_BUTTON, drawn in place on a
  // transparent background
  const auto width = static_cast<float>(frame.IntegerWidth());
  const auto height = static_cast<float>(frame.IntegerHeight());
  if (height < 1) {
    return;
  }

  ComponentColors colors;
  get_component_colors(component_zoom_button, colors, tab);

  const BRect rect(frame.left, frame.top, frame.left + width - 1,
                   frame.top + height - 1);

  float inset = std::floor(width / 4.0F);
  BRect zoom_rect(rect);
  zoom_rect.left += inset;
  zoom_rect.top += inset;
  draw_blended_rect(view, zoom_rect, tab->zoom_pressed, colors);

  inset = std::floor(width / 2.1F);
  zoom_rect = rect;
  zoom_rect.right -= inset;
  zoom_rect.bottom -= inset;
  draw_blended_rect(view, zoom_rect, tab->zoom_pressed, colors);
}

void HaikuDecorator::draw_blended_rect(CompatView& view, const BRect rect,
                                       bool down,
                                       const ComponentColors& colors) {
  // figure out which colors to use
  rgb_color start_color{};
  rgb_color end_color{};
  if (down) {
    start_color = tint_color(colors[color_button], compat::B_DARKEN_1_TINT);
    end_color = colors[color_button_light];
  } else {
    start_color = tint_color(colors[color_button], compat::B_LIGHTEN_MAX_TINT);
    end_color = colors[color_button];
  }

  // fill
  const BRect interior(rect.InsetByCopy(1.0F, 1.0F));

  BGradientLinear gradient;
  gradient.SetStart(interior.LeftTop());
  gradient.SetEnd(interior.RightBottom());
  gradient.AddColor(start_color, 0);
  gradient.AddColor(end_color, 255);

  fill_rect(view, interior, gradient);

  // outline
  stroke_rect(view, rect,
              tint_color(colors[color_button], compat::B_DARKEN_2_TINT));
}

}  // namespace ngui::look::details
