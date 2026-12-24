/*
 * Copyright 2001-2009 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/StringItem.cpp (commit b1d497bb69),
 * without archiving. NewGUI: the text is shaped by the DrawContext's text
 * system in the plain role and drawn in the color the list gives.
 *
 * Authors (Haiku):
 *      Ulrich Wimboeck
 *      Marc Flerackers (mflerackers@androme.be)
 *      Rene Gollent
 */

#include <libngui/widgets/string_item.hpp>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/icon.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/list_item.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/private/icon_place.hpp>
#include <libngui/widgets/private/view_text.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

namespace ngui::widgets {

StringItem::StringItem(std::string_view text, std::uint32_t level,
                       bool expanded)
    : ListItem(level, expanded) {
  StringItem::set_text(text);
}

void StringItem::draw_item(View* owner, look::DrawContext& context,
                           gfx::Rect frame, const gfx::Color& text_color,
                           bool complete) {
  if (text_.empty() && !icon_.has_value()) {
    return;
  }

  // NewGUI (18.17): a look that draws the list's rows has drawn the
  // selection already
  const bool selection_by_look =
      is_selected() && owner->look().list_rows_by_look();
  if ((is_selected() || complete) && !selection_by_look) {
    gfx::Color color{};
    if (is_selected()) {
      color = context.palette.get(look::ColorRole::list_selected_background);
    } else {
      color = owner->view_color().value_or(
          context.palette.get(look::ColorRole::list_background));
    }

    context.canvas.fill_rect(frame, gfx::Paint{.color = color});
  }

  const float left = frame.x0 + text_inset(*owner, context.text);
  if (icon_.has_value()) {
    const float top = frame.y0 + ((frame.height() - icon_->size().h) / 2);
    icon_->draw(context.canvas, details::icon_place(left, top, context.scale),
                context.scale);
  }
  if (text_.empty()) {
    return;
  }

  const text::ShapedText shaped =
      details::ViewText::shape(context.font, context.text, text_);
  shaped.draw(
      context.canvas,
      {left + icon_space(*owner, context.text), frame.y0 + baseline_offset_},
      gfx::Paint{.color = text_color});
}

void StringItem::set_text(std::string_view text) { text_ = text; }

const std::string& StringItem::text() const { return text_; }

void StringItem::set_icon(std::optional<gfx::Icon> icon) {
  icon_ = std::move(icon);
}

const std::optional<gfx::Icon>& StringItem::icon() const { return icon_; }

float StringItem::icon_space(const View& owner,
                             const text::TextSystem& text) const {
  return icon_.has_value()
             ? icon_->size().w + owner.look().default_label_spacing(text)
             : 0.0F;
}

void StringItem::update(View* owner, const text::TextSystem& text,
                        const text::Font* font) {
  const look::ControlLook& look = owner->look();
  if (!text_.empty() || icon_.has_value()) {
    set_width(details::ViewText::width(font, text, text_) +
              text_inset(*owner, text) + icon_space(*owner, text));
  }

  const text::FontHeight fheight = details::ViewText::height(font, text);

  // NewGUI (18.17): the look may make the row higher; the text stays in
  // the middle
  const float height = std::ceil(fheight.ascent) + std::ceil(fheight.descent) +
                       std::ceil(fheight.leading) + 4;
  const float row_height = look.list_row_height(
      icon_.has_value() ? std::max(height, icon_->size().h + 2) : height);
  baseline_offset_ = 2 + std::ceil(fheight.ascent + (fheight.leading / 2)) +
                     std::floor(std::max(row_height - height, 0.0F) / 2);

  set_height(row_height);
}

float StringItem::text_inset(const View& owner, const text::TextSystem& text) {
  // NewGUI (18.17): by the kind of list
  const auto* list = dynamic_cast<const ListView*>(&owner);
  const look::ListKind kind =
      list != nullptr ? list->look_kind() : look::ListKind::list;
  return owner.look().list_row_text_inset(text, kind);
}

std::string StringItem::accessible_name() const { return text_; }

float StringItem::baseline_offset() const { return baseline_offset_; }

}  // namespace ngui::widgets
