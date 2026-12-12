/*
 * Copyright 2001-2015, Haiku Inc. All rights reserved.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: src/kits/interface/MenuBar.cpp (commit b1d497bb69),
 * without archiving and scripting; the tracking is MenuTracker (see
 * MenuBar.h); MenuTracker steals and restores the focus.
 *
 * Authors (Haiku):
 *      Marc Flerackers (mflerackers@androme.be)
 *      Stefano Ceccherini (burton666@libero.it)
 *      Stephan Aßmus <superstippi@gmx.de>
 */

#include <libngui/widgets/menu_bar.hpp>

#include <algorithm>
#include <cmath>
#include <expected>
#include <optional>

#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/window.hpp>

#include <libngui/widgets/private/menu_tracker.hpp>

namespace ngui::widgets {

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
                 BResizingMode resizing_mode, MenuLayout layout,
                 bool resize_to_fit)
    : Menu(frame, name, resizing_mode,
           BViewFlag::WillDraw | BViewFlag::FrameEvents |
               BViewFlag::FullUpdateOnResize,
           layout, resize_to_fit) {
  _InitData();
}

MenuBar::MenuBar(std::string_view name, MenuLayout layout, BViewFlags flags)
    : Menu(gfx::Rect{}, name, kFollowLeftTop,
           flags | BViewFlag::WillDraw | BViewFlag::FrameEvents |
               BViewFlag::SupportsLayout,
           layout, false) {
  _InitData();
}

MenuBar::~MenuBar() {
  tracker_->stop(nullptr);
  // the submenus back to their items, which destroy them
  restore_overflow();
}

void MenuBar::AttachedToWindow() {
  Window()->SetKeyMenuBar(this);
  Menu::AttachedToWindow();
}

void MenuBar::set_uses_system_menu_bar(bool uses) {
  if (uses_system_menu_bar_ == uses) {
    return;
  }
  uses_system_menu_bar_ = uses;
  // back into the window, or out of it at the window's next update
  if (!uses && hidden_for_system_menu_bar_) {
    hidden_for_system_menu_bar_ = false;
    Show();
  }
  if (Window() != nullptr) {
    Window()->_ScheduleUpdate();
  }
}

bool MenuBar::uses_system_menu_bar() const { return uses_system_menu_bar_; }

void MenuBar::DetachedFromWindow() {
  // NewGUI: MenusEnded() comes after this message (as after Haiku's
  // _MENUS_DONE_ message): it may remove the bar, which is being detached
  tracker_->stop(nullptr, true);
  // NewGUI: Haiku's window kept the pointer.
  if (Window()->KeyMenuBar() == this) {
    Window()->SetKeyMenuBar(nullptr);
  }
  Menu::DetachedFromWindow();
}

void MenuBar::Draw(look::DrawContext& context) {
  (void)relayout_if_needed();

  gfx::Rect rect = Bounds();
  const gfx::Color base = context.palette.get(look::ColorRole::menu_background);
  const look::ControlLook& look = Look();

  look.draw_border(context, rect, base, BBorderStyle::Plain, {},
                   look::Border::bottom);
  look.draw_menu_bar_background(context, rect, base, {}, borders_);

  draw_items(context);
}

void MenuBar::MouseDown(gfx::Point where) {
  if (tracker_->is_tracking()) {
    return;
  }

  // NewGUI: the position and the buttons of the event (Haiku: GetMouse())
  const Message* current =
      Window() != nullptr ? Window()->current_message() : nullptr;
  const auto buttons = static_cast<std::uint32_t>(
      current != nullptr ? current->get_int32("buttons", 1) : 1);
  tracker_->start(-1, false, false, nullptr, ConvertToScreen(where), buttons);
}

void MenuBar::FrameResized(float width, float height) {
  Menu::FrameResized(width, height);
  // which items fit is decided when the items are laid out
  use_cached_menu_layout_ = false;
  Invalidate();
}

