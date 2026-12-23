/*
 * Copyright 2001-2013 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/ListItem.cpp (commit b1d497bb69),
 * without archiving.
 *
 * Authors (Haiku):
 *      Ulrich Wimboeck
 *      Marc Flerackers (mflerackers@androme.be)
 *      Rene Gollent
 */

#include <libngui/widgets/list_item.hpp>

#include <libngui/look/control_look.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/private/view_text.hpp>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <string>

namespace ngui::widgets {

ListItem::ListItem(std::uint32_t level, bool expanded)
    : level_(level), expanded_(expanded) {}

ListItem::~ListItem() = default;

std::uint64_t ListItem::next_serial() {
  static std::atomic<std::uint64_t> next = 1;
  return next.fetch_add(1, std::memory_order_relaxed);
}

float ListItem::height() const { return height_; }

float ListItem::width() const { return width_; }

bool ListItem::is_selected() const { return selected_; }

void ListItem::select() { selected_ = true; }

void ListItem::deselect() { selected_ = false; }

void ListItem::set_enabled(bool on) { enabled_ = on; }

bool ListItem::is_enabled() const { return enabled_; }

void ListItem::set_height(float height) { height_ = height; }

void ListItem::set_width(float width) { width_ = width; }

std::string ListItem::accessible_name() const { return {}; }

void ListItem::update(View* owner, const text::TextSystem& text,
                      const text::Font* font) {
  const text::FontHeight fh = details::ViewText::height(font, text);
  set_width(owner->bounds().width());
  // NewGUI (18.17): as high as the look makes the row
  set_height(owner->look().list_row_height(
      std::ceil(fh.ascent + fh.descent + fh.leading)));
}

void ListItem::set_expanded(bool expanded) { expanded_ = expanded; }

bool ListItem::is_expanded() const { return expanded_; }

std::uint32_t ListItem::outline_level() const { return level_; }

void ListItem::set_outline_level(std::uint32_t level) { level_ = level; }

bool ListItem::has_subitems() const { return has_subitems_; }

bool ListItem::is_item_visible() const { return visible_; }

void ListItem::set_top(float top) { top_ = top; }

void ListItem::set_item_visible(bool visible) { visible_ = visible; }

}  // namespace ngui::widgets
