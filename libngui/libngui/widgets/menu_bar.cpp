// SPDX-FileCopyrightText: 2001-2015 Haiku Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Marc Flerackers <mflerackers@androme.be>
// SPDX-FileContributor: Stefano Ceccherini <burton666@libero.it>
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/MenuBar.cpp (commit b1d497bb69),
// without archiving and scripting; the tracking is MenuTracker, which also
// steals and restores the focus.

#include <libngui/widgets/menu_bar.hpp>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/private/current_event.hpp>
#include <libngui/private/widget_window_access.hpp>
#include <libngui/private/window_menus.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/private/menu_tracker.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::widgets {

namespace {

// The items of \a menu for the system's menu bar; the id of an
// entry is its item's address, checked against the menus when chosen.
std::vector<platform::extension::SystemMenuItem> system_items_of(
    const Menu& menu) {
  std::vector<platform::extension::SystemMenuItem> items;
  for (std::int32_t index = 0; index < menu.count_items(); index++) {
    const MenuItem* item = menu.item_at(index);
    if (item == nullptr) {
      continue;
    }
    platform::extension::SystemMenuItem entry;
    entry.id = std::bit_cast<std::uintptr_t>(item);
    if (dynamic_cast<const SeparatorItem*>(item) != nullptr) {
      entry.separator = true;
      items.push_back(std::move(entry));
      continue;
    }
    entry.label = item->label();
    entry.enabled = item->is_enabled();
    entry.marked = item->is_marked();
    entry.shortcut = item->shortcut(&entry.modifiers);
    if (const Menu* submenu = item->submenu()) {
      entry.items = system_items_of(*submenu);
    }
    items.push_back(std::move(entry));
  }
  return items;
}

// The item of \a menu or its submenus with the address \a id.
MenuItem* find_system_item(Menu& menu, std::uint64_t id) {
  for (std::int32_t index = 0; index < menu.count_items(); index++) {
    MenuItem* item = menu.item_at(index);
    if (std::bit_cast<std::uintptr_t>(item) == id) {
      return item;
    }
    if (Menu* submenu = item != nullptr ? item->submenu() : nullptr) {
      if (MenuItem* found = find_system_item(*submenu, id)) {
        return found;
      }
    }
  }
  return nullptr;
}

}  // namespace

namespace {

// What the overflow menu holds for an item of the bar without a submenu:
// chosen, it invokes that item.
class OverflowProxy : public MenuItem {
 public:
  explicit OverflowProxy(MenuItem* original)
      : MenuItem(original->label(), nullptr), original_(original) {}

  std::expected<void, Error> invoke(const Message* message) override {
    return original_->invoke(message);
  }

 private:
  MenuItem* original_;
};

}  // namespace

MenuBar::MenuBar(gfx::Rect frame, std::string_view name,
                 ResizingMode resizing_mode, MenuLayout layout,
                 bool resize_to_fit)
    : Menu(frame, name, resizing_mode,
           ViewFlag::will_draw | ViewFlag::frame_events |
               ViewFlag::full_update_on_resize,
           layout, resize_to_fit) {
  init_data();
}

MenuBar::MenuBar(std::string_view name, MenuLayout layout, ViewFlags flags)
    : Menu(gfx::Rect{}, name, follow_left_top,
           flags | ViewFlag::will_draw | ViewFlag::frame_events |
               ViewFlag::supports_layout,
           layout, false) {
  init_data();
}

MenuBar::~MenuBar() {
  tracker_->stop(nullptr);
  // the submenus back to their items, which destroy them
  if (close_lent_submenus()) {
    restore_overflow();
  }
}

void MenuBar::attached_to_window() {
  window()->set_key_menu_bar(this);
  // a menu bar's dynamic items come when it is attached (a menu's before
  // it opens, in show_menu()), before Menu's hook installs their shortcuts
  add_dynamic_items();
  Menu::attached_to_window();
}

void MenuBar::set_uses_system_menu_bar(bool uses) {
  if (uses_system_menu_bar_ == uses) {
    return;
  }
  uses_system_menu_bar_ = uses;
  // back into the window, or out of it at the window's next update
  if (!uses && hidden_for_system_menu_bar_) {
    hidden_for_system_menu_bar_ = false;
    show();
  }
  if (window() != nullptr) {
    ngui::details::WidgetWindowAccess::schedule_update(*window());
  }
}