gfx::Size MenuBar::MinSize() {
  gfx::Size size = Menu::MinSize();
  if (Layout() == MenuLayout::in_row && count_items() > 1) {
    // NewGUI: the first item and "»"; the others go into its menu
    validate_preferred_size();
    float width = 0;
    item_at(0)->get_content_size(&width, nullptr);
    const float overflow = StringWidth("»");
    size.w = std::min(
        size.w, std::ceil(width + overflow + 2 * (pad_.x0 + pad_.x1)) + 2);
  }
  return layout::LayoutUtils::compose_size(ExplicitMinSize(), size);
}

gfx::Size MenuBar::MaxSize() {
  gfx::Size size = Menu::MaxSize();
  return layout::LayoutUtils::compose_size(
      ExplicitMaxSize(), gfx::Size{layout::size_unlimited, size.h});
}

void MenuBar::set_border(MenuBarBorder border) { border_ = border; }

MenuBarBorder MenuBar::border() const { return border_; }

void MenuBar::set_borders(look::BorderFlags borders) {
  borders_ = borders;
  Invalidate();
}

look::BorderFlags MenuBar::borders() const { return borders_; }

bool MenuBar::is_tracking() const { return tracker_->is_tracking(); }

MenuItem* MenuBar::overflow_item() const {
  return has_overflow() ? overflow_item_.get() : nullptr;
}

// #pragma mark - overflow (NewGUI)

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
  restore_overflow();

  const std::int32_t count = count_items();
  // the last pixel of the bar (the items' frames are inclusive, Haiku's)
  const float last = Bounds().width() - 1;
  if (count == 0 || item_at(count - 1)->bounds_.x1 <= last) {
    return;
  }

  const float width = std::ceil(StringWidth("»") + pad_.x0 + pad_.x1);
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
    } else {
      proxy = std::make_unique<OverflowProxy>(original);
    }
    if (!original->is_enabled()) {
      proxy->set_enabled(false);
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
    submenu->superitem_ = original;
    submenu->super_ = this;
  }
  (void)overflow->remove_items(0, overflow->count_items());
  proxied_.clear();
  first_hidden_ = -1;
}

// Before items leave the bar: the lent submenus go back to their items;
// open menus close first, their tracking holds the overflow menu's items.
// Closing them calls MenusEnded(), which may destroy the bar or change its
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
  restore_overflow();
  return true;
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
                             bool show_menu, gfx::Rect* special_rect) {
  if (tracker_->is_tracking() || Window() == nullptr) {
    return;
  }

  // NewGUI: the mouse position of the current event, if it has one (Haiku:
  // GetMouse()); the keyboard starts without.
  const Message* current = Window()->current_message();
  std::optional<gfx::Point> screen;
  if (current != nullptr && current->has_point("where")) {
    screen =
        ConvertToScreen(ConvertFromWindow(current->get_point("where", {0, 0})));
  }
  tracker_->start(
      menu_index, sticky, show_menu, special_rect, screen,
      static_cast<std::uint32_t>(
          current != nullptr ? current->get_int32("buttons", 0) : 0));
}

void MenuBar::_InitData() {
  const float font_size =
      text::TextSystem::get_default().font_size(text::FontRole::plain);
  float lr = font_size * 2.0f / 3.0f, tb = font_size / 6.0f;
  set_item_margins(lr, tb, lr, tb);

  borders_ = look::all_borders;
  tracker_ = std::make_unique<details::MenuTracker>(this);
}

// #pragma mark - accessibility

void MenuBar::GetAccessibleInfo(accessibility::AccessibleInfo* info) const {
  Menu::GetAccessibleInfo(info);
  if (info == nullptr) {
    return;
  }
  info->role = accessibility::AccessibleRole::menu_bar;
}

std::expected<void, Error> MenuBar::PerformAccessibleItemAction(
    std::int32_t index, accessibility::AccessibleAction action,
    const Message& data) {
  if (action != accessibility::AccessibleAction::click ||
      tracker_->is_tracking()) {
    return Menu::PerformAccessibleItemAction(index, action, data);
  }
  const MenuItem* item = item_at(index);
  if (item == nullptr) {
    return failure(ErrorCode::not_found, "no such item");
  }
  if (!item->is_enabled() || !is_enabled()) {
    return failure(ErrorCode::not_supported, "the item is disabled");
  }
  // as the keyboard opens it
  start_menu_bar(index, true, true);
  return {};
}

}  // namespace ngui::widgets
