/*
 * Copyright 2001-2025 Haiku, Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/Menu.cpp (commit b1d497bb69): the
 * items, their layout and drawing, dynamic items and the frame of a
 * shown menu. Tracking and keyboard navigation are MenuTracker's;
 * scripting is not ported. NewGUI:
 * - The menu owns its items; remove_item() gives them back.
 * - Item frames are Haiku's inclusive rectangles and the cached preferred
 *   size is Haiku's (pixels - 1); the public sizes are pixel counts.
 * - draw() lays the items out first if needed and draws them (Haiku
 *   invalidated and drew in the next update).
 * - A submenu is shown in a popup of its menu bar's window (popups
 *   belong to the window, MenuFrame instead of BMenuWindow); while shown,
 *   the popup's frame owns it, afterwards its superitem again. A menu
 *   higher than the screen scrolls in its frame (MenuFrame's scrollers).
 * - The menu font is the view's font (the plain role of
 *   TextSystem::get_default() until View::set_font()); triggers are hidden by
 *   default, as with Haiku's default menu_info.
 * - Automatic triggers: Unicode case folding and spaces only for ASCII
 *   and the common Unicode spaces (Haiku: BUnicodeChar).
 *
 * Authors (Haiku):
 *      Stephan Aßmus, superstippi@gmx.de
 *      Stefano Ceccherini, stefano.ceccherini@gmail.com
 *      Adrien Destugues, pulkomandy@pulkomandy.tk
 *      Marc Flerackers, mflerackers@androme.be
 *      Rene Gollent, anevilyak@gmail.com
 *      John Scipione, jscipione@gmail.com
 */

#include <libngui/widgets/menu.hpp>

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

Menu::Menu(std::string_view name, MenuLayout layout)
    : View({0, 0, 0, 0}, name, follow_left_top, ViewFlag::will_draw),
      layout_(layout) {
  init_data();
}

Menu::Menu(std::string_view name, float /* width*/, float /* height*/)
    : View({0, 0, 0, 0}, name, follow_left_top, ViewFlag::will_draw),
      layout_(MenuLayout::in_matrix) {
  // NewGUI: as in Haiku, the size comes from the items' frames.
  init_data();
}

Menu::Menu(gfx::Rect frame, std::string_view name, ResizingMode resizing_mode,
           ViewFlags flags, MenuLayout layout, bool resize_to_fit)
    : View(frame, name, resizing_mode, flags),
      layout_(layout),
      resize_to_fit_(resize_to_fit) {
  init_data();
}

Menu::~Menu() {
  // The items refer to the menu while they are destroyed.
  while (!items_.empty()) {
    std::unique_ptr<MenuItem> item = std::move(items_.back());
    items_.pop_back();
    item->set_super(nullptr);
  }
}

void Menu::attached_to_window() {
  View::attached_to_window();

  // a menu bar's dynamic items come when it is attached (a menu's before
  // it opens, in show_menu())
  if (dynamic_cast<MenuBar*>(this) != nullptr) {
    add_dynamic_items();
  }

  // NewGUI: a stand-alone pop-up menu, shown in a popup of the window,
  // does not install its shortcuts there (Haiku: in its own menu window).
  if (superitem() == nullptr && !standalone_) {
    install(window());
  }

  use_cached_menu_layout_ = false;

  relayout_if_needed();
}

void Menu::detached_from_window() {
  View::detached_from_window();

  if (superitem() == nullptr && !standalone_) {
    uninstall();
  }
}

void Menu::draw(look::DrawContext& context) {
  // NewGUI: lay out and draw in the same pass.
  (void)relayout_if_needed();

  draw_background(context);
  draw_items(context);
}

gfx::Size Menu::min_size() {
  validate_preferred_size();

  const gfx::Size size =
      (get_layout() != nullptr ? get_layout()->min_size()
                               : gfx::Size{preferred_.w + 1, preferred_.h + 1});

  return layout::LayoutUtils::compose_size(explicit_min_size(), size);
}

gfx::Size Menu::max_size() {
  validate_preferred_size();

  const gfx::Size size =
      (get_layout() != nullptr ? get_layout()->max_size()
                               : gfx::Size{preferred_.w + 1, preferred_.h + 1});

  return layout::LayoutUtils::compose_size(explicit_max_size(), size);
}

