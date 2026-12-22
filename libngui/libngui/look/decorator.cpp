/*
 * Copyright 2001-2020 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/servers/app/decorator/Decorator.cpp and
 * TabDecorator.cpp (commit b1d497bb69)
 *
 * Authors (of Haiku's Decorator and TabDecorator):
 *      Stephan Aßmus, superstippi@gmx.de
 *      DarkWyrm, bpmagic@columbus.rr.com
 *      Ryan Leavengood, leavengood@gmail.com
 *      Philippe Saint-Pierre, stpere@gmail.com
 *      John Scipione, jscipione@gmail.com
 *      Ingo Weinhold, ingo_weinhold@gmx.de
 *      Clemens Zeidler, haiku@clemens-zeidler.de
 *      Joseph Groover, looncraz@looncraz.net
 *      Jacob Secunda, secundaja@gmail.com
 */

#include <libngui/look/private/decorator.hpp>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/look/be/private/be_decorator.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/flat/private/flat_decorator.hpp>
#include <libngui/look/haiku/private/haiku_decorator.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>
#include <libngui/look/private/pixel_drawing.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/window_defs.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

namespace ngui::look::details {

namespace {

constexpr float border_resize_length = 22.0F;
constexpr float resize_knob_size = 18.0F;

// \a rect, or the empty rectangle at 0 if it is empty.
gfx::Rect normalized(const gfx::Rect& rect) {
  return rect.is_empty() ? gfx::Rect{} : rect;
}

// The pixels on which Haiku draws the button that lies on \a button: a bitmap
// one pixel narrower and lower than the button, up to whole pixels.
gfx::Rect button_pixels(const gfx::Rect& button) {
  return gfx::Rect::from_size(
      button.left_top(),
      {std::ceil(button.width() - 1), std::ceil(button.height() - 1)});
}

// The window's look as Haiku's window_look
Decorator::Look decorator_look(WindowLook look) {
  switch (look) {
    case WindowLook::titled:
      return Decorator::Look::titled;
    case WindowLook::bordered:
      return Decorator::Look::bordered;
    case WindowLook::no_border:
      return Decorator::Look::no_border;
    case WindowLook::document:
      return Decorator::Look::document;
    case WindowLook::modal:
      return Decorator::Look::modal;
    case WindowLook::floating:
      return Decorator::Look::floating;
  }
  return Decorator::Look::titled;
}

}  // namespace

Decorator::Decorator(const text::TextSystem& text)
    : WindowDecorator(text), text_(text) {}

bool Decorator::has_tab(Look look) {
  return look == Look::titled || look == Look::document ||
         look == Look::floating;
}

bool Decorator::has_titled_border(Look look) {
  return look == Look::titled || look == Look::document || look == Look::modal;
}

void Decorator::state_changed(Change change) {
  switch (change) {
    case Change::window_look:
      tab_.look = decorator_look(window_look());
      // TabDecorator::_UpdateFont(): a floating window's tab in the
      // plain font, the others in the bold one
      font_role_ = tab_.look == Look::floating ? text::FontRole::plain
                                               : text::FontRole::bold;
      do_layout();
      break;
    case Change::flags:
      tab_.closable = is_closable();
      tab_.zoomable = is_zoomable();
      resizable_ = is_resizable();
      do_layout();
      break;
    case Change::title:
      tab_.title = title();
      // TabDecorator::_SetTitle(): the tab's width depends on the title
      do_layout();
      break;
    case Change::focus:
      // only the colors change (component_colors())
      break;
    case Change::content_size: {
      const gfx::Size size = content_size();
      frame_ = gfx::Rect::from_size({0, 0}, size);
      do_layout();
      break;
    }
    case Change::pressed:
      tab_.close_pressed = is_pressed(Region::close_button);
      tab_.zoom_pressed = is_pressed(Region::zoom_button);
      break;
    case Change::hover:
      // Haiku's frames do not change under the mouse
      break;
  }
}

Decorator::Look Decorator::get_look() const { return tab_.look; }

const std::string& Decorator::truncated_title() const {
  return tab_.truncated_title;
}

bool Decorator::set_tab_offset(float offset) {
  // TabDecorator::_SetTabLocation() for one tab
  gfx::Rect& tab_rect = tab_.tab_rect;
  if (tab_rect.is_empty()) {
    return false;
  }

  // NewGUI: NaN passed both clamps and was converted to the unsigned
  // offset (undefined); infinities are clamped below
  if (std::isnan(offset)) {
    return false;
  }

  offset = std::max<float>(offset, 0);

  // NewGUI: no room below 0 when the tab is wider than the window; the
  // offset is unsigned
  const float max_offset =
      std::max(0.0F, right_border_.x1 - left_border_.x0 - tab_rect.width());
  offset = std::min(offset, max_offset);

  const float delta = std::floor(offset - static_cast<float>(tab_.tab_offset));
  if (delta == 0.0F) {
    return false;
  }

  tab_rect.offset_by(delta, 0);
  tab_.tab_offset = static_cast<std::uint32_t>(offset);
  layout_tab_items();
  tab_.tab_location = max_offset > 0.0F
                          ? static_cast<float>(tab_.tab_offset) / max_offset
                          : 0.0F;
  title_bar_rect_ = tab_rect;
  return true;
}

float Decorator::tab_offset() const {
  return static_cast<float>(tab_.tab_offset);
}

float Decorator::tab_location() const { return tab_.tab_location; }

gfx::Rect Decorator::bounds() const {
  gfx::Rect bounds = frame_;
  if (border_width_ > 0) {
    bounds = bounds | border_rect_;
  }
  if (!title_bar_rect_.is_empty()) {
    bounds = bounds | title_bar_rect_;
  }
  return bounds;
}

std::vector<gfx::Rect> Decorator::footprint() const {
  // TabDecorator::_GetFootprint()
  std::vector<gfx::Rect> footprint;
  if (tab_.look == Look::no_border) {
    return footprint;
  }
  for (const gfx::Rect& border :
       {top_border_, left_border_, right_border_, bottom_border_}) {
    if (!border.is_empty()) {
      footprint.push_back(border);
    }
  }
  if (tab_.look == Look::bordered) {
    return footprint;
  }
  if (!title_bar_rect_.is_empty()) {
    footprint.push_back(title_bar_rect_);
  }
  // include the rectangular resize knob on the bottom right
  if (const gfx::Rect knob = content_cutout(); knob.x1 > knob.x0) {
    footprint.push_back(knob);
  }
  return footprint;
}

gfx::Rect Decorator::content_cutout() const {
  // TabDecorator::_GetFootprint()'s knob of B_DOCUMENT_WINDOW_LOOK; NewGUI:
  // only when it is drawn (resizable)
  if (tab_.look != Look::document || !resizable_ || border_width_ <= 0) {
    return {0, 0, 0, 0};
  }
  const float knob_size = resize_knob_size_ - static_cast<float>(border_width_);
  return normalized({frame_.x1 - 1 - knob_size, frame_.y1 - 1 - knob_size,
                     frame_.x1, frame_.y1});
}

gfx::Rect Decorator::tab_rect() const { return normalized(tab_.tab_rect); }

gfx::Rect Decorator::close_rect() const { return normalized(tab_.close_rect); }

gfx::Rect Decorator::zoom_rect() const { return normalized(tab_.zoom_rect); }

gfx::Rect Decorator::button_rect(Region button) const {
  if (button == Region::close_button) {
    return close_rect();
  }
  if (button == Region::zoom_button) {
    return zoom_rect();
  }
  return {0, 0, 0, 0};
}

gfx::Rect Decorator::title_bar_rect() const { return tab_rect(); }

gfx::Rect Decorator::resize_rect() const {
  // TabDecorator::RegionAt()'s resize area of the bottom and right borders;
  // a document window's knob covers the content's corner
  if (!resizable_ || border_width_ <= 0) {
    return {0, 0, 0, 0};
  }
  if (tab_.look == Look::document) {
    return normalized(resize_rect_);
  }
  if (tab_.look != Look::titled && tab_.look != Look::floating &&
      tab_.look != Look::modal) {
    return {0, 0, 0, 0};
  }
  return resize_corner_;
}

float Decorator::border_width() const {
  return static_cast<float>(border_width_);
}

float Decorator::tab_height() const {
  // the rows above the border (the tab's last one lies on it), as Haiku's
  // Window::_GetDecoratorSize()
  return title_bar_rect_.is_empty() ? 0.0F : title_bar_rect_.height() - 1;
}

Decorator::Region Decorator::region_at(gfx::Point where) const {
  // the pixel the point lies in, as Haiku's integer coordinates
  const gfx::Point point{std::floor(where.x), std::floor(where.y)};

  // Decorator::RegionAt(): the buttons and the tab
  if (has_tab(tab_.look)) {
    if (tab_.close_rect.contains(point)) {
      return Region::close_button;
    }
    if (tab_.zoom_rect.contains(point)) {
      return Region::zoom_button;
    }
    if (tab_.tab_rect.contains(point)) {
      return Region::title_bar;
    }
  }
  if (border_width_ <= 0) {
    return Region::none;
  }

  // TabDecorator::RegionAt(): the resize corner of a document window,
  // then the borders
  if (tab_.look == Look::document && resizable_ &&
      resize_rect_.contains(point)) {
    return Region::right_bottom_corner;
  }
  if (left_border_.contains(point)) {
    return Region::left_border;
  }
  if (top_border_.contains(point)) {
    return Region::top_border;
  }

  // Part of the bottom and right borders may be a resize-region, so we have
  // to check explicitly, if it has been it.
  Region region{};
  if (right_border_.contains(point)) {
    region = Region::right_border;
  } else if (bottom_border_.contains(point)) {
    region = Region::bottom_border;
  } else {
    return Region::none;
  }

  // check resize area
  if (resizable_ &&
      (tab_.look == Look::titled || tab_.look == Look::floating ||
       tab_.look == Look::modal) &&
      resize_corner_.contains(point)) {
    return Region::right_bottom_corner;
  }

  return region;
}

void Decorator::draw(DrawContext& context) {
  update_colors(context.palette);
  // TabDecorator::draw(): the frame, then the tab
  draw_frame(context.canvas);
  if (!title_bar_rect_.is_empty()) {
    draw_tab_background(context.canvas);
    draw_title(context.canvas);
    draw_buttons(context.canvas);
  }
}

void Decorator::draw_frame(gfx::Canvas& canvas) const {
  if (border_width_ <= 0) {
    return;
  }

  switch (tab_.look) {
    case Look::titled:
    case Look::modal:
      draw_titled_border(canvas, border_rect_);
      break;
    case Look::document:
      draw_titled_border(canvas, border_rect_);
      if (resizable_) {
        draw_resize_knob(canvas);
      }
      return;
    case Look::floating:
      draw_floating_border(canvas, border_rect_);
      break;
    case Look::bordered:
      // all four borders as one frame in the left border's color
      stroke_rect(canvas, border_rect_,
                  component_colors(Component::left_border)[5]);
      return;
    case Look::no_border:
      return;
  }
  if (resizable_) {
    draw_resize_corner_lines(canvas);
  }
}

void Decorator::draw_border_line(gfx::Canvas& canvas, Component side,
                                 const gfx::Rect& border, int step,
                                 const gfx::Color& color) {
  const auto inset = static_cast<float>(step);
  // the first and the last pixel in both directions
  const gfx::Point first{border.x0 + inset, border.y0 + inset};
  const gfx::Point last{border.x1 - 1 - inset, border.y1 - 1 - inset};
  switch (side) {
    case Component::top_border:
      stroke_line(canvas, first, {last.x, first.y}, color);
      break;
    case Component::left_border:
      stroke_line(canvas, first, {first.x, last.y}, color);
      break;
    case Component::bottom_border:
      stroke_line(canvas, {first.x, last.y}, last, color);
      break;
    case Component::right_border:
      stroke_line(canvas, {last.x, first.y}, last, color);
      break;
    case Component::tab:
    case Component::close_button:
    case Component::zoom_button:
    case Component::resize_corner:
      break;
  }
}

void Decorator::draw_knob_dots(gfx::Canvas& canvas, gfx::Point corner,
                               const gfx::Color& dark,
                               const gfx::Color& light) {
  for (int i = 1; i <= 4; i++) {
    for (int j = 1; j <= i; j++) {
      const gfx::Point dot{corner.x - static_cast<float>(3 * j) + 1,
                           corner.y - static_cast<float>(3 * (5 - i)) + 1};
      fill_pixel(canvas, dot, dark);
      fill_pixel(canvas, {dot.x + 1, dot.y + 1}, light);
    }
  }
}

const gfx::Color& Decorator::frame_color() const {
  return is_focus() ? focus_frame_color_ : non_focus_frame_color_;
}

const gfx::Color& Decorator::tab_color() const {
  return is_focus() ? focus_tab_color_ : non_focus_tab_color_;
}

Decorator::ComponentColors Decorator::tab_colors() const {
  const bool focus = is_focus();
  ComponentColors colors{};
  colors[color_tab_frame_light] = tint_color(frame_color(), darken2_tint);
  colors[color_tab_frame_dark] = tint_color(frame_color(), darken3_tint);
  colors[color_tab] = tab_color();
  colors[color_tab_light] =
      focus ? focus_tab_color_light_ : non_focus_tab_color_light_;
  colors[color_tab_bevel] =
      focus ? focus_tab_color_bevel_ : non_focus_tab_color_bevel_;
  colors[color_tab_shadow] =
      focus ? focus_tab_color_shadow_ : non_focus_tab_color_shadow_;
  colors[color_tab_text] = focus ? focus_text_color_ : non_focus_text_color_;
  return colors;
}

Decorator::ComponentColors Decorator::button_colors() const {
  ComponentColors colors{};
  colors[color_button] = tab_color();
  colors[color_button_light] =
      is_focus() ? focus_tab_color_light_ : non_focus_tab_color_light_;
  return colors;
}

void Decorator::draw_tab_lines(gfx::Canvas& canvas,
                               const TabLines& colors) const {
  // the pixels at the tab's edges
  const float left = tab_.tab_rect.x0;
  const float top = tab_.tab_rect.y0;
  const float right = tab_.tab_rect.x1 - 1;
  const float bottom = tab_.tab_rect.y1 - 1;

  // outer frame
  stroke_line(canvas, {left, top}, {left, bottom}, colors.outer_left_top);
  stroke_line(canvas, {left, top}, {right, top}, colors.outer_left_top);
  stroke_line(canvas, {right, top}, {right, bottom}, colors.outer_right);

  // bevel
  stroke_line(canvas, {left + 1, top + 1}, {left + 1, bottom},
              colors.inner_left);
  stroke_line(canvas, {left + 1, top + 1}, {right - 1, top + 1},
              colors.inner_top);
  stroke_line(canvas, {right - 1, top + 2}, {right - 1, bottom},
              colors.inner_right);
}

gfx::Rect Decorator::tab_interior() const {
  const gfx::Rect& tab = tab_.tab_rect;
  return {tab.x0 + 2, tab.y0 + 2, tab.x1 - 2, tab.y1};
}

void Decorator::draw_tab_bottom(gfx::Canvas& canvas, int rows,
                                const gfx::Color& color) const {
  if (title_bar_rect_.is_empty()) {
    return;
  }
  for (int i = 0; i < rows; i++) {
    const float y = title_bar_rect_.y1 + static_cast<float>(i);
    stroke_line(canvas, {title_bar_rect_.x0 + 2, y},
                {title_bar_rect_.x1 - 3, y}, color);
  }
}

void Decorator::draw_corner_cuts(gfx::Canvas& canvas, float length,
                                 const gfx::Color& color) const {
  // the pixel in the corner
  const float right = border_rect_.x1 - 1;
  const float bottom = border_rect_.y1 - 1;
  stroke_line(canvas, {right_border_.x0, bottom - length},
              {right - 1, bottom - length}, color);
  stroke_line(canvas, {right - length, bottom_border_.y0},
              {right - length, bottom - 1}, color);
}

void Decorator::draw_title(gfx::Canvas& canvas) const {
  if (tab_.truncated_title.empty()) {
    return;
  }
  // the last pixel before the title and those of the tab's height
  const float left =
      tab_.close_rect.is_empty() ? tab_.tab_rect.x0 : tab_.close_rect.x1 - 1;
  const float top = tab_.tab_rect.y0;
  const float bottom = tab_.tab_rect.y1 - 1;
  const text::FontHeight font_height = text_.height(font_role_);
  const gfx::Point baseline{
      left + tab_.text_offset,
      std::floor(
          (((top + 2.0F) + bottom + font_height.ascent + font_height.descent) /
           2.0F) -
          font_height.descent + 0.5F)};
  text_.shape(tab_.truncated_title, font_role_)
      .draw(canvas, baseline,
            gfx::Paint{.color =
                           component_colors(Component::tab)[color_tab_text]});
}

void Decorator::get_button_size_and_offset(const gfx::Rect& tab_rect,
                                           float* offset, float* size,
                                           float* inset) const {
  // TabDecorator::_GetButtonSizeAndOffset()
  const float tab_size = tab_rect.height() - 1;
  const float font_size = text_.font_size(font_role_);
  const bool small_tab = tab_.look == Look::floating;
  *offset =
      small_tab ? std::floor(font_size / 2.6F) : std::floor(font_size / 2.3F);
  *inset =
      small_tab ? std::floor(font_size / 5.0F) : std::floor(font_size / 6.0F);
  // Haiku's comment here speaks of "+ 2", to center the buttons within the
  // solid area without the 2 pixels of the top border; the code adds the
  // inset, as here
  *size = tab_size - 2 * *offset + *inset;
}

void Decorator::draw_buttons(gfx::Canvas& canvas) const {
  // TabDecorator::_DrawButtons()
  if (const gfx::Rect rect = button_pixels(tab_.close_rect);
      tab_.closable && !rect.is_empty()) {
    draw_close(canvas, rect);
  }
  if (const gfx::Rect rect = button_pixels(tab_.zoom_rect);
      tab_.zoomable && !rect.is_empty()) {
    draw_zoom(canvas, rect);
  }
}

void Decorator::update_colors(const Palette& palette) {
  // TabDecorator::UpdateColors()
  const auto color = [&palette](ColorRole which) {
    return to_8_bits(palette.get(which));
  };
  focus_frame_color_ = color(ColorRole::window_border);
  focus_tab_color_ = color(ColorRole::window_tab);
  focus_tab_color_light_ = tint_color(
      focus_tab_color_, (look::lighten_max_tint + look::lighten2_tint) / 2);
  focus_tab_color_bevel_ = tint_color(focus_tab_color_, look::lighten2_tint);
  focus_tab_color_shadow_ =
      tint_color(focus_tab_color_, (look::darken1_tint + look::no_tint) / 2);
  focus_text_color_ = color(ColorRole::window_text);

  non_focus_frame_color_ = color(ColorRole::window_inactive_border);
  non_focus_tab_color_ = color(ColorRole::window_inactive_tab);
  non_focus_tab_color_light_ = tint_color(
      non_focus_tab_color_, (look::lighten_max_tint + look::lighten2_tint) / 2);
  non_focus_tab_color_bevel_ =
      tint_color(non_focus_tab_color_, look::lighten2_tint);
  non_focus_tab_color_shadow_ = tint_color(
      non_focus_tab_color_, (look::darken1_tint + look::no_tint) / 2);
  non_focus_text_color_ = color(ColorRole::window_inactive_text);
}

void Decorator::do_layout() {
  // TabDecorator::_DoLayout(): every rectangle from the content's
  bool has_tab = false;

  const float scale_factor =
      std::max(text_.font_size(font_role_) / 12.0F, 1.0F);

  switch (tab_.look) {
    case Look::modal:
      border_width_ = 5;
      break;
    case Look::titled:
    case Look::document:
      has_tab = true;
      border_width_ = 5;
      break;
    case Look::floating:
      has_tab = true;
      border_width_ = 3;
      break;
    case Look::bordered:
      border_width_ = 1;
      break;
    case Look::no_border:
      border_width_ = 0;
      break;
  }

  border_width_ = static_cast<std::int32_t>(static_cast<float>(border_width_) *
                                            scale_factor);
  resize_knob_size_ = resize_knob_size * scale_factor;
  border_resize_length_ = border_resize_length * scale_factor;
  const auto border = static_cast<float>(border_width_);

  // calculate left/top/right/bottom borders
  if (border_width_ > 0) {
    // NOTE: no overlapping, the left and right border rects
    // don't include the corners!
    left_border_ = {frame_.x0 - border, frame_.y0, frame_.x0, frame_.y1};
    right_border_ = {frame_.x1, frame_.y0, frame_.x1 + border, frame_.y1};
    top_border_ = {frame_.x0 - border, frame_.y0 - border, frame_.x1 + border,
                   frame_.y0};
    bottom_border_ = {frame_.x0 - border, frame_.y1, frame_.x1 + border,
                      frame_.y1 + border};
    border_rect_ = frame_.inset_by_copy(-border, -border);
  } else {
    // no border
    left_border_ = {};
    right_border_ = {};
    top_border_ = {};
    bottom_border_ = {};
    border_rect_ = {};
  }

  // the areas that resize, up to the corner of the frame and one pixel larger
  // than their sizes say, as Haiku's
  const auto corner = [this](float size) {
    return gfx::Rect{border_rect_.x1 - 1 - size, border_rect_.y1 - 1 - size,
                     border_rect_.x1, border_rect_.y1};
  };
  resize_corner_ = corner(border_resize_length_);
  // no knob without a border or with one of one pixel (menus and such)
  resize_rect_ = border_width_ > 1 ? corner(resize_knob_size_) : gfx::Rect{};

  if (has_tab) {
    do_tab_layout();
    return;
  }
  // no tab
  tab_.tab_rect = {};
  tab_.close_rect = {};
  tab_.zoom_rect = {};
  title_bar_rect_ = {};
}

void Decorator::do_tab_layout() {
  // TabDecorator::_DoTabLayout() for one tab
  const float tab_offset = single_tab_offset();
  const auto border = static_cast<float>(border_width_);

  gfx::Rect& tab_rect = tab_.tab_rect;
  // distance from one item of the tab bar to another.
  // In this case the text and close/zoom rects
  tab_.text_offset = default_text_offset();

  // the tab's last row lies on the border; its width follows below
  const text::FontHeight font_height = text_.height(font_role_);
  const float spacing = border * 1.4F;
  tab_rect = {frame_.x0 - border,
              frame_.y0 - border -
                  std::ceil(font_height.ascent + font_height.descent + spacing),
              frame_.x1 + border, frame_.y0 - border + 1};

  // format tab rect for a floating window - make the rect smaller
  if (tab_.look == Look::floating) {
    tab_rect.y0 += 4;
  }

  float offset = 0.0F;
  float size = 0.0F;
  float inset = 0.0F;
  get_button_size_and_offset(tab_rect, &offset, &size, &inset);

  // tab_.min_tab_size contains just the room for the buttons
  tab_.min_tab_size = inset * 2 + tab_.text_offset;
  if (tab_.closable) {
    tab_.min_tab_size += offset + size;
  }
  if (tab_.zoomable) {
    tab_.min_tab_size += offset + size;
  }

  // tab_.max_tab_size contains tab_.min_tab_size + the width required for the
  // title
  tab_.max_tab_size = title_width(tab_.title);
  if (tab_.max_tab_size > 0.0F) {
    tab_.max_tab_size += tab_.text_offset;
  }
  tab_.max_tab_size += tab_.min_tab_size;

  // Haiku's size, one less than the tab's pixels
  float tab_size = frame_.width() - 1 + (border * 2);
  tab_size = std::max(tab_size, tab_.min_tab_size);
  tab_size = std::min(tab_size, tab_.max_tab_size);

  // layout buttons and truncate text
  tab_rect.x1 = tab_rect.x0 + tab_size + 1;

  // make sure the tab offset is within limits and apply it to
  // the tab_rect
  tab_.tab_offset = static_cast<std::uint32_t>(tab_offset);
  if (tab_.tab_location != 0.0F &&
      static_cast<float>(tab_.tab_offset) >
          (right_border_.x1 - left_border_.x0 - tab_rect.width())) {
    tab_.tab_offset = static_cast<std::uint32_t>(
        std::max(0.0F, right_border_.x1 - left_border_.x0 - tab_rect.width()));
  }
  tab_rect.offset_by(static_cast<float>(tab_.tab_offset), 0);

  // finally, layout the buttons and text within the tab rect
  title_bar_rect_ = tab_rect;
  layout_tab_items();
}

void Decorator::layout_tab_items() {
  // TabDecorator::_LayoutTabItems() for one tab
  const gfx::Rect& tab_rect = tab_.tab_rect;
  float offset = 0.0F;
  float size = 0.0F;
  float inset = 0.0F;
  get_button_size_and_offset(tab_rect, &offset, &size, &inset);

  // default text_offset
  tab_.text_offset = default_text_offset();

  gfx::Rect& close_rect = tab_.close_rect;
  gfx::Rect& zoom_rect = tab_.zoom_rect;

  // calculate close rect based on the tab rectangle
  const gfx::Size button{size + 1, size + 1};
  close_rect = gfx::Rect::from_size(
      {tab_rect.x0 + offset, tab_rect.y0 + offset}, button);
  zoom_rect = gfx::Rect::from_size(
      {tab_rect.x1 - 1 - offset - size, tab_rect.y0 + offset}, button);

  // hidden buttons have no width
  if (!tab_.closable) {
    close_rect.x1 = close_rect.x0 - offset + 1;
  }
  if (!tab_.zoomable) {
    zoom_rect.x0 = zoom_rect.x1 - 1 + offset;
  }

  // calculate room for title
  // Haiku: the inset is added because the title was often truncated without
  // it; the title is then not exactly in the middle
  size = (zoom_rect.x0 - close_rect.x1 + 1) - tab_.text_offset * 2 + inset;

  // NewGUI: a tab without room for text (a window without a size yet)
  // truncates to nothing, as Haiku's TruncateString() does
  tab_.truncated_title =
      text_.truncate(tab_.title, std::max(size, 0.0F),
                     text::TruncationMode::middle, font_role_);
  text::TextSystem::report_truncation(tab_.title, tab_.truncated_title);
}

// NewGUI: the title's width as the truncation measures it. Haiku measures
// the title and truncates it by the same advances; the text system shapes
// the width (kerning) but truncates by the single characters' advances, so
// the smallest whole width that keeps the title whole.
float Decorator::title_width(const std::string& title) const {
  const float shaped = std::ceil(text_.string_width(title, font_role_));
  if (title.empty()) {
    return shaped;
  }
  // whole widths from the shaped one up to twice it and 16 more
  for (int extra = 0; static_cast<float>(extra) < shaped + 16; extra++) {
    const float width = shaped + static_cast<float>(extra);
    if (text_.truncate(title, width, text::TruncationMode::middle,
                       font_role_) == title) {
      return width;
    }
  }
  return shaped;
}

float Decorator::default_text_offset() const {
  // TabDecorator::_DefaultTextOffset() of a titled window
  return static_cast<float>(
      static_cast<std::int32_t>(static_cast<float>(border_width_) * 3.6F));
}

float Decorator::single_tab_offset() const {
  const float room = right_border_.x1 - 1 - left_border_.x0;
  const float max_location = std::max(room - tab_.max_tab_size, 0.0F);
  return std::floor(tab_.tab_location * max_location);
}

std::unique_ptr<Decorator> make_decorator(std::string_view look_id,
                                          const text::TextSystem& text) {
  // the looks ported from Haiku, each with Haiku's decorator for it
  std::unique_ptr<Decorator> decorator;
  if (look_id == "be") {
    decorator = std::make_unique<BeDecorator>(text);
  } else if (look_id == "haiku") {
    decorator = std::make_unique<HaikuDecorator>(text);
  } else if (look_id == "flat") {
    decorator = std::make_unique<FlatDecorator>(text);
  }
  if (decorator != nullptr) {
    // The first layout, once the decorator is whole: it asks the decorator
    // for the sizes of its buttons (get_button_size_and_offset()), and from
    // the constructor of the base class that call reached the base class's
    // only.
    decorator->do_layout();
  }
  return decorator;
}

}  // namespace ngui::look::details
