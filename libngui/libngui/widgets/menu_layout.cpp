/*
 * Copyright 2001-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/Menu.cpp (commit b1d497bb69), the part
 * of Menu that handles the layout of the items: in a column, a row or a matrix,
 * their triggers and the shortcut symbols.
 *
 * The rest of the class is in menu.cpp, whose header lists the changes to the
 * original; each is marked with "NewGUI:" in the code.
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      Stefano Ceccherini, stefano.ceccherini@gmail.com
 *      Adrien Destugues, pulkomandy@pulkomandy.tk
 *      Marc Flerackers, mflerackers@androme.be
 *      Rene Gollent, anevilyak@gmail.com
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/compat/private/compat_view.hpp>
#include <libngui/compat/private/interface_defs.hpp>
#include <libngui/compat/private/point.hpp>
#include <libngui/compat/private/rect.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/handler.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/material.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/screen_frame.hpp>
#include <libngui/private/view_text.hpp>
#include <libngui/text/font.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/private/menu_field_bar.hpp>
#include <libngui/widgets/private/menu_private.hpp>
#include <libngui/widgets/private/menu_symbols.hpp>
#include <libngui/widgets/private/menu_tracker.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

namespace {

class TriggerList {
 public:
  bool has_trigger(std::uint32_t c) { return list_.contains(to_lower(c)); }
  bool add_trigger(std::uint32_t c) {
    list_.insert(to_lower(c));
    return true;
  }

  static std::uint32_t to_lower(std::uint32_t c) {
    // NewGUI: ASCII only (Haiku: BUnicodeChar::ToLower())
    if (c >= 'A' && c <= 'Z') {
      return c - 'A' + 'a';
    }
    return c;
  }

 private:
  std::set<std::uint32_t> list_;
};

// The next code point of the UTF-8 \a text at \a position, which moves on;
// 0 at the end.
std::uint32_t next_code_point(std::string_view text, std::size_t& position) {
  if (position >= text.size()) {
    return 0;
  }
  const auto lead = static_cast<unsigned char>(text[position]);
  std::size_t length = 1;
  std::uint32_t c = lead;
  if ((lead & 0xe0) == 0xc0) {
    length = 2;
    c = lead & 0x1f;
  } else if ((lead & 0xf0) == 0xe0) {
    length = 3;
    c = lead & 0x0f;
  } else if ((lead & 0xf8) == 0xf0) {
    length = 4;
    c = lead & 0x07;
  }
  if (position + length > text.size()) {
    position = text.size();
    return 0;
  }
  for (std::size_t i = 1; i < length; i++) {
    c = (c << 6) | (static_cast<unsigned char>(text[position + i]) & 0x3f);
  }
  position += length;
  return c;
}

bool is_space(std::uint32_t c) {
  return c == ' ' || (c >= '\t' && c <= '\r') || c == 0x00a0 ||
         (c >= 0x2000 && c <= 0x200a) || c == 0x202f || c == 0x205f ||
         c == 0x3000;
}

bool is_al_num(std::uint32_t c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
         (c >= 'A' && c <= 'Z');
}

bool choose_trigger(std::string_view title, std::int32_t& index,
                    std::uint32_t& trigger, TriggerList& triggers) {
  if (title.empty()) {
    return false;
  }

  index = 0;
  std::uint32_t c = 0;

  // two runs: first we look out for alphanumeric ASCII characters
  std::size_t next_character = 0;
  std::size_t character = next_character;
  while ((c = next_code_point(title, next_character)) != 0) {
    if (!(c < 128 && is_al_num(c)) || triggers.has_trigger(c)) {
      character = next_character;
      continue;
    }
    trigger = TriggerList::to_lower(c);
    index = static_cast<std::int32_t>(character);
    return triggers.add_trigger(c);
  }

  // then, if we still haven't found something, we accept anything
  next_character = 0;
  character = next_character;
  while ((c = next_code_point(title, next_character)) != 0) {
    if (is_space(c) || triggers.has_trigger(c)) {
      character = next_character;
      continue;
    }
    trigger = TriggerList::to_lower(c);
    index = static_cast<std::int32_t>(character);
    return triggers.add_trigger(c);
  }

  return false;
}

// The modifier symbols the shortcuts of a column of items show.
struct ShortcutSymbols {
  bool command = false;
  bool control = false;
  bool shift = false;
  bool option = false;

  // Notes the symbols of a shortcut with \a modifiers.
  void note(ModifierFlags modifiers) {
    if (modifiers.has(Modifier::command)) {
      command = true;
    }

    if (modifiers.has(Modifier::control)) {
      control = true;
    }

    if (modifiers.has(Modifier::shift)) {
      shift = true;
    }

    if (modifiers.has(Modifier::option)) {
      option = true;
    }
  }

  // Adds the width of each noted symbol to \a right.
  void add_widths(float& right) const {
    // NewGUI: the symbols of the keys that are Command and Control (Alt and
    // Ctrl as in Haiku's default keymap, Application::set_command_key())
    if (command) {
      right += details::menu_symbol_width(details::command_symbol()) + 1;
    }

    if (control) {
      right += details::menu_symbol_width(details::control_symbol()) + 1;
    }

    if (option) {
      right += details::menu_symbol_width(details::MenuSymbol::option) + 1;
    }

    if (shift) {
      right += details::menu_symbol_width(details::MenuSymbol::shift) + 1;
    }
  }
};

}  // namespace

void Menu::layout_items(std::int32_t index) {
  calc_triggers();

  float width = 0.0F;
  float height = 0.0F;
  compute_layout(index, resize_to_fit_, true, &width, &height);

  // NewGUI: pixel counts
  if (resize_to_fit_) {
    auto* menu_frame = dynamic_cast<details::MenuFrame*>(parent());
    if (menu_frame != nullptr && menu_frame->has_scrollers()) {
      // NewGUI: between the scrollers the menu keeps its height
      resize_to(width + 1, bounds().height());
      menu_frame->content_resized(height + 1);
    } else {
      resize_to(width + 1, height + 1);
    }
  }

  // NewGUI: a menu bar in a row puts what does not fit into "»"
  if (auto* bar = dynamic_cast<MenuBar*>(this);
      bar != nullptr && layout_ == MenuLayout::in_row &&
      dynamic_cast<details::MenuFieldBar*>(this) == nullptr) {
    bar->update_overflow();
  }
}

gfx::Size Menu::validate_preferred_size() {
  if (preferred_.w == layout::size_unset ||
      resizing_mode() != last_resizing_mode_) {
    compute_layout(0, true, false, nullptr, nullptr);
    reset_layout_invalidation();
  }

  return preferred_;
}

void Menu::compute_layout(std::int32_t index, bool best_fit, bool move_items,
                          float* width, float* height) {
  // The whole layout is computed every time, whatever index says (as in
  // Haiku).

  last_resizing_mode_ = resizing_mode();

  // Haiku's inclusive rectangle
  gfx::Rect frame{0, 0, 0, 0};
  switch (layout_) {
    case MenuLayout::in_column: {
      // NewGUI: the bar's inclusive bounds; no looper to lock
      gfx::Rect parent_frame{};
      const gfx::Rect* override_frame = nullptr;
      if (dynamic_cast<details::MenuFieldBar*>(supermenu()) != nullptr) {
        const gfx::Rect bounds = supermenu()->bounds();
        parent_frame = {0, 0, bounds.width() - 1, bounds.height() - 1};
        override_frame = &parent_frame;
      }

      compute_column_layout(index, best_fit, move_items, override_frame, frame);
      break;
    }

    case MenuLayout::in_row:
      compute_row_layout(index, best_fit, move_items, frame);
      break;

    case MenuLayout::in_matrix:
      compute_matrix_layout(frame);
      break;
  }

  // change width depending on resize mode
  // NewGUI: Haiku's widths (pixels - 1)
  gfx::Size size{};
  if (resizing_mode().horizontal == HorizontalFollow::left_right) {
    if (dynamic_cast<details::MenuFieldBar*>(this) != nullptr) {
      size.w = bounds().width() - 1 - pad_.right;
    } else if (parent() != nullptr) {
      size.w = parent()->frame().width() - 1;
    } else if (window() != nullptr) {
      size.w = window()->frame().width() - 1;
    } else {
      size.w = bounds().width() - 1;
    }
  } else {
    size.w = frame.x1 - frame.x0;
  }

  size.h = frame.y1 - frame.y0;

  if (width != nullptr) {
    *width = size.w;
  }

  if (height != nullptr) {
    *height = size.h;
  }

  if (best_fit) {
    preferred_ = size;
  }

  if (move_items) {
    use_cached_menu_layout_ = true;
  }
}

void Menu::compute_column_layout(std::int32_t /* index*/, bool /* best_fit*/,
                                 bool move_items,
                                 const gfx::Rect* override_frame,
                                 gfx::Rect& frame) {
  ShortcutSymbols symbols;
  bool submenu = false;

  // NewGUI: always all items, as the row layout. Haiku went on from the
  // frame of the item before the index, which holds the room for the
  // shortcuts and the submenu arrow already: a menu grew with each item
  // added while it was shown, and forgot the submenus of the items before.
  if (override_frame != nullptr) {
    frame = {0, 0, override_frame->x1, -1};
  } else {
    frame = {0, 0, 0, -1};
  }

  const float font_size =
      own_font() != nullptr
          ? own_font()->size()
          : text::TextSystem::get_default().font_size(text::FontRole::plain);

  // Loop over all items to set their top, bottom and left coordinates,
  // all while computing the width of the menu
  for (std::int32_t index = 0; index < count_items(); index++) {
    MenuItem* item = item_at(index);

    float width = 0.0F;
    float height = 0.0F;
    item->get_content_size(&width, &height);

    if (!item->modifiers_.is_empty() && item->shortcut_ != 0) {
      width += font_size;
      symbols.note(item->modifiers_);
    }

    item->bounds_.x0 = 0.0F;
    item->bounds_.y0 = frame.y1 + 1.0F;
    item->bounds_.y1 = item->bounds_.y0 + height + pad_.top + pad_.bottom;

    if (item->submenu_ != nullptr) {
      submenu = true;
    }

    frame.x1 = std::max(frame.x1, width + pad_.left + pad_.right);
    frame.y1 = item->bounds_.y1;
  }

  // Compute the extra space needed for shortcuts and submenus
  symbols.add_widths(frame.x1);

  if (submenu) {
    const gfx::Rect& first = item_at(0)->bounds_;
    frame.x1 += (first.y1 - first.y0) / 2;
    has_submenus_ = true;
  } else {
    has_submenus_ = false;
  }

  if (max_content_width_ > 0) {
    frame.x1 = std::min(frame.x1, max_content_width_);
  }

  frame.y0 = 0;
  frame.x1 = std::ceil(frame.x1);

  // Finally update the "right" coordinate of all items
  if (move_items) {
    for (std::int32_t i = 0; i < count_items(); i++) {
      item_at(i)->bounds_.x1 = frame.x1;
    }
  }
}