gfx::Size Menu::preferred_size() {
  validate_preferred_size();

  const gfx::Size size =
      (get_layout() != nullptr ? get_layout()->preferred_size()
                               : gfx::Size{preferred_.w + 1, preferred_.h + 1});

  return layout::LayoutUtils::compose_size(explicit_preferred_size(), size);
}

void Menu::set_font(const text::Font& font, text::FontModeFlags mode) {
  View::set_font(font, mode);
  // the items' sizes follow the font (Haiku: InvalidateLayout())
  use_cached_menu_layout_ = false;
  invalidate_layout();
  invalidate();
}

void Menu::get_preferred_size(float* width, float* height) {
  validate_preferred_size();

  // NewGUI: pixel counts
  if (width != nullptr) {
    *width = preferred_.w + 1;
  }

  if (height != nullptr) {
    *height = preferred_.h + 1;
  }
}

void Menu::do_layout() {
  // If the user set a layout, we let the base class version call its
  // hook.
  if (get_layout() != nullptr) {
    View::do_layout();
    return;
  }

  if (relayout_if_needed()) {
    invalidate();
  }
}

bool Menu::add_item(std::unique_ptr<MenuItem> item) {
  return add_item(std::move(item), count_items());
}

bool Menu::add_item(std::unique_ptr<MenuItem> item, std::int32_t index) {
  // NewGUI: refused (Haiku: debugger())
  if (layout_ == MenuLayout::in_matrix) {
    return false;
  }

  if (item == nullptr) {
    return false;
  }

  if (!insert_item(std::move(item), index)) {
    return false;
  }

  invalidate_layout();
  if (window() != nullptr && !window()->is_hidden()) {
    layout_items(index);
    invalidate();
  }

  return true;
}

bool Menu::add_item(std::unique_ptr<MenuItem> item, gfx::Rect frame) {
  if (layout_ != MenuLayout::in_matrix) {
    return false;
  }

  if (item == nullptr) {
    return false;
  }

  // Haiku's inclusive rectangle
  item->bounds_ = {frame.x0, frame.y0, frame.x1 - 1, frame.y1 - 1};

  const std::int32_t index = count_items();
  if (!insert_item(std::move(item), index)) {
    return false;
  }

  if (window() != nullptr && !window()->is_hidden()) {
    layout_items(index);
    invalidate();
  }

  return true;
}

bool Menu::add_item(std::unique_ptr<Menu> submenu) {
  return add_item(std::move(submenu), count_items());
}

bool Menu::add_item(std::unique_ptr<Menu> submenu, std::int32_t index) {
  // NewGUI: refused like a nullptr item (Haiku crashes)
  if (submenu == nullptr) {
    return false;
  }
  return add_item(std::make_unique<MenuItem>(std::move(submenu)), index);
}

bool Menu::add_item(std::unique_ptr<Menu> submenu, gfx::Rect frame) {
  if (submenu == nullptr) {
    return false;
  }
  return add_item(std::make_unique<MenuItem>(std::move(submenu)), frame);
}

bool Menu::add_separator_item() {
  return add_item(std::make_unique<SeparatorItem>(), count_items());
}

bool Menu::add_list(std::vector<std::unique_ptr<MenuItem>> items,
                    std::int32_t index) {
  // NewGUI: all or nothing, as ListView::add_list() (ADR-138); Haiku stopped at
  // the first item it could not add. Only these make add_item() at an index
  // fail.
  if (layout_ == MenuLayout::in_matrix || index < 0 || index > count_items() ||
      std::ranges::any_of(items, [](const std::unique_ptr<MenuItem>& item) {
        return item == nullptr;
      })) {
    return false;
  }
  for (std::unique_ptr<MenuItem>& item : items) {
    if (!add_item(std::move(item), index++)) {
      return false;
    }
  }
  return true;
}

bool Menu::add_list(std::vector<std::unique_ptr<MenuItem>> items) {
  return add_list(std::move(items), count_items());
}

