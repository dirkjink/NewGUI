/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <ngui_gallery/gallery_views.hpp>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/icon.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_view.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/message.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/column_types.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui_gallery_app {

namespace {

using namespace ngui;

// The side of the icons in lists.
constexpr float small_icon = 16;
// The side of the icons on the toolbar.
constexpr float tool_icon = 20;
// The side of the icon in the inspector's head.
constexpr float large_icon = 48;
// The desktop around the window in a screenshot: room for the shadow, which
// falls down a little.
constexpr float desktop_margin = 40;
constexpr float desktop_margin_bottom = 56;

// \a value on the device pixel grid of \a scale.
float snapped(float value, float scale) {
  return scale > 0 ? std::round(value * scale) / scale : value;
}

// \a from mixed with \a to by \a amount (0: from, 1: to).
gfx::Color mixed(const gfx::Color& from, const gfx::Color& to, float amount) {
  return {from.r + ((to.r - from.r) * amount),
          from.g + ((to.g - from.g) * amount),
          from.b + ((to.b - from.b) * amount), 1.0F};
}

// The frame of \a look around content of \a size, focused and titled
// \a title; nullptr for a look without one.
std::unique_ptr<look::WindowDecorator> decorator_of(
    const look::ControlLook& look, const text::TextSystem& text,
    std::string_view title, gfx::Size size) {
  std::unique_ptr<look::WindowDecorator> decorator =
      look.create_window_decorator(text);
  if (decorator != nullptr) {
    decorator->set_window_look(WindowLook::titled);
    decorator->set_title(title);
    decorator->set_focus(true);
    decorator->set_content_size(size);
  }
  return decorator;
}

}  // namespace

IconItem::IconItem(std::string_view text, std::string_view icon,
                   std::uint32_t level)
    : widgets::StringItem(text, level) {
  if (!icon.empty()) {
    icon_ = gfx::Icon::system(icon, {small_icon, small_icon});
  }
}

void IconItem::draw_item(View* owner, look::DrawContext& context,
                         gfx::Rect frame, const gfx::Color& text_color,
                         bool complete) {
  if (!icon_.has_value()) {
    widgets::StringItem::draw_item(owner, context, frame, text_color, complete);
    return;
  }
  // the row's background under the icon too; the text's part draws it
  // again, in the same color
  const bool selection_by_look =
      is_selected() && owner->look().list_rows_by_look();
  if ((is_selected() || complete) && !selection_by_look) {
    const gfx::Color color =
        is_selected()
            ? context.palette.get(look::ColorRole::list_selected_background)
            : owner->view_color().value_or(
                  context.palette.get(look::ColorRole::list_background));
    context.canvas.fill_rect(frame, gfx::Paint{.color = color});
  }
  const float left = snapped(frame.x0 + 4, context.scale);
  const float top =
      snapped(frame.y0 + ((frame.height() - small_icon) / 2), context.scale);
  icon_->draw(context.canvas, {left, top}, context.scale);
  gfx::Rect text_frame = frame;
  text_frame.x0 = left + small_icon + 2;
  widgets::StringItem::draw_item(owner, context, text_frame, text_color,
                                 complete);
}

ToolButton::ToolButton(std::string_view name, std::string_view icon,
                       std::unique_ptr<Message> message)
    : widgets::Button(name, "", std::move(message)) {
  set_flat(true);
  // without the icon's file or a renderer the button is empty
  (void)set_icon(gfx::Icon::system(icon, {tool_icon, tool_icon}));
}

gfx::Size ToolButton::min_size() { return preferred_size(); }

gfx::Size ToolButton::max_size() { return preferred_size(); }

gfx::Size ToolButton::preferred_size() {
  // as high as a button of the look, and square
  const float height = widgets::Button::preferred_size().h;
  return {std::max(height, tool_icon + 10), std::max(height, tool_icon + 6)};
}

InfoHeader::InfoHeader(std::string_view name)
    : View(name, ViewFlag::will_draw), title_font_(text::Font::bold()) {
  set_view_color(look::ColorRole::panel_background);
  title_font_.set_size(std::round(text::Font::plain().size() * 1.3F));
}

void InfoHeader::set_file(std::string_view name, std::string_view kind,
                          std::string_view icon) {
  name_ = name;
  kind_ = kind;
  icon_.reset();
  if (!icon.empty()) {
    icon_ = gfx::Icon::system(icon, {large_icon, large_icon});
  }
  invalidate();
}

void InfoHeader::draw(look::DrawContext& context) {
  const gfx::Rect area = bounds();
  const gfx::Color base = view_color().value_or(
      context.palette.get(look::ColorRole::panel_background));
  const float top =
      snapped(area.y0 + ((area.height() - large_icon) / 2), context.scale);
  if (icon_.has_value()) {
    icon_->draw(context.canvas, {area.x0, top}, context.scale);
  }

  const float left = area.x0 + large_icon + 12;
  const float middle = area.y0 + (area.height() / 2);
  look::DrawContext title = context;
  title.font = &title_font_;
  look().draw_label(
      title, name_, {left, area.y0, area.x1, middle + 2}, base, {},
      layout::Alignment{.horizontal = layout::HorizontalAlignment::left,
                        .vertical = layout::VerticalAlignment::bottom});
  // the kind quieter than the name
  const gfx::Color quiet =
      mixed(context.palette.get(look::ColorRole::panel_text), base, 0.4F);
  look().draw_label(
      context, kind_, {left, middle + 2, area.x1, area.y1}, base, {},
      layout::Alignment{.horizontal = layout::HorizontalAlignment::left,
                        .vertical = layout::VerticalAlignment::top},
      &quiet);
}

gfx::Size InfoHeader::min_size() { return {large_icon + 120, large_icon + 8}; }

gfx::Size InfoHeader::max_size() {
  return {layout::size_unlimited, large_icon + 8};
}

gfx::Size InfoHeader::preferred_size() {
  return {large_icon + 220, large_icon + 8};
}

NameField::NameField(std::string_view name, std::string_view icon)
    : widgets::StringField(name),
      icon_(gfx::Icon::system(icon, {small_icon, small_icon})) {}

NameColumn::NameColumn(std::string_view title, float width, float min_width,
                       float max_width)
    : widgets::StringColumn(title, width, min_width, max_width) {}

void NameColumn::draw_field(widgets::Field* field, View* owner,
                            look::DrawContext& context, gfx::Rect rect,
                            const gfx::Color& text_color) {
  if (const auto* name = dynamic_cast<const NameField*>(field)) {
    const float top =
        rect.y0 + std::max(0.0F, (rect.height() - small_icon) / 2.0F);
    name->icon().draw(context.canvas, {rect.x0 + 2, top}, context.scale);
    // the name in the same place with or without the icon
    rect.x0 += small_icon + 6;
  }
  widgets::StringColumn::draw_field(field, owner, context, rect, text_color);
}

float NameColumn::get_preferred_width(widgets::Field* field,
                                      View* parent) const {
  return widgets::StringColumn::get_preferred_width(field, parent) +
         small_icon + 6;
}

DesktopFrame::DesktopFrame(std::string_view title,
                           const look::ControlLook& look)
    : layout::GroupView("desktop", layout::Orientation::vertical, 0),
      title_(title),
      desktop_(0, 0, 0, 1) {
  set_flags(flags() | ViewFlag::will_draw);
  // the borders of the frame around content of any size
  constexpr gfx::Size sample{800, 600};
  float left = 0;
  float top = 0;
  float right = 0;
  float bottom = 0;
  if (const auto decorator =
          decorator_of(look, text::TextSystem::get_default(), title_, sample)) {
    const gfx::Rect outer = decorator->bounds();
    left = -outer.x0;
    top = -outer.y0;
    right = outer.x1 - sample.w;
    bottom = outer.y1 - sample.h;
  }
  group_layout()->set_insets(desktop_margin + left, desktop_margin + top,
                             desktop_margin + right,
                             desktop_margin_bottom + bottom);
}

void DesktopFrame::set_desktop(const gfx::Color& color) {
  desktop_ = color;
  invalidate();
}

void DesktopFrame::draw(look::DrawContext& context) {
  gfx::Canvas& canvas = context.canvas;
  canvas.fill_rect(bounds(), gfx::Paint{.color = desktop_});
  const View* content = child_at(0);
  if (content == nullptr) {
    return;
  }
  const gfx::Rect inner = content->frame();
  const auto decorator = decorator_of(look(), context.text, title_,
                                      {inner.width(), inner.height()});
  // what casts the shadow: the window with its frame, and a tab narrower than
  // the window on its own
  std::vector<gfx::Rect> casting{{0, 0, inner.width(), inner.height()}};
  if (decorator != nullptr) {
    const gfx::Rect outer = decorator->bounds();
    const gfx::Rect tab = decorator->title_bar_rect();
    if (tab.width() > 0 && tab.y1 <= outer.y0 + tab.height() + 1 &&
        (tab.x0 > outer.x0 + 1 || tab.x1 < outer.x1 - 1)) {
      casting = {{outer.x0, tab.y1, outer.x1, outer.y1}, tab};
    } else {
      casting = {outer};
    }
  }
  canvas.save();
  canvas.translate(inner.x0, inner.y0);
  // a soft shadow that falls down a little: layers of faint black, each a
  // little smaller, together darkest under the window
  constexpr int layers = 24;
  constexpr float spread = 26;
  constexpr float drop = 12;
  for (int layer = layers; layer > 0; --layer) {
    const float grow =
        spread * static_cast<float>(layer) / static_cast<float>(layers);
    for (const gfx::Rect& part : casting) {
      const gfx::RRect shadow{
          .rect = {part.x0 - grow, part.y0 - (grow / 2) + drop, part.x1 + grow,
                   part.y1 + grow + drop},
          .radii = gfx::Radii::uniform(grow + 2)};
      canvas.fill_rrect(shadow,
                        gfx::Paint{.color = gfx::Color(0, 0, 0, 0.011F)});
    }
  }
  if (decorator != nullptr) {
    decorator->draw(context);
  }
  canvas.restore();
}

}  // namespace ngui_gallery_app