void Menu::compute_row_layout(std::int32_t /* index*/, bool best_fit,
                              bool move_items, gfx::Rect& frame) {
  const text::FontHeight fh = ngui::details::ViewText::height(
      own_font(), text::TextSystem::get_default());
  frame = {0.0F, 0.0F, 0.0F,
           std::ceil(fh.ascent + fh.descent + pad_.top + pad_.bottom)};

  for (std::int32_t i = 0; i < count_items(); i++) {
    MenuItem* item = item_at(i);

    float width = 0.0F;
    float height = 0.0F;
    item->get_content_size(&width, &height);

    item->bounds_.x0 = frame.x1;
    item->bounds_.y0 = 0.0F;
    item->bounds_.x1 = item->bounds_.x0 + width + pad_.left + pad_.right;

    frame.x1 = item->bounds_.x1 + 1.0F;
    frame.y1 = std::max(frame.y1, height + pad_.top + pad_.bottom);
  }

  if (move_items) {
    for (std::int32_t i = 0; i < count_items(); i++) {
      item_at(i)->bounds_.y1 = frame.y1;
    }
  }

  if (best_fit) {
    frame.x1 = std::ceil(frame.x1);
  } else {
    frame.x1 = bounds().width() - 1;
  }
}

void Menu::compute_matrix_layout(gfx::Rect& frame) const {
  frame = {0, 0, 0, 0};
  for (std::int32_t i = 0; i < count_items(); i++) {
    MenuItem* item = item_at(i);
    if (item != nullptr) {
      frame.x0 = std::min(frame.x0, item->bounds_.x0);
      frame.x1 = std::max(frame.x1, item->bounds_.x1);
      frame.y0 = std::min(frame.y0, item->bounds_.y0);
      frame.y1 = std::max(frame.y1, item->bounds_.y1);
    }
  }
}

void Menu::calc_triggers() const {
  TriggerList trigger_list;

  // Gathers the existing triggers set by the user
  for (std::int32_t i = 0; i < count_items(); i++) {
    const char trigger = item_at(i)->trigger();
    if (trigger != 0) {
      trigger_list.add_trigger(static_cast<unsigned char>(trigger));
    }
  }

  // Set triggers for items which don't have one yet
  for (std::int32_t i = 0; i < count_items(); i++) {
    MenuItem* item = item_at(i);
    if (item->trigger() == 0) {
      std::uint32_t trigger = 0;
      std::int32_t index = 0;
      if (choose_trigger(item->label(), index, trigger, trigger_list)) {
        item->set_automatic_trigger(index, trigger);
      }
    }
  }
}

}  // namespace ngui::widgets