std::unique_ptr<MenuItem> Menu::replace_item(std::int32_t index,
                                             std::unique_ptr<MenuItem> item) {
  // NewGUI: Haiku's BMenu has none (API consistency analysis
  // 2026-12-16T15-02-14, finding 79)
  if (item == nullptr || index < 0 || index >= count_items()) {
    return nullptr;
  }
  // remove_item_at() closes a menu bar's menus first, which may change or
  // destroy the bar: then nothing is touched any more
  std::unique_ptr<MenuItem> old = remove_item_at(index);
  if (old == nullptr) {
    return nullptr;
  }
  if (layout_ == MenuLayout::in_matrix) {
    item->bounds_ = old->bounds_;
  }
  const std::int32_t at = std::min(index, count_items());
  // cannot fail: the index is within the items
  (void)insert_item(std::move(item), at);
  if (layout_ != MenuLayout::in_matrix) {
    invalidate_layout();
  }
  if (window() != nullptr && !window()->is_hidden()) {
    layout_items(at);
    invalidate();
  }
  return old;
}

bool Menu::add_dynamic_item(AddState /* state*/) {
  // Implemented in subclasses
  return false;
}

void Menu::set_tracking_hook(TrackingHook hook) {
  tracking_hook_ = std::move(hook);
}

// NewGUI: without Haiku's _OkToProceed() (no polling of the mouse here),
// so never aborted.
void Menu::add_dynamic_items() {
  if (add_dynamic_item(AddState::initial_add)) {
    while (add_dynamic_item(AddState::processing)) {
    }
  }
}

std::unique_ptr<MenuItem> Menu::remove_item(MenuItem* item) {
  return remove_item_at(index_of(item));
}

std::unique_ptr<MenuItem> Menu::remove_item(std::int32_t index) {
  return remove_item_at(index);
}

bool Menu::remove_items(std::int32_t index, std::int32_t count) {
  // NewGUI: a menu bar's menus close before its items leave (see
  // remove_item_at()), and the range is taken from the items left after
  // menus_ended(), which may destroy the bar or change its items
  if (auto* bar = dynamic_cast<MenuBar*>(this);
      bar != nullptr && !bar->restore_overflow_for_change()) {
    return false;
  }

  // NewGUI: as ListView::remove_items() (ADR-138): an index out of range or a
  // negative count is refused; Haiku clamped a negative index to 0, so
  // remove_items(-2, 3) removed item 0
  if (index < 0 || index >= count_items() || count < 0) {
    return false;
  }
  bool success = true;

  // We iterate backwards because it's simpler
  // NewGUI: in 64 bits, so that a large count does not overflow
  std::int64_t i = std::min(static_cast<std::int64_t>(index) + count - 1,
                            static_cast<std::int64_t>(count_items()) - 1);
  for (; i >= index; i--) {
    if (remove_item_at(static_cast<std::int32_t>(i)) == nullptr) {
      success = false;
    }
  }

  return success;
}

void Menu::make_empty() {
  if (count_items() > 0) {
    (void)remove_items(0, count_items());
  }
}

std::unique_ptr<MenuItem> Menu::remove_item(Menu* submenu) {
  return remove_item_at(index_of(submenu));
}

std::int32_t Menu::count_items() const {
  return static_cast<std::int32_t>(items_.size());
}

bool Menu::has_item(const MenuItem* item) const {
  return item != nullptr && index_of(item) >= 0;
}

MenuItem* Menu::item_at(std::int32_t index) const {
  if (index < 0 || index >= count_items()) {
    return nullptr;
  }
  return items_[static_cast<std::size_t>(index)].get();
}

Menu* Menu::submenu_at(std::int32_t index) const {
  MenuItem* item = item_at(index);
  return item != nullptr ? item->submenu() : nullptr;
}

std::int32_t Menu::index_of(const MenuItem* item) const {
  for (std::int32_t i = 0; i < count_items(); i++) {
    if (item_at(i) == item) {
      return i;
    }
  }
  return -1;
}

std::int32_t Menu::index_of(const Menu* submenu) const {
  // NewGUI: a plain item's submenu is nullptr too, which is no submenu
  if (submenu == nullptr) {
    return -1;
  }
  for (std::int32_t i = 0; i < count_items(); i++) {
    if (item_at(i)->submenu() == submenu) {
      return i;
    }
  }

  return -1;
}

MenuItem* Menu::find_item(std::string_view label) const {
  for (std::int32_t i = 0; i < count_items(); i++) {
    MenuItem* item = item_at(i);
    if (item->label() == label) {
      return item;
    }

    if (item->submenu() != nullptr) {
      item = item->submenu()->find_item(label);
      if (item != nullptr) {
        return item;
      }
    }
  }

  return nullptr;
}