bool MenuBar::uses_system_menu_bar() const { return uses_system_menu_bar_; }

void MenuBar::detached_from_window() {
  // NewGUI: menus_ended() comes after this message (as after Haiku's
  // _MENUS_DONE_ message): it may remove the bar, which is being detached
  tracker_->stop(nullptr, true);
  // NewGUI: Haiku's window kept the pointer.
  if (window()->key_menu_bar() == this) {
    window()->set_key_menu_bar(nullptr);
  }
  // NewGUI: the submenus lent to the overflow menu go back to their items,
  // which leave the window with the bar. A stand-in there kept the window,
  // and an item added to its submenu meanwhile was installed in the window
  // the bar had left. Which items fit is decided anew in the next window.
  if (!close_lent_submenus()) {
    return;
  }
  restore_overflow();
  Menu::detached_from_window();
}

void MenuBar::draw(look::DrawContext& context) {
  (void)relayout_if_needed();

  gfx::Rect rect = bounds();
  const gfx::Color base = context.palette.get(look::ColorRole::menu_background);
  const look::ControlLook& look = this->look();

  look.draw_border(context, rect, base, BorderStyle::plain, {},
                   look::Border::bottom);
  look.draw_menu_bar_background(context, rect, base, {}, borders_);

  draw_items(context);
}

void MenuBar::mouse_down(gfx::Point where) {
  if (tracker_->is_tracking()) {
    return;
  }

  // NewGUI: the position and the buttons of the event (Haiku: GetMouse())
  const MouseButtons buttons =
      ngui::details::current_mouse_buttons(*this, MouseButton::primary);
  tracker_->start(-1, false, nullptr, convert_to_screen(where), buttons);
}

void MenuBar::frame_resized(float width, float height) {
  Menu::frame_resized(width, height);
  // which items fit is decided when the items are laid out
  use_cached_menu_layout_ = false;
  invalidate();
}

gfx::Size MenuBar::min_size() {
  gfx::Size size = Menu::min_size();
  if (layout() == MenuLayout::in_row && count_items() > 1) {
    // NewGUI: the first item and "»"; the others go into its menu
    validate_preferred_size();
    float width = 0;
    item_at(0)->get_content_size(&width, nullptr);
    const float overflow = string_width("»");
    size.w = std::min(
        size.w, std::ceil(width + overflow +
                          (2 * (item_margins().left + item_margins().right))) +
                    2);
  }
  return layout::LayoutUtils::compose_size(explicit_min_size(), size);
}

gfx::Size MenuBar::max_size() {
  const gfx::Size size = Menu::max_size();
  return layout::LayoutUtils::compose_size(
      explicit_max_size(), gfx::Size{layout::size_unlimited, size.h});
}

void MenuBar::set_border(MenuBarBorder border) { border_ = border; }

MenuBarBorder MenuBar::border() const { return border_; }

void MenuBar::set_borders(look::BorderFlags borders) {
  borders_ = borders;
  invalidate();
}

look::BorderFlags MenuBar::borders() const { return borders_; }

bool MenuBar::is_tracking() const { return tracker_->is_tracking(); }

MenuItem* MenuBar::overflow_item() {
  return has_overflow() ? overflow_item_.get() : nullptr;
}

const MenuItem* MenuBar::overflow_item() const {
  return has_overflow() ? overflow_item_.get() : nullptr;
}

bool MenuBar::has_overflow() const {
  return first_hidden_ >= 0 && overflow_item_ != nullptr;
}

std::int32_t MenuBar::visible_count() const {
  return has_overflow() ? first_hidden_ : count_items();
}

