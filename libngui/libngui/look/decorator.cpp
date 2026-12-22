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

#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/font.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/point.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/look/be/private/be_decorator.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/flat/private/flat_decorator.hpp>
#include <libngui/look/haiku/private/haiku_decorator.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

namespace ngui::look::details {

using compat::Point;
using compat::Rect;

namespace {

constexpr float border_resize_length = 22.0F;
constexpr float resize_knob_size = 18.0F;

gfx::Rect half_open(const Rect& rect) {
  if (!rect.is_valid()) {
    return {0, 0, 0, 0};
  }
  return compat::from_rect(rect);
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
    : WindowDecorator(text),
      text_(text),
      font_(text, text::FontRole::bold),
      frame_(0, 0, -1, -1) {}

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
      font_ = compat::Font(text_, tab_.look == Look::floating
                                      ? text::FontRole::plain
                                      : text::FontRole::bold);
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
      tab_.is_focused = is_focus();
      // TabDecorator::set_focus()
      tab_.button_focus = is_focus();
      break;
    case Change::content_size: {
      const gfx::Size size = content_size();
      frame_ = Rect(0, 0, size.w - 1, size.h - 1);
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
  Tab* tab = &tab_;
  Rect& tab_rect = tab->tab_rect;
  if (!tab_rect.is_valid()) {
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
  const float max_offset = std::max(
      0.0F, right_border_.right - left_border_.left - tab_rect.width());
  offset = std::min(offset, max_offset);

  const float delta = std::floor(offset - static_cast<float>(tab->tab_offset));
  if (delta == 0.0F) {
    return false;
  }

  tab_rect.offset_by(delta, 0);
  tab->tab_offset = static_cast<std::uint32_t>(offset);
  layout_tab_items(tab, tab_rect);
  tab->tab_location = max_offset > 0.0F
                          ? static_cast<float>(tab->tab_offset) / max_offset
                          : 0.0F;
  title_bar_rect_ = tab_rect;
  return true;
}

float Decorator::tab_offset() const {
  return static_cast<float>(tab_.tab_offset);
}

float Decorator::tab_location() const { return tab_.tab_location; }

gfx::Rect Decorator::bounds() const {
  Rect bounds = frame_;
  if (border_width_ > 0) {
    bounds = bounds | border_rect_;
  }
  if (title_bar_rect_.is_valid()) {
    bounds = bounds | title_bar_rect_;
  }
  return compat::from_rect(bounds);
}

std::vector<gfx::Rect> Decorator::footprint() const {
  // TabDecorator::_GetFootprint()
  std::vector<gfx::Rect> footprint;
  if (top_tab_->look == Look::no_border) {
    return footprint;
  }
  for (const Rect& border :
       {top_border_, left_border_, right_border_, bottom_border_}) {
    if (border.is_valid()) {
      footprint.push_back(half_open(border));
    }
  }
  if (top_tab_->look == Look::bordered) {
    return footprint;
  }
  if (title_bar_rect_.is_valid()) {
    footprint.push_back(half_open(title_bar_rect_));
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
  if (top_tab_->look != Look::document || !resizable_ || border_width_ <= 0) {
    return {0, 0, 0, 0};
  }
  const float knob_size = resize_knob_size_ - static_cast<float>(border_width_);
  return half_open(Rect(frame_.right - knob_size, frame_.bottom - knob_size,
                        frame_.right, frame_.bottom));
}

gfx::Rect Decorator::tab_rect() const { return half_open(tab_.tab_rect); }

gfx::Rect Decorator::close_rect() const { return half_open(tab_.close_rect); }

gfx::Rect Decorator::zoom_rect() const { return half_open(tab_.zoom_rect); }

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
  if (top_tab_->look == Look::document) {
    return half_open(resize_rect_);
  }
  if (top_tab_->look != Look::titled && top_tab_->look != Look::floating &&
      top_tab_->look != Look::modal) {
    return {0, 0, 0, 0};
  }
  return half_open(Rect(Point(bottom_border_.right - border_resize_length_,
                              bottom_border_.bottom - border_resize_length_),
                        bottom_border_.right_bottom()));
}

float Decorator::border_width() const {
  return static_cast<float>(border_width_);
}

float Decorator::tab_height() const {
  // the rows above the border (the tab's last one lies on it), as Haiku's
  // Window::_GetDecoratorSize()
  return title_bar_rect_.is_valid() ? title_bar_rect_.height() : 0.0F;
}

Decorator::Region Decorator::region_at(gfx::Point where) const {
  // the pixel the point lies in, as Haiku's integer coordinates
  const Point point(std::floor(where.x), std::floor(where.y));

  // Decorator::RegionAt(): the buttons and the tab
  if (has_tab(top_tab_->look)) {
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
  if (top_tab_->look == Look::document && resizable_ &&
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
      (top_tab_->look == Look::titled || top_tab_->look == Look::floating ||
       top_tab_->look == Look::modal)) {
    const Rect resize_rect(Point(bottom_border_.right - border_resize_length_,
                                 bottom_border_.bottom - border_resize_length_),
                           bottom_border_.right_bottom());
    if (resize_rect.contains(point)) {
      return Region::right_bottom_corner;
    }
  }

  return region;
}

void Decorator::draw(DrawContext& context) {
  update_colors(context.palette);
  compat::CompatView view(context);
  view.set_font(&font_);
  // TabDecorator::draw(): the frame, then the tab
  draw_frame(view, border_rect_);
  if (title_bar_rect_.is_valid()) {
    draw_tab(view, &tab_, title_bar_rect_);
  }
}

void Decorator::get_button_size_and_offset(const Rect& tab_rect, float* offset,
                                           float* size, float* inset) const {
  // TabDecorator::_GetButtonSizeAndOffset()
  const float tab_size = tab_rect.height();
  const bool small_tab = top_tab_->look == Look::floating;
  *offset = small_tab ? std::floor(font_.size() / 2.6F)
                      : std::floor(font_.size() / 2.3F);
  *inset = small_tab ? std::floor(font_.size() / 5.0F)
                     : std::floor(font_.size() / 6.0F);
  // Haiku's comment here speaks of "+ 2", to center the buttons within the
  // solid area without the 2 pixels of the top border; the code adds the
  // inset, as here
  *size = tab_size - 2 * *offset + *inset;
}

void Decorator::draw_buttons(compat::CompatView& view, Tab* tab,
                             const Rect& invalid) {
  // TabDecorator::_DrawButtons()
  if (tab->closable && invalid.intersects(tab->close_rect)) {
    draw_close(view, tab, tab->close_rect);
  }
  if (tab->zoomable && invalid.intersects(tab->zoom_rect)) {
    draw_zoom(view, tab, tab->zoom_rect);
  }
}

void Decorator::update_colors(const Palette& palette) {
  // TabDecorator::UpdateColors()
  const auto color = [&palette](ColorRole which) {
    return compat::to_rgb_color(palette.get(which));
  };
  focus_frame_color_ = color(ColorRole::window_border);
  focus_tab_color_ = color(ColorRole::window_tab);
  focus_tab_color_light_ = compat::tint_color(
      focus_tab_color_, (look::lighten_max_tint + look::lighten2_tint) / 2);
  focus_tab_color_bevel_ =
      compat::tint_color(focus_tab_color_, look::lighten2_tint);
  focus_tab_color_shadow_ = compat::tint_color(
      focus_tab_color_, (look::darken1_tint + look::no_tint) / 2);
  focus_text_color_ = color(ColorRole::window_text);

  non_focus_frame_color_ = color(ColorRole::window_inactive_border);
  non_focus_tab_color_ = color(ColorRole::window_inactive_tab);
  non_focus_tab_color_light_ = compat::tint_color(
      non_focus_tab_color_, (look::lighten_max_tint + look::lighten2_tint) / 2);
  non_focus_tab_color_bevel_ =
      compat::tint_color(non_focus_tab_color_, look::lighten2_tint);
  non_focus_tab_color_shadow_ = compat::tint_color(
      non_focus_tab_color_, (look::darken1_tint + look::no_tint) / 2);
  non_focus_text_color_ = color(ColorRole::window_inactive_text);
}

bool Decorator::has_focus(const Tab* tab) { return tab->is_focused; }

void Decorator::do_layout() {
  // TabDecorator::_DoLayout(): every rectangle from the content's
  bool has_tab = false;

  const float scale_factor = std::max(font_.size() / 12.0F, 1.0F);

  switch (top_tab_->look) {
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
    left_border_.set(frame_.left - border, frame_.top, frame_.left - 1,
                     frame_.bottom);
    right_border_.set(frame_.right + 1, frame_.top, frame_.right + border,
                      frame_.bottom);
    top_border_.set(frame_.left - border, frame_.top - border,
                    frame_.right + border, frame_.top - 1);
    bottom_border_.set(frame_.left - border, frame_.bottom + 1,
                       frame_.right + border, frame_.bottom + border);
  } else {
    // no border
    left_border_.set(0.0F, 0.0F, -1.0F, -1.0F);
    right_border_.set(0.0F, 0.0F, -1.0F, -1.0F);
    top_border_.set(0.0F, 0.0F, -1.0F, -1.0F);
    bottom_border_.set(0.0F, 0.0F, -1.0F, -1.0F);
  }

  border_rect_ = Rect(top_border_.left_top(), bottom_border_.right_bottom());

  // calculate resize rect
  if (border_width_ > 1) {
    resize_rect_.set(bottom_border_.right - resize_knob_size_,
                     bottom_border_.bottom - resize_knob_size_,
                     bottom_border_.right, bottom_border_.bottom);
  } else {
    // no border or one pixel border (menus and such)
    resize_rect_.set(0, 0, -1, -1);
  }

  if (has_tab) {
    do_tab_layout();
    return;
  }
  // no tab
  tab_.tab_rect.set(0.0F, 0.0F, -1.0F, -1.0F);
  tab_.close_rect.set(0.0F, 0.0F, -1.0F, -1.0F);
  tab_.zoom_rect.set(0.0F, 0.0F, -1.0F, -1.0F);
  title_bar_rect_.set(0.0F, 0.0F, -1.0F, -1.0F);
}

void Decorator::do_tab_layout() {
  // TabDecorator::_DoTabLayout() for one tab
  float tab_size = 0;
  const float tab_offset = single_tab_offset_and_size(tab_size);
  const auto border = static_cast<float>(border_width_);

  Tab* tab = &tab_;
  Rect& tab_rect = tab->tab_rect;
  // distance from one item of the tab bar to another.
  // In this case the text and close/zoom rects
  tab->text_offset = default_text_offset();

  compat::FontHeight font_height{};
  font_height = font_.height();

  const float spacing = border * 1.4F;
  tab_rect.set(
      frame_.left - border,
      frame_.top - border -
          std::ceil(font_height.ascent + font_height.descent + spacing),
      ((frame_.right - frame_.left) < (spacing * 5)
           ? frame_.left + (spacing * 5)
           : frame_.right) +
          border,
      frame_.top - border);

  // format tab rect for a floating window - make the rect smaller
  if (tab->look == Look::floating) {
    tab_rect.inset_by(0, 2);
    tab_rect.offset_by(0, 2);
  }

  float offset = 0.0F;
  float size = 0.0F;
  float inset = 0.0F;
  get_button_size_and_offset(tab_rect, &offset, &size, &inset);

  // tab->min_tab_size contains just the room for the buttons
  tab->min_tab_size = inset * 2 + tab->text_offset;
  if (tab->closable) {
    tab->min_tab_size += offset + size;
  }
  if (tab->zoomable) {
    tab->min_tab_size += offset + size;
  }

  // tab->max_tab_size contains tab->min_tab_size + the width required for the
  // title
  tab->max_tab_size = title_width(tab->title);
  if (tab->max_tab_size > 0.0F) {
    tab->max_tab_size += tab->text_offset;
  }
  tab->max_tab_size += tab->min_tab_size;

  tab_size = frame_.width() + border * 2;
  tab_size = std::max(tab_size, tab->min_tab_size);
  tab_size = std::min(tab_size, tab->max_tab_size);

  // layout buttons and truncate text
  tab_rect.right = tab_rect.left + tab_size;

  // make sure the tab offset is within limits and apply it to
  // the tab_rect
  tab->tab_offset = static_cast<std::uint32_t>(tab_offset);
  if (tab->tab_location != 0.0F &&
      static_cast<float>(tab->tab_offset) >
          (right_border_.right - left_border_.left - tab_rect.width())) {
    tab->tab_offset = static_cast<std::uint32_t>(std::max(
        0.0F, right_border_.right - left_border_.left - tab_rect.width()));
  }
  tab_rect.offset_by(static_cast<float>(tab->tab_offset), 0);

  // finally, layout the buttons and text within the tab rect
  title_bar_rect_ = tab->tab_rect;
  layout_tab_items(tab, tab->tab_rect);
}

void Decorator::layout_tab_items(Tab* tab, const Rect& tab_rect) {
  // TabDecorator::_LayoutTabItems() for one tab
  float offset = 0.0F;
  float size = 0.0F;
  float inset = 0.0F;
  get_button_size_and_offset(tab_rect, &offset, &size, &inset);

  // default text_offset
  tab->text_offset = default_text_offset();

  Rect& close_rect = tab->close_rect;
  Rect& zoom_rect = tab->zoom_rect;

  // calculate close rect based on the tab rectangle
  close_rect.set(tab_rect.left + offset, tab_rect.top + offset,
                 tab_rect.left + offset + size, tab_rect.top + offset + size);

  zoom_rect.set(tab_rect.right - offset - size, tab_rect.top + offset,
                tab_rect.right - offset, tab_rect.top + offset + size);

  // hidden buttons have no width
  if (!tab->closable) {
    close_rect.right = close_rect.left - offset;
  }
  if (!tab->zoomable) {
    zoom_rect.left = zoom_rect.right + offset;
  }

  // calculate room for title
  // Haiku: the inset is added because the title was often truncated without
  // it; the title is then not exactly in the middle
  size = (zoom_rect.left - close_rect.right) - tab->text_offset * 2 + inset;

  // NewGUI: a tab without room for text (a window without a size yet)
  // truncates to nothing, as Haiku's TruncateString() does
  tab->truncated_title = font_.truncate_string(
      tab->title, text::TruncationMode::middle, std::max(size, 0.0F));
}

// NewGUI: the title's width as the truncation measures it. Haiku measures
// the title and truncates it by the same advances; the text system shapes
// the width (kerning) but truncates by the single characters' advances, so
// the smallest whole width that keeps the title whole.
float Decorator::title_width(const std::string& title) const {
  const float shaped = std::ceil(font_.string_width(title.c_str()));
  if (title.empty()) {
    return shaped;
  }
  const float scale = font_.scale();
  // whole widths from the shaped one up to twice it and 16 more
  for (int extra = 0; static_cast<float>(extra) < shaped + 16; extra++) {
    const float width = shaped + static_cast<float>(extra);
    if (text_.truncate(title, width / scale, text::TruncationMode::middle,
                       font_.role()) == title) {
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

float Decorator::single_tab_offset_and_size(float& tab_size) const {
  tab_size = right_border_.right - left_border_.left;
  float max_location = tab_size - tab_.max_tab_size;
  max_location = std::max<float>(max_location, 0);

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