MenuItem* Menu::find_item(std::uint32_t command) const {
  for (std::int32_t i = 0; i < count_items(); i++) {
    MenuItem* item = item_at(i);
    if (item->message() != nullptr && item->command() == command) {
      return item;
    }

    if (item->submenu() != nullptr) {
      item = item->submenu()->find_item(command);
      if (item != nullptr) {
        return item;
      }
    }
  }

  return nullptr;
}

std::expected<void, Error> Menu::set_target_for_items(
    const Handler* handler) const {
  std::expected<void, Error> result;
  for (std::int32_t i = 0; i < count_items(); i++) {
    if (auto targeted = item_at(i)->set_target(handler); !targeted) {
      result = std::move(targeted);
    }
  }
  return result;
}

void
// NOLINTNEXTLINE(performance-unnecessary-value-param): Haiku's API
Menu::set_target_for_items(Messenger messenger) const {
  for (std::int32_t i = 0; i < count_items(); i++) {
    item_at(i)->set_target(messenger);
  }
}

void Menu::set_enabled(bool enable) {
  if (enabled_ == enable) {
    return;
  }

  enabled_ = enable;

  if (dynamic_cast<details::MenuFieldBar*>(supermenu()) != nullptr) {
    supermenu()->set_enabled(enable);
  }

  if (superitem_ != nullptr) {
    superitem_->set_enabled(enable);
  }

  invalidate();
}

void Menu::set_radio_mode(bool on) {
  radio_mode_ = on;
  if (!on) {
    set_label_from_marked(false);
  }
}

void Menu::set_triggers_enabled(bool enable) {
  trigger_enabled_ = enable;
  invalidate();
}

void Menu::set_max_content_width(float width) { max_content_width_ = width; }

void Menu::set_label_from_marked(bool on) {
  dynamic_name_ = on;
  if (on) {
    set_radio_mode(true);
  }
}

bool Menu::is_label_from_marked() const { return dynamic_name_; }

bool Menu::is_enabled() const {
  if (!enabled_) {
    return false;
  }

  return (super_ != nullptr) ? super_->is_enabled() : true;
}

bool Menu::is_radio_mode() const { return radio_mode_; }

bool Menu::are_triggers_enabled() const { return trigger_enabled_; }

bool Menu::is_redraw_after_sticky() { return false; }

float Menu::max_content_width() const { return max_content_width_; }

MenuItem* Menu::find_marked() const {
  for (std::int32_t i = 0; i < count_items(); i++) {
    MenuItem* item = item_at(i);

    if (item->is_marked()) {
      return item;
    }
  }

  return nullptr;
}

std::int32_t Menu::find_marked_index() const {
  for (std::int32_t i = 0; i < count_items(); i++) {
    MenuItem* item = item_at(i);

    if (item->is_marked()) {
      return i;
    }
  }

  return -1;
}

Menu* Menu::supermenu() const { return super_; }

MenuItem* Menu::superitem() const { return superitem_; }

void Menu::set_item_margins(float left, float top, float right, float bottom) {
  pad_ = {.left = left, .top = top, .right = right, .bottom = bottom};
}

void Menu::get_item_margins(float* left, float* top, float* right,
                            float* bottom) const {
  if (left != nullptr) {
    *left = pad_.left;
  }
  if (top != nullptr) {
    *top = pad_.top;
  }
  if (right != nullptr) {
    *right = pad_.right;
  }
  if (bottom != nullptr) {
    *bottom = pad_.bottom;
  }
}

MenuLayout Menu::layout() const { return layout_; }

void Menu::draw_background(look::DrawContext& context) {
  const gfx::Color base = context.palette.get(look::ColorRole::menu_background);
  look::ControlStateFlags flags;
  if (!is_enabled()) {
    flags |= look::ControlState::disabled;
  }

  if (is_focus()) {
    flags |= look::ControlState::focused;
  }

  gfx::Rect rect = bounds();
  look::BorderFlags borders = look::Border::left | look::Border::right;
  // The popup case kept apart from Haiku's else.
  // NOLINTNEXTLINE(bugprone-branch-clone)
  if (dynamic_cast<details::MenuFrame*>(parent()) != nullptr) {
    // NewGUI: in its popup, which it fills (Haiku: in its menu window)
    borders |= look::Border::top | look::Border::bottom;
  } else if (window() != nullptr && parent() != nullptr) {
    if (parent()->frame().y0 == window()->bounds().y0) {
      borders |= look::Border::top;
    }

    if (parent()->frame().y1 == window()->bounds().y1) {
      borders |= look::Border::bottom;
    }
  } else {
    borders |= look::Border::top | look::Border::bottom;
  }

  look().draw_menu_background(context, rect, base, flags, borders);
}