// After the items were laid out in a row: those that do not fit before
// "»" go into its menu. Left as it is while the menus are open (the
// tracking holds their items).
void MenuBar::update_overflow() {
  if (tracker_->is_tracking()) {
    return;
  }
  // NewGUI: nor while a lent submenu is open on its own (PopUpMenu::go()): its
  // popup has it, the stand-in it goes back to must stay. Decided at the next
  // drawing after it closed.
  if (lent_submenu_shown() != nullptr) {
    use_cached_menu_layout_ = false;
    return;
  }
  restore_overflow();

  const std::int32_t count = count_items();
  // the last pixel of the bar (the items' frames are inclusive, Haiku's)
  const float last = bounds().width() - 1;
  if (count == 0 || item_at(count - 1)->bounds_.x1 <= last) {
    return;
  }

  const gfx::Insets margins = item_margins();
  const float width =
      std::ceil(string_width("»") + margins.left + margins.right);
  std::int32_t first = 0;
  while (first < count && item_at(first)->bounds_.x1 + width + 1 <= last) {
    first++;
  }

  if (overflow_item_ == nullptr) {
    auto menu = std::make_unique<Menu>("»");
    overflow_item_ = std::make_unique<MenuItem>(std::move(menu));
    overflow_item_->set_super(this);
  }
  const float left = first > 0 ? item_at(first - 1)->bounds_.x1 + 1 : 0;
  overflow_item_->bounds_ = {left, 0, left + width, item_at(0)->bounds_.y1};

  // the hidden items' stand-ins, with their submenus lent
  Menu* overflow = overflow_item_->submenu();
  for (std::int32_t i = first; i < count; i++) {
    MenuItem* original = item_at(i);
    std::unique_ptr<MenuItem> proxy;
    if (original->owned_submenu_ != nullptr) {
      proxy = std::make_unique<MenuItem>(std::move(original->owned_submenu_));
      proxy->set_label(original->label());
      // items added to the submenu meanwhile install their shortcuts
      proxy->window_ = original->window_;
      // the item's own state: is_enabled() asks the submenu, which is
      // disabled with the bar only as long as the bar is
      proxy->enabled_ = original->enabled_;
    } else {
      proxy = std::make_unique<OverflowProxy>(original);
      if (!original->is_enabled()) {
        proxy->set_enabled(false);
      }
    }
    (void)overflow->add_item(std::move(proxy));
    proxied_.push_back(original);
  }
  first_hidden_ = first;
}

// The lent submenus back to their items, the overflow menu emptied.
void MenuBar::restore_overflow() {
  if (overflow_item_ == nullptr || first_hidden_ < 0) {
    return;
  }
  Menu* overflow = overflow_item_->submenu();
  for (std::size_t i = 0; i < proxied_.size(); i++) {
    MenuItem* proxy = overflow->item_at(static_cast<std::int32_t>(i));
    MenuItem* original = proxied_[i];
    if (proxy == nullptr || proxy->owned_submenu_ == nullptr) {
      continue;
    }
    Menu* submenu = proxy->owned_submenu_.get();
    original->owned_submenu_ = std::move(proxy->owned_submenu_);
    proxy->submenu_ = nullptr;
    // Menu::set_enabled() told the stand-in meanwhile
    original->enabled_ = proxy->enabled_;
    submenu->superitem_ = original;
    submenu->super_ = this;
  }
  (void)overflow->remove_items(0, overflow->count_items());
  proxied_.clear();
  first_hidden_ = -1;
}

// A submenu lent to the overflow menu that is open, nullptr if none is.
Menu* MenuBar::lent_submenu_shown() const {
  for (const MenuItem* original : proxied_) {
    if (original->submenu_ != nullptr && original->submenu_->is_shown()) {
      return original->submenu_;
    }
  }
  return nullptr;
}

// The items for the system's menu bar.
std::vector<platform::extension::SystemMenuItem> MenuBar::system_items() const {
  return system_items_of(*this);
}

// An item chosen in the system's menu bar is invoked, if it still is there.
void MenuBar::invoke_system_item(std::uint64_t id) {
  if (id == 0 || !uses_system_menu_bar()) {
    return;
  }
  if (MenuItem* item = find_system_item(*this, id);
      item != nullptr && item->is_enabled()) {
    (void)item->invoke();
  }
}

// Closes the lent submenus that are open on their own (PopUpMenu::go()), so
// that they are back in their stand-ins before restore_overflow(). Their done
// function may destroy the bar: false if it did.
bool MenuBar::close_lent_submenus() {
  const Menu* shown = lent_submenu_shown();
  if (shown == nullptr) {
    return true;
  }
  if (const Window* window = shown->window(); window != nullptr) {
    if (ngui::details::MenuTracking* tracking =
            ngui::details::WidgetWindowAccess::menu_tracking(*window);
        tracking != nullptr) {
      const std::weak_ptr<bool> alive = tracker_->alive();
      tracking->cancel_tracking();
      if (alive.expired()) {
        return false;
      }
    }
  }
  while (Menu* still_shown = lent_submenu_shown()) {
    still_shown->hide_menu();
  }
  return true;
}