void Menu::draw_items(look::DrawContext& context) {
  // NewGUI: a menu bar draws the items that fit, then "»" for the others
  const auto* bar = dynamic_cast<const MenuBar*>(this);
  const std::int32_t item_count =
      bar != nullptr ? bar->visible_count() : count_items();
  for (std::int32_t i = 0; i < item_count; i++) {
    item_at(i)->draw(context);
  }
  if (bar != nullptr && bar->has_overflow()) {
    bar->overflow_item_->draw(context);
  }
}

void Menu::sort_items(const MenuItemCompare& compare) {
  std::ranges::stable_sort(items_,
                           [compare](const std::unique_ptr<MenuItem>& a,
                                     const std::unique_ptr<MenuItem>& b) {
                             return compare(a.get(), b.get()) < 0;
                           });

  invalidate_layout();
  if (window() != nullptr && !window()->is_hidden()) {
    layout_items(0);
    invalidate();
  }
}

bool Menu::swap_items(std::int32_t index_a, std::int32_t index_b) {
  if (item_at(index_a) == nullptr || item_at(index_b) == nullptr) {
    return false;
  }

  std::swap(items_[static_cast<std::size_t>(index_a)],
            items_[static_cast<std::size_t>(index_b)]);

  invalidate_layout();
  if (window() != nullptr && !window()->is_hidden()) {
    layout_items(std::min(index_a, index_b));
    invalidate();
  }

  return true;
}

bool Menu::move_item(std::int32_t index_from, std::int32_t index_to) {
  if (item_at(index_from) == nullptr || item_at(index_to) == nullptr) {
    return false;
  }

  std::unique_ptr<MenuItem> item =
      std::move(items_[static_cast<std::size_t>(index_from)]);
  items_.erase(items_.begin() + index_from);
  items_.insert(items_.begin() + index_to, std::move(item));

  invalidate_layout();
  if (window() != nullptr && !window()->is_hidden()) {
    layout_items(std::min(index_from, index_to));
    invalidate();
  }

  return true;
}

void Menu::layout_invalidated(bool /* descendants*/) {
  use_cached_menu_layout_ = false;
  preferred_ = {layout::size_unset, layout::size_unset};
}

void Menu::init_data() {
  // NewGUI: the look's margins (18.16; Haiku's by default)
  pad_ = look().menu_item_margins(text::TextSystem::get_default());

  last_resizing_mode_ = resizing_mode();

  // Haiku: the low color is the menu background, the view color
  // transparent.
  set_view_color(std::nullopt);
}

bool Menu::insert_item(std::unique_ptr<MenuItem> item, std::int32_t index) {
  if (index < 0 || index > count_items()) {
    return false;
  }

  MenuItem* added = item.get();
  items_.insert(items_.begin() + index, std::move(item));

  // NewGUI: marked once it is in the menu (Haiku: before)
  if (added->is_marked()) {
    item_marked(added);
  }

  // install the item on the supermenu's window
  // or onto our window, if we are a root menu
  Window* window = nullptr;
  if (superitem() != nullptr) {
    window = superitem()->window_;
  } else {
    window = this->window();
  }

  if (window != nullptr) {
    added->install(window);
  }

  added->set_super(this);
  return true;
}

std::unique_ptr<MenuItem> Menu::remove_item_at(std::int32_t index) {
  if (index < 0 || index >= count_items()) {
    return nullptr;
  }

  // NewGUI: a menu bar's item leaves with its submenu, which the overflow
  // menu may have borrowed. Its menus close first; menus_ended() may then
  // have destroyed the bar or changed its items: the item is looked up
  // again by its serial (nullptr if it is gone). Not by its pointer: a
  // new item may have its address.
  if (auto* bar = dynamic_cast<MenuBar*>(this);
      bar != nullptr && bar->has_overflow()) {
    const std::uint64_t removing = item_at(index)->serial_;
    if (!bar->restore_overflow_for_change()) {
      return nullptr;
    }
    const auto found = std::ranges::find_if(
        items_, [removing](const std::unique_ptr<MenuItem>& item) {
          return item->serial_ == removing;
        });
    if (found == items_.end()) {
      return nullptr;
    }
    index = static_cast<std::int32_t>(found - items_.begin());
  }

  // NewGUI: deselected first, so that its open submenus close and go
  // back to their superitems (it was only forgotten)
  if (items_[static_cast<std::size_t>(index)].get() == selected_) {
    select_item(nullptr);
  }

  std::unique_ptr<MenuItem> item =
      std::move(items_[static_cast<std::size_t>(index)]);
  items_.erase(items_.begin() + index);

  item->uninstall();
  item->set_super(nullptr);

  invalidate_layout();
  if (window() != nullptr) {
    layout_items(0);
    invalidate();
  }

  return item;
}

bool Menu::relayout_if_needed() {
  if (!use_cached_menu_layout_) {
    use_cached_menu_layout_ = true;
    cache_font_info();
    layout_items(0);
    return true;
  }
  return false;
}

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

void Menu::cache_font_info() {
  const text::FontHeight fh = ngui::details::ViewText::height(
      own_font(), text::TextSystem::get_default());
  ascent_ = fh.ascent;
  descent_ = fh.descent;
  font_height_ = std::ceil(fh.ascent + fh.descent + fh.leading);
}

void Menu::item_marked(MenuItem* item) const {
  if (is_radio_mode()) {
    for (std::int32_t i = 0; i < count_items(); i++) {
      if (item_at(i) != item) {
        item_at(i)->set_marked(false);
      }
    }
  }

  if (is_label_from_marked() && superitem() != nullptr) {
    superitem()->set_label(item->label());
  }
}

void Menu::install(Window* target) const {
  for (std::int32_t i = 0; i < count_items(); i++) {
    item_at(i)->install(target);
  }
}

void Menu::uninstall() const {
  for (std::int32_t i = 0; i < count_items(); i++) {
    item_at(i)->uninstall();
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

void Menu::get_accessible_info(accessibility::AccessibleInfo* info) const {
  View::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::menu;
  // an open menu is called as the item it opened from
  if (info->name.empty() && superitem() != nullptr) {
    info->name = superitem()->label();
  }
  if (!is_enabled()) {
    info->states |= accessibility::AccessibleState::disabled;
  }
}

void Menu::get_accessible_items(
    std::vector<accessibility::AccessibleItem>* items) const {
  if (items == nullptr) {
    return;
  }
  for (std::int32_t i = 0; i < count_items(); i++) {
    const MenuItem* item = item_at(i);
    accessibility::AccessibleItem entry;
    entry.frame = item->frame();
    if (dynamic_cast<const SeparatorItem*>(item) != nullptr) {
      entry.info.role = accessibility::AccessibleRole::splitter;
      items->push_back(std::move(entry));
      continue;
    }
    entry.info.role = accessibility::AccessibleRole::menu_item;
    entry.info.name = item->label();
    if (item->is_marked()) {
      entry.info.states |= accessibility::AccessibleState::checked;
    }
    if (item->is_selected()) {
      entry.info.states |= accessibility::AccessibleState::selected;
    }
    if (const Menu* submenu = item->submenu()) {
      entry.info.states |= submenu->is_shown()
                               ? accessibility::AccessibleState::expanded
                               : accessibility::AccessibleState::collapsed;
    }
    if (!item->is_enabled() || !is_enabled()) {
      entry.info.states |= accessibility::AccessibleState::disabled;
    } else {
      entry.info.actions |= accessibility::AccessibleAction::click;
    }
    items->push_back(std::move(entry));
  }
}

std::expected<void, Error> Menu::perform_accessible_item_action(
    std::int32_t index, accessibility::AccessibleAction action,
    const Message& data) {
  MenuItem* item = item_at(index);
  if (item == nullptr) {
    return failure(ErrorCode::not_found, "no such item");
  }
  if (action != accessibility::AccessibleAction::click) {
    return View::perform_accessible_item_action(index, action, data);
  }
  if (!item->is_enabled() || !is_enabled() ||
      dynamic_cast<SeparatorItem*>(item) != nullptr) {
    return failure(ErrorCode::not_supported, "the item is disabled");
  }
  Window* window = root_window();
  if (window == nullptr || window->menu_tracking_ == nullptr ||
      !window->menu_tracking_->choose(item)) {
    return failure(ErrorCode::not_supported, "the menu is not open");
  }
  return {};
}

}  // namespace ngui::widgets