// Before items leave the bar: the lent submenus go back to their items;
// open menus close first, their tracking holds the overflow menu's items.
// Closing them calls menus_ended(), which may destroy the bar or change its
// items: false if the bar is gone.
bool MenuBar::restore_overflow_for_change() {
  if (!has_overflow()) {
    return true;
  }
  if (tracker_->is_tracking()) {
    const std::weak_ptr<bool> alive = tracker_->alive();
    tracker_->stop(nullptr);
    if (alive.expired()) {
      return false;
    }
  }
  if (!close_lent_submenus()) {
    return false;
  }
  // menus_ended() or a pop-up menu's done function opened the menus again:
  // closed once more, with menus_ended() as a message after this one, so
  // that it cannot open them before the items have left
  if (tracker_->is_tracking()) {
    const std::weak_ptr<bool> alive = tracker_->alive();
    tracker_->stop(nullptr, true);
    if (alive.expired()) {
      return false;
    }
  }
  restore_overflow();
  return true;
}

bool MenuBar::items_leaving() { return restore_overflow_for_change(); }

// NewGUI: a menu bar in a row puts what does not fit into "»"
void MenuBar::items_laid_out() {
  if (layout_ == MenuLayout::in_row) {
    update_overflow();
  }
}

std::int32_t MenuBar::shown_item_count() const { return visible_count(); }

const MenuItem* MenuBar::trailing_item() const { return overflow_item(); }

MenuItem* MenuBar::trailing_item() { return overflow_item(); }

// NewGUI: the overflow menu as the bar's items are now
void MenuBar::submenu_opening(MenuItem* item) {
  if (item == overflow_item_.get()) {
    sync_overflow();
  }
}

// The stand-ins as their items are now, before the overflow menu opens.
void MenuBar::sync_overflow() {
  if (!has_overflow()) {
    return;
  }
  Menu* overflow = overflow_item_->submenu();
  for (std::size_t i = 0; i < proxied_.size(); i++) {
    MenuItem* proxy = overflow->item_at(static_cast<std::int32_t>(i));
    const MenuItem* original = proxied_[i];
    if (proxy == nullptr) {
      continue;
    }
    if (proxy->label() != original->label()) {
      proxy->set_label(original->label());
    }
    if (proxy->is_enabled() != original->is_enabled()) {
      proxy->set_enabled(original->is_enabled());
    }
    if (proxy->is_marked() != original->is_marked()) {
      proxy->set_marked(original->is_marked());
    }
  }
}

void MenuBar::start_menu_bar(std::int32_t menu_index, bool sticky,
                             gfx::Rect* special_rect) {
  if (tracker_->is_tracking() || window() == nullptr) {
    return;
  }

  // NewGUI: the mouse position of the current event, if it has one (Haiku:
  // mouse()); the keyboard starts without.
  const Message* current = window()->current_message();
  std::optional<gfx::Point> screen;
  if (current != nullptr && current->has_point("where")) {
    screen = convert_to_screen(
        convert_from_window(current->get_point("where", {0, 0})));
  }
  tracker_->start(
      menu_index, sticky, special_rect, screen,
      current != nullptr ? mouse_buttons_of(*current) : MouseButtons{});
}

void MenuBar::init_data() {
  const float font_size =
      text::TextSystem::get_default().font_size(text::FontRole::plain);
  const float lr = font_size * 2.0F / 3.0F;
  const float tb = font_size / 6.0F;
  set_item_margins(lr, tb, lr, tb);

  borders_ = look::all_borders;
  tracker_ = std::make_unique<details::MenuTracker>(this);
}

void MenuBar::get_accessible_info(accessibility::AccessibleInfo* info) const {
  Menu::get_accessible_info(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::menu_bar;
}

std::expected<void, Error> MenuBar::perform_accessible_item_action(
    std::int32_t index, accessibility::AccessibleAction action,
    const Message& data) {
  if (action != accessibility::AccessibleAction::click ||
      tracker_->is_tracking()) {
    return Menu::perform_accessible_item_action(index, action, data);
  }
  const MenuItem* item = item_at(index);
  if (item == nullptr) {
    return failure(ErrorCode::not_found, "no such item");
  }
  if (!item->is_enabled() || !is_enabled()) {
    return failure(ErrorCode::not_supported, "the item is disabled");
  }
  // as the keyboard opens it
  start_menu_bar(index, true);
  return {};
}

}  // namespace ngui::widgets
