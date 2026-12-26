// SPDX-FileCopyrightText: 2001-2025 Haiku, Inc. All rights reserved.
// SPDX-FileCopyrightText: 2026 The NewGUI Authors
// SPDX-FileContributor: Stephan Aßmus <superstippi@gmx.de>
// SPDX-FileContributor: Stefano Ceccherini <stefano.ceccherini@gmail.com>
// SPDX-FileContributor: Marc Flerackers <mflerackers@androme.be>
//
// SPDX-License-Identifier: MIT

// Ported from Haiku: src/kits/interface/MenuBar.cpp (_Track(),
// _StealFocus(), _RestoreFocus()) and Menu.cpp (_Track(),
// _UpdateStateOpenSelect(), _UpdateNavigationArea(), _UpdateStateClose(),
// KeyDown(), _SelectNextItem(), _NextItem()), commit b1d497bb69. NewGUI:
// - One object follows the mouse for the bar and all its open menus, on
//   the window's thread: each mouse event (in screen coordinates) is
//   evaluated as Haiku's polling loops would evaluate it, at the level of
//   the deepest open menu under the mouse, else at the bar's.
// - The close rules (sticky mode, choosing on release) are applied when
//   the buttons change, as Haiku's loops did after waiting for a change.
// - Submenus open at once (Haiku's kOpenSubmenuDelay is 0); while the
//   mouse rests in a navigation area, a tick re-evaluates it after Haiku's
//   timeout of one second (on Clock::get_default()).
// - The keys go to the deepest open menu, else to the bar (Haiku's
//   app_server gave them to the frontmost menu window): BMenu::KeyDown()
//   is evaluated here. While the keyboard navigates (Haiku's
//   MENU_STATE_KEY_TO_SUBMENU), the mouse outside the menus does not
//   deselect; the mouse over an item takes over again.
// - Enter, Space and a trigger open the submenu of an item that has one,
//   with its first item selected, instead of invoking the item and
//   closing (Haiku); a disabled item's trigger does nothing; triggers
//   ignore the case of ASCII letters.
// - next_item() also reaches the last item when none is selected.
// - Page Up and Page Down scroll a menu that has scrollers by a page
//   (scroll_page()); no obscure_cursor().
// - A stand-alone pop-up menu (Haiku's BPopUpMenu::_StartTrack() and
//   BMenu::Track()) is the root instead of a bar: outside all menus the
//   root's rules of BMenu::_Track() apply. Released within the click time
//   it stays open (Haiku tracked it a second time, sticky); its window's
//   menus_beginning() and menus_ended() are not called, as in Haiku.
// - A pop-up menu that has a supermenu (a MenuField's menu opened with
//   go()) is tracked as the root: the tracking does not climb into its
//   supermenu nor select there (Haiku's BMenu::_Track() gave the tracking
//   back to the supermenu as soon as the mouse left the menu, which ended
//   such a go() at once).
// - A MenuField's bar always tracks its one item, wherever the mouse is
//   (Haiku's _BMCMenuBar_ case of BMenuBar::_Track()); the field is
//   redrawn when tracking starts and ends (Haiku: BMenuField::_MenuTask()).

#include <libngui/widgets/private/menu_tracker.hpp>

#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/private/foundation/utf8_text.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/private/widget_window_access.hpp>
#include <libngui/private/window_menus.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/private/click_speed.hpp>
#include <libngui/widgets/private/menu_field_bar.hpp>
#include <libngui/widgets/private/menu_private.hpp>
#include <libngui/widgets/private/tool_tip_popup.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

namespace ngui::widgets::details {

using namespace std::chrono_literals;

namespace {

constexpr Clock::Time navigation_area_timeout = 1s;
constexpr float nav_area_threshold = 8;
// While the mouse is over a scroller, a step every 5 ms (Haiku's
// snooze(5000) in BMenuWindow::_Scroll())
constexpr Clock::Time scroll_interval = 5ms;

// \a menu on the screen, as Haiku's ConvertToScreen(Bounds()).
gfx::Rect screen_bounds(const View* menu) {
  const gfx::Rect bounds = menu->bounds();
  const gfx::Point origin = menu->convert_to_screen({bounds.x0, bounds.y0});
  return gfx::Rect::from_size(origin, bounds.size());
}

// The first character of \a bytes, as Haiku's BUnicodeChar::FromUTF8(), in
// lower case for ASCII letters (the case of the triggers).
std::uint32_t trigger_of(std::string_view bytes) {
  if (bytes.empty()) {
    return 0;
  }
  // 0, no trigger, for bytes that are no UTF-8
  const std::uint32_t c = ngui::details::utf8_character_at(bytes, 0).code_point;
  return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c;
}

}  // namespace

MenuTracker::MenuTracker(widgets::Menu* root)
    : root_(root), bar_(dynamic_cast<widgets::MenuBar*>(root)) {}

MenuTracker::~MenuTracker() { stop(nullptr); }

bool MenuTracker::is_tracking() const { return tracking_; }

std::weak_ptr<bool> MenuTracker::alive() const { return alive_; }

void MenuTracker::start(std::int32_t menu_index, bool sticky,
                        const gfx::Rect* special_rect,
                        std::optional<gfx::Point> screen,
                        MouseButtons buttons) {
  Window* window = bar_ != nullptr ? bar_->window() : nullptr;
  if (tracking_ || window == nullptr ||
      ngui::details::WidgetWindowAccess::menu_tracking(*window) != nullptr) {
    return;
  }

  // NewGUI: the window's hook may build its menus anew: remove or destroy the
  // bar, and with it this tracker, or open menus itself. Nothing of the bar
  // is tracked then; where the hook opened none of its menus, the window
  // still gets its menus_ended(), last, since that may destroy the bar too.
  const std::weak_ptr<bool> alive = alive_;
  window->menus_beginning();
  if (alive.expired()) {
    window->menus_ended();
    return;
  }
  if (tracking_) {
    return;
  }
  if (bar_->window() != window ||
      ngui::details::WidgetWindowAccess::menu_tracking(*window) != nullptr) {
    window->menus_ended();
    return;
  }

  auto_invoke_ = true;
  done_ = nullptr;
  click_end_.reset();
  begin(window, sticky, special_rect, screen, buttons);
  if (alive.expired() || !tracking_) {
    return;
  }

  if (menu_index != -1) {
    // NewGUI: an item in the overflow menu opens that, with its
    // stand-in selected
    if (bar_->has_overflow() && menu_index >= bar_->first_hidden_) {
      if (!select_item(bar_, bar_->overflow_item_.get())) {
        return;
      }
      widgets::Menu* overflow = bar_->overflow_item_->submenu();
      if (!select_item(overflow,
                       overflow->item_at(menu_index - bar_->first_hidden_))) {
        return;
      }
    } else if (!select_item(bar_, bar_->item_at(menu_index))) {
      return;
    }
  }

  invalidate_field();

  if (mouse_known_) {
    evaluate(false);
    if (alive.expired()) {
      return;
    }
  }
  check_tracking_hook();
}

bool MenuTracker::start_pop_up(Window* window, bool sticky,
                               const gfx::Rect* click_to_open,
                               std::optional<gfx::Point> screen,
                               MouseButtons buttons, bool auto_invoke,
                               std::function<void(widgets::MenuItem*)> done) {
  if (tracking_ || bar_ != nullptr || window == nullptr ||
      ngui::details::WidgetWindowAccess::menu_tracking(*window) != nullptr) {
    return false;
  }

  // Show the menu's window
  const std::weak_ptr<bool> alive = alive_;
  if (!root_->show_menu(false, window)) {
    return false;
  }
  // a hook of the menu being attached may have destroyed it (ADR-150)
  if (alive.expired()) {
    return true;
  }

  auto_invoke_ = auto_invoke;
  done_ = std::move(done);
  // Determine when mouse-down-up will be taken as a 'press',
  // rather than a 'click'
  click_end_ = Clock::get_default().now() + click_speed;
  begin(window, sticky, click_to_open, screen, buttons);

  if (mouse_known_) {
    evaluate(false);
    if (alive.expired()) {
      return true;
    }
  }
  check_tracking_hook();
  return true;
}

void MenuTracker::begin(Window* window, bool sticky,
                        const gfx::Rect* special_rect,
                        std::optional<gfx::Point> screen,
                        MouseButtons buttons) {
  tracking_ = true;
  window_ = window;
  // the bar is complete now (in the constructor it was a MenuBar only)
  field_bar_ = dynamic_cast<MenuFieldBar*>(bar_) != nullptr;
  levels_.clear();
  sticky_ = false;
  key_navigation_ = false;
  mouse_known_ = screen.has_value();
  where_ = screen.value_or(gfx::Point{0, 0});
  buttons_ = buttons;
  if (special_rect != nullptr) {
    extra_rect_ = *special_rect;
  } else {
    extra_rect_.reset();
  }

  ngui::details::WidgetWindowAccess::set_menu_tracking(*window, this);
  // NewGUI: a tooltip closes when menus open (Haiku's stayed until the
  // mouse moved).
  if (widgets::details::ToolTipPopup* tip =
          ngui::details::WidgetWindowAccess::tool_tip(*window);
      tip != nullptr) {
    tip->close();
  }
  set_sticky(sticky);
}

void MenuTracker::tick() {
  const std::weak_ptr<bool> alive = alive_;
  if (tracking_ && mouse_known_) {
    evaluate(false);
  }
  if (alive.expired()) {
    return;
  }
  check_tracking_hook();
}

void MenuTracker::poll_hook() { check_tracking_hook(); }

// Haiku's _CustomTrackingWantsToQuit(), asked in every round of the
// deepest open menu's _Track(): here after every event, and every 50 ms
// while that menu has a hook.
void MenuTracker::check_tracking_hook() {
  if (!tracking_) {
    hook_ticker_.reset();
    return;
  }
  widgets::Menu* menu = deepest_shown_menu();
  if (menu == nullptr) {
    menu = bar_;
  }
  if (menu == nullptr || !menu->tracking_hook_) {
    hook_ticker_.reset();
    return;
  }
  // The hook may close the menus, destroy the bar or the pop-up menu, and
  // this tracker with it, or set another hook: a copy runs, and nothing of
  // this is touched before that is known.
  const widgets::Menu::TrackingHook hook = menu->tracking_hook_;
  const std::weak_ptr<bool> alive = alive_;
  const bool wants_to_quit = hook(menu);
  if (alive.expired()) {
    return;
  }
  if (!tracking_) {
    hook_ticker_.reset();
    return;
  }
  if (wants_to_quit) {
    stop(nullptr);
    return;
  }
  if (hook_ticker_ == nullptr && window_ != nullptr) {
    hook_ticker_ = std::make_unique<MessageRunner>(
        Messenger(window_), Message(ngui::details::menu_tracker_hook_tick),
        50ms);
  }
}

void MenuTracker::track_wheel(float delta_y, bool shift) {
  // Haiku's BMenu::MessageReceived(B_MOUSE_WHEEL_CHANGED) of the menu
  // under the mouse
  if (!tracking_ || !mouse_known_ || delta_y == 0) {
    return;
  }

  for (widgets::Menu* menu = deepest_shown_menu();
       menu != nullptr && menu != bar_; menu = outer(menu)) {
    MenuFrame* frame = frame_of(menu);
    if (frame == nullptr || !screen_bounds(frame).contains(where_)) {
      continue;
    }

    float large_step = 0.0F;
    float small_step = 0.0F;
    frame->get_steps(&small_step, &large_step);

    // pressing the shift key scrolls faster
    if (shift) {
      delta_y *= large_step;
    } else {
      delta_y *= small_step;
    }

    (void)frame->try_scroll_by(delta_y);
    return;
  }
}

void MenuTracker::stop(widgets::MenuItem* chosen, bool ended_later) {
  if (!tracking_) {
    return;
  }

  tracking_ = false;
  ticker_.reset();
  hook_ticker_.reset();
  Window* window = window_;

  if (bar_ != nullptr) {
    if (bar_->selected_ != nullptr) {
      bar_->select_item(nullptr);
    }
    // NewGUI: which items fit is left alone while the menus are open;
    // laid out anew at the next drawing (after the chosen item, maybe
    // a stand-in of the overflow menu, was invoked)
    bar_->use_cached_menu_layout_ = false;
    bar_->invalidate();
  } else {
    // deselects, closes the submenus and gives the menu back
    root_->hide_menu();
  }
  if (window != nullptr &&
      ngui::details::WidgetWindowAccess::menu_tracking(*window) == this) {
    ngui::details::WidgetWindowAccess::set_menu_tracking(*window, nullptr);
  }

  // An override of the item's invoke(), and the focus that goes back through
  // make_focus(), may destroy the bar and with it this tracker (ADR-150); the
  // menus have ended all the same.
  const bool ended = window != nullptr && bar_ != nullptr;
  const std::weak_ptr<bool> alive = alive_;
  levels_.clear();
  extra_rect_.reset();
  key_navigation_ = false;
  click_end_.reset();
  const std::function<void(widgets::MenuItem*)> done = std::move(done_);
  done_ = nullptr;

  if (chosen != nullptr && auto_invoke_) {
    // NewGUI: the items of a pop-up menu are not installed; without a
    // target they go to the window (Haiku: to the menu's own window)
    if (bar_ == nullptr && !chosen->messenger().is_valid() &&
        window != nullptr) {
      chosen->set_target(Messenger(window));
    }
    (void)chosen->invoke();
  }

  if (!alive.expired()) {
    restore_focus();
  }
  if (!alive.expired()) {
    sticky_ = false;
    invalidate_field();
  }

  // NewGUI: the hooks come last: a pop-up menu's done and the window's
  // menus_ended() may destroy the menu and with it this tracker (Haiku's
  // tracking thread outlived them). Nothing after them touches this; who
  // calls stop() checks alive_ before going on.
  if (done) {
    done(chosen);
  }
  if (ended && ended_later) {
    (void)window->post_message(platform::extension::system_menus_ended);
  } else if (ended) {
    window->menus_ended();
  }
}

// Whether \a menu is one this tracking has open: its root, or a shown menu
// that was opened from it.
bool MenuTracker::has_open(const widgets::Menu* menu) const {
  for (const widgets::Menu* level = menu; level != nullptr;
       level = outer(level)) {
    if (level == root_) {
      return true;
    }
    if (!level->is_shown()) {
      return false;
    }
  }
  return false;
}

bool MenuTracker::choose(widgets::MenuItem* item) {
  // NewGUI: not an item of another menu, say one that is a plain view of the
  // window: it would end these menus with an item that is none of theirs
  if (!tracking_ || item == nullptr || !has_open(item->menu())) {
    return false;
  }
  if (!item->is_enabled()) {
    return true;
  }
  if (item->submenu() != nullptr) {
    item->menu()->select_item(item, true, true);
    return true;
  }
  stop(item);
  return true;
}

void MenuTracker::track_mouse(std::uint32_t /* what*/, gfx::Point screen,
                              MouseButtons buttons) {
  if (!tracking_) {
    return;
  }

  const bool changed = buttons != buttons_;
  mouse_known_ = true;
  where_ = screen;
  buttons_ = buttons;
  const std::weak_ptr<bool> alive = alive_;
  evaluate(changed);
  if (alive.expired()) {
    return;
  }
  check_tracking_hook();
}

bool MenuTracker::track_key(std::uint32_t what, std::string_view bytes) {
  if (!tracking_) {
    return false;
  }

  if (what == msg_key_down && !bytes.empty()) {
    widgets::Menu* menu = deepest_shown_menu();
    if (menu == nullptr) {
      menu = bar_;
    }
    const std::weak_ptr<bool> alive = alive_;
    if (menu != nullptr) {
      key_down(menu, bytes[0], bytes);
    }
    if (alive.expired()) {
      return true;
    }
    check_tracking_hook();
  }

  // The keys belong to the menus while they are open.
  return true;
}

void MenuTracker::cancel_tracking() { stop(nullptr); }

void MenuTracker::view_detached(View* view) {
  if (view == prev_focus_) {
    prev_focus_ = nullptr;
  }
}

widgets::Menu* MenuTracker::deepest_shown_menu() const {
  widgets::Menu* menu = root_;
  if (bar_ == nullptr && !root_->is_shown()) {
    return nullptr;
  }
  while (menu->selected_ != nullptr && menu->selected_->submenu() != nullptr &&
         menu->selected_->submenu()->is_shown()) {
    menu = menu->selected_->submenu();
  }
  return menu == bar_ ? nullptr : menu;
}

// NewGUI: the menu that \a menu was opened from in this tracking, none for
// the root: a pop-up menu that has a supermenu (a MenuField's menu opened
// with go()) is tracked on its own, its supermenu is left alone.
widgets::Menu* MenuTracker::outer(widgets::Menu* menu) const {
  return menu == root_ ? nullptr : menu->supermenu();
}

const widgets::Menu* MenuTracker::outer(const widgets::Menu* menu) const {
  return menu == root_ ? nullptr : menu->supermenu();
}

bool MenuTracker::on_screen(const widgets::Menu* menu, gfx::Point screen) {
  return screen_bounds(menu).contains(screen);
}

void MenuTracker::evaluate(bool buttons_changed) {
  const std::weak_ptr<bool> alive = alive_;
  // Haiku's CheckForScrolling() at the top of BMenu::_Track(): over an
  // enabled scroller of the menu under the mouse, the menu scrolls, and
  // again after a while as long as the mouse stays there.
  widgets::Menu* deepest = deepest_shown_menu();
  if (scroll_menu_under_mouse(deepest)) {
    return;
  }

  // The order of the checks is Haiku's: first the open submenus, deepest
  // first, then the bar.
  widgets::Menu* level = nullptr;
  for (widgets::Menu* menu = deepest; menu != nullptr && menu != bar_;
       menu = outer(menu)) {
    if (on_screen(menu, where_)) {
      level = menu;
      break;
    }
  }

  widgets::MenuItem* item = nullptr;
  if (level != nullptr) {
    item = hover_menu(level);
  } else if (bar_ == nullptr) {
    // Haiku's BMenu::_Track() of the root: mouse pointer outside menu:
    // if there's no other submenu opened, deselect the current
    // selected item
    if (deepest != nullptr && !key_navigation_ &&
        deepest->selected_ != nullptr &&
        (deepest->selected_->submenu() == nullptr ||
         !deepest->selected_->submenu()->is_shown())) {
      deepest->select_item(nullptr);
    }
  } else {
    item = hover_bar(deepest);
  }

  if (alive.expired() || !tracking_ || !buttons_changed) {
    return;
  }

  if (level == nullptr && bar_ == nullptr) {
    level = root_;
  }

  if (level != nullptr) {
    update_state_close(level, item);
  } else {
    update_bar_state_close(item);
  }
}

// Haiku's CheckForScrolling(): scrolls the menu under the mouse if it is
// over an enabled scroller; true if it scrolled.
bool MenuTracker::scroll_menu_under_mouse(widgets::Menu* deepest) {
  for (widgets::Menu* menu = deepest; menu != nullptr && menu != bar_;
       menu = outer(menu)) {
    MenuFrame* frame = frame_of(menu);
    if (frame == nullptr) {
      continue;
    }
    if (frame->check_for_scrolling(where_)) {
      schedule_tick(Clock::get_default().now() + scroll_interval);
      return true;
    }
    if (screen_bounds(frame).contains(where_)) {
      break;
    }
  }
  return false;
}

// The mouse over the open menu \a level: selects the item under it; returns
// that item.
widgets::MenuItem* MenuTracker::hover_menu(widgets::Menu* level) {
  widgets::MenuItem* item =
      level->hit_test_items(level->convert_from_screen(where_));
  if (item != nullptr) {
    key_navigation_ = false;
    update_state_open_select(level, item, where_);
  } else if (!key_navigation_ && level->selected_ != nullptr &&
             (level->selected_->submenu() == nullptr ||
              !level->selected_->submenu()->is_shown())) {
    // over a separator: as outside the menu
    level->select_item(nullptr);
  }
  return item;
}

// The mouse outside the open menus, with a bar: selects the bar's item under
// it; returns that item.
widgets::MenuItem* MenuTracker::hover_bar(widgets::Menu* deepest) {
  widgets::MenuItem* item = nullptr;
  const gfx::Point local = bar_->convert_from_screen(where_);
  const bool over_bar = bar_->bounds().contains(local);
  if (field_bar_) {
    item = bar_->item_at(0);
  } else {
    item = over_bar ? bar_->hit_test_items(local) : nullptr;
  }

  // Mouse pointer outside the menus: if there's no other submenu
  // opened, the deepest menu deselects its item.
  if (deepest != nullptr && !over_bar && !key_navigation_ &&
      deepest->selected_ != nullptr &&
      (deepest->selected_->submenu() == nullptr ||
       !deepest->selected_->submenu()->is_shown())) {
    if (!select_item(deepest, nullptr)) {
      return nullptr;
    }
  }

  if (item != nullptr) {
    if (!field_bar_) {
      key_navigation_ = false;
    }
    bar_->select_item(item);
  } else if (bar_->selected_ != nullptr && !sticky_ && over_bar) {
    bar_->select_item(nullptr);
  }
  return item;
}

// Haiku's BMenu::_UpdateStateClose(): the buttons changed over \a level (or
// outside a stand-alone root).
void MenuTracker::update_state_close(widgets::Menu* level,
                                     widgets::MenuItem* item) {
  if (!buttons_.is_empty() && sticky_) {
    if (item == nullptr) {
      stop(nullptr);
      return;
    }
    set_sticky(false);
  } else if (buttons_.is_empty() && !sticky_) {
    if (click_end_.has_value() && Clock::get_default().now() <= *click_end_) {
      // If it was a click, keep the menu open and tracking
      // (Haiku: BPopUpMenu::_StartTrack())
      click_end_.reset();
      set_sticky(true);
    } else if (extra_rect_.has_value() && extra_rect_->contains(where_)) {
      extra_rect_.reset();
      set_sticky(true);
    } else {
      if (item != level->selected_) {
        if (!select_item(level, item, false)) {
          return;
        }
      }
      stop(item);
      return;
    }
  }
}

// Haiku's BMenuBar::_Track(): the buttons changed outside the open menus.
void MenuTracker::update_bar_state_close(widgets::MenuItem* item) {
  if (!buttons_.is_empty() && sticky_) {
    if (item == nullptr ||
        (item->submenu() != nullptr && item->submenu()->is_shown())) {
      // clicked outside the menu bar or on item with already
      // open sub menu
      stop(nullptr);
      return;
    }
    set_sticky(false);
  } else if (buttons_.is_empty() && !sticky_) {
    widgets::MenuItem* selected = bar_->selected_;
    if ((selected != nullptr && selected->submenu() == nullptr) ||
        item == nullptr) {
      // clicked on an item without a submenu or clicked and
      // released the mouse button outside the menu bar
      stop(selected);
      return;
    }
    set_sticky(true);
  }
}

void MenuTracker::set_sticky(bool sticky) {
  // Haiku's BMenu::_SetStickyMode(), for the whole hierarchy at once.
  if (sticky_ == sticky) {
    return;
  }

  sticky_ = sticky;
  if (sticky) {
    // If we are switching to sticky mode,
    // steal the focus from the current focus view
    // (needed to handle keyboard navigation)
    steal_focus();
  }
}

void MenuTracker::steal_focus() {
  // We already stole the focus, don't do anything
  if (focus_stolen_) {
    return;
  }

  Window* window = bar_ != nullptr ? bar_->window() : nullptr;
  if (window == nullptr) {
    return;
  }

  View* focus_view = window->current_focus();
  prev_focus_ =
      (focus_view != nullptr && focus_view != bar_) ? focus_view : nullptr;
  focus_stolen_ = true;
  bar_->make_focus();
}

void MenuTracker::restore_focus() {
  if (bar_ != nullptr && bar_->window() != nullptr && focus_stolen_) {
    focus_stolen_ = false;
    // the last use of this tracker: the hook may destroy it
    if (View* view = std::exchange(prev_focus_, nullptr); view != nullptr) {
      view->make_focus();
    } else if (bar_->is_focus()) {
      bar_->make_focus(false);
    }
    return;
  }
  prev_focus_ = nullptr;
  focus_stolen_ = false;
}

void MenuTracker::key_down(widgets::Menu* menu, char key,
                           std::string_view bytes) {
  // Haiku's BMenu::KeyDown() of the menu that has the keys.

  // turn on sticky mode on nav key press
  switch (key) {
    case keys::up_arrow:
    case keys::down_arrow:
    case keys::left_arrow:
    case keys::right_arrow:
    case keys::home:
    case keys::end:
    case keys::page_up:
    case keys::page_down: {
      key_navigation_ = true;
      // the focus moves to the bar: a hook that may end the menus
      const std::weak_ptr<bool> alive = alive_;
      const ngui::details::ViewWatch watch(menu);
      set_sticky(true);
      if (alive.expired() || !tracking_ || watch.destroyed()) {
        return;
      }
      break;
    }
    default:
      break;
  }

  switch (key) {
    case keys::up_arrow:
    case keys::down_arrow:
      if (menu->layout() == widgets::MenuLayout::in_column) {
        (void)select_next_item(menu, menu->selected_, key == keys::down_arrow);
      } else if (bar_ != nullptr && menu == bar_ &&
                 menu->selected_ != nullptr &&
                 menu->selected_->submenu() != nullptr) {
        // NewGUI: Haiku's bar tracked the menu of its selected
        // item (MENU_STATE_KEY_TO_SUBMENU); here it opens.
        menu->select_item(menu->selected_, true, true);
      }
      break;

    case keys::left_arrow:
      on_left_arrow(menu, key, bytes);
      break;

    case keys::right_arrow:
      if (menu->layout() == widgets::MenuLayout::in_row) {
        (void)select_next_item(menu, menu->selected_, true);
      } else if (menu->selected_ != nullptr &&
                 menu->selected_->submenu() != nullptr) {
        menu->select_item(menu->selected_, true, true);
      } else if (bar_ != nullptr && menu->supermenu() == bar_) {
        // if we have no submenu and we're an
        // item in the top menu below the menubar,
        // pass the keypress to the menubar
        // so you can use the keypress to switch menus.
        key_down(bar_, key, bytes);
      }
      break;

    case keys::enter:
    case ' ':
      if (menu->selected_ != nullptr) {
        (void)open_or_choose(menu, menu->selected_);
      }
      break;

    case keys::page_up:
    case keys::page_down:
      scroll_page(menu, key);
      break;

    case keys::escape:
      stop(nullptr);
      break;

    default:
      if (menu->are_triggers_enabled()) {
        choose_by_trigger(menu, bytes);
      }
      break;
  }
}

// The left arrow in \a menu: the previous item of a bar, else back to the
// supermenu.
void MenuTracker::on_left_arrow(widgets::Menu* menu, char key,
                                std::string_view bytes) {
  if (menu->layout() == widgets::MenuLayout::in_row) {
    (void)select_next_item(menu, menu->selected_, false);
  } else if (menu->superitem() != nullptr && outer(menu) != nullptr) {
    // NewGUI: not above the root (see outer())
    // this case has to be handled a bit specially.
    widgets::Menu* super = outer(menu);
    if (bar_ != nullptr && super == bar_) {
      // If we're at the top menu below the menu bar, pass
      // the keypress to the menu bar so we can move to
      // another top level menu.
      key_down(bar_, key, bytes);
    } else {
      // Haiku's MENU_STATE_KEY_LEAVE_SUBMENU in the supermenu:
      // close the submenu, but reselect the item itself for
      // user.
      widgets::MenuItem* temp = super->selected_;
      if (select_item(super, nullptr)) {
        super->select_item(temp, false);
      }
    }
  }
}

// Page Up and Page Down: scrolls \a menu by a page if it scrolls.
void MenuTracker::scroll_page(const widgets::Menu* menu, char key) {
  MenuFrame* frame = frame_of(menu);
  if (frame == nullptr || !frame->has_scrollers()) {
    return;
  }

  const float delta_y = key == keys::page_up ? -1.0F : 1.0F;

  float large_step = 0.0F;
  frame->get_steps(nullptr, &large_step);
  (void)frame->try_scroll_by(delta_y * large_step);
}

// Opens or chooses the item of \a menu whose trigger \a bytes types.
void MenuTracker::choose_by_trigger(widgets::Menu* menu,
                                    std::string_view bytes) {
  const std::uint32_t trigger = trigger_of(bytes);
  // NewGUI: of a menu bar the items that fit (the others have
  // their stand-ins in the overflow menu)
  const std::int32_t count =
      menu == bar_ ? bar_->visible_count() : menu->count_items();
  for (std::int32_t i = count; i-- > 0;) {
    widgets::MenuItem* item = menu->item_at(i);
    if (item->trigger_index_ < 0 || item->trigger_ != trigger) {
      continue;
    }

    (void)open_or_choose(menu, item);
    break;
  }
}

bool MenuTracker::select_next_item(widgets::Menu* menu, widgets::MenuItem* item,
                                   bool forward) {
  if (menu->count_items() == 0) {  // cannot select next item in an empty menu
    return false;
  }

  widgets::MenuItem* next_item = this->next_item(menu, item, forward);
  if (next_item == nullptr) {
    return false;
  }

  if (!select_item(menu, next_item, menu == bar_)) {
    return true;
  }

  // NewGUI: the item comes into view in a menu that scrolls (Haiku left
  // it where it was)
  if (MenuFrame* frame = frame_of(menu);
      frame != nullptr && menu->selected_ == next_item) {
    const gfx::Rect item_frame = next_item->frame();
    frame->scroll_to_show(item_frame.y0, item_frame.y1);
  }
  return true;
}

widgets::MenuItem* MenuTracker::next_item(widgets::Menu* menu,
                                          widgets::MenuItem* item,
                                          bool forward) const {
  // NewGUI: of a menu bar the items that fit, then "»"
  const bool overflow = menu == bar_ && bar_->has_overflow();
  const std::int32_t num_items =
      overflow ? bar_->visible_count() + 1 : menu->count_items();
  if (num_items == 0) {
    return nullptr;
  }
  const auto item_at = [&](std::int32_t at) {
    return overflow && at == num_items - 1 ? bar_->overflow_item_.get()
                                           : menu->item_at(at);
  };

  std::int32_t index = -1;
  if (overflow && item == bar_->overflow_item_.get()) {
    index = num_items - 1;
  } else {
    index = menu->index_of(item);
    // an item in the overflow menu counts as none
    if (overflow && index >= num_items - 1) {
      index = -1;
    }
  }
  // NewGUI: one round more without a selected item, so that the last
  // item is reached too
  std::int32_t loop_count = index < 0 ? num_items + 1 : num_items;

  while (--loop_count != 0) {
    // Cycle through menu items in the given direction...
    if (forward) {
      index++;
    } else {
      index--;
    }

    // ... wrap around...
    if (index < 0) {
      index = num_items - 1;
    } else if (index >= num_items) {
      index = 0;
    }

    // ... and return the first suitable item found.
    widgets::MenuItem* next_item = item_at(index);
    if (next_item->is_enabled()) {
      return next_item;
    }
  }

  // If no other suitable item was found, return NULL.
  return nullptr;
}

bool MenuTracker::open_or_choose(widgets::Menu* menu, widgets::MenuItem* item) {
  if (!item->is_enabled()) {
    return false;
  }

  if (item->submenu() != nullptr) {
    // NewGUI: open it, with its first item selected
    menu->select_item(item, true, true);
    return true;
  }

  if (item != menu->selected_) {
    if (!select_item(menu, item, false)) {
      return true;
    }
  }
  stop(item);
  return true;
}

bool MenuTracker::select_item(widgets::Menu* menu, widgets::MenuItem* item,
                              bool show_submenu, bool select_first_item) {
  const std::weak_ptr<bool> alive = alive_;
  const ngui::details::ViewWatch watch(menu);
  menu->select_item(item, show_submenu, select_first_item);
  return !alive.expired() && tracking_ && !watch.destroyed();
}

void MenuTracker::update_state_open_select(widgets::Menu* menu,
                                           widgets::MenuItem* item,
                                           gfx::Point screen) {
  if (item != menu->selected_ && !select_hovered(menu, item, screen)) {
    return;
  }

  // kOpenSubmenuDelay is 0: the submenu of the selected item opens at once
  // (Haiku: in the loop's next round).
  if (menu->selected_ != nullptr && menu->selected_->submenu() != nullptr &&
      !menu->selected_->submenu()->is_shown()) {
    if (!select_item(menu, menu->selected_)) {
      return;
    }
    Level& level = levels_[menu];
    if (level.nav_area_rect_above.is_empty() &&
        level.nav_area_rect_below.is_empty()) {
      update_navigation_area(menu, screen, level);
    }
  }
}

// update_state_open_select(): the mouse is over \a item, which is not the
// selected one. False if there is nothing more to do: the mouse may be on its
// way to the open submenu, or a hook ended the tracking.
bool MenuTracker::select_hovered(widgets::Menu* menu, widgets::MenuItem* item,
                                 gfx::Point screen) {
  const Clock::Time now = Clock::get_default().now();
  bool in_nav_area = false;
  if (Level& level = levels_[menu]; menu->selected_ != nullptr) {
    if (!level.navigation_area_time.has_value()) {
      level.navigation_area_time = now;
    }
    const bool in_nav_area_rect_above =
        level.nav_area_rect_above.contains(screen);
    if (in_nav_area_rect_above || level.nav_area_rect_below.contains(screen)) {
      in_nav_area =
          in_navigation_area(menu, level, screen, in_nav_area_rect_above);
      if (in_nav_area &&
          now - *level.navigation_area_time <= navigation_area_timeout) {
        // NewGUI: look again when the timeout is over, also if the
        // mouse rests
        schedule_tick(*level.navigation_area_time + navigation_area_timeout +
                      1ms);
        return false;
      }
    }
  }

  // Don't delay opening of submenu if the user had
  // to wait for the navigation area timeout anyway
  if (!select_item(menu, item, in_nav_area)) {
    return false;
  }
  // looked up again: the hooks may have changed the levels
  Level& level = levels_[menu];
  if (in_nav_area) {
    update_navigation_area(menu, screen, level);
  } else {
    level.nav_area_rect_above = {};
    level.nav_area_rect_below = {};
  }
  level.selected_time = now;
  level.navigation_area_time.reset();
  return true;
}

// Whether \a position is in the triangle of the navigation area that it is
// in the rectangle of (above or below the item).
bool MenuTracker::in_navigation_area(const widgets::Menu* menu,
                                     const Level& level, gfx::Point position,
                                     bool in_nav_area_rect_above) {
  const gfx::Rect& above = level.nav_area_rect_above;
  const gfx::Rect& below = level.nav_area_rect_below;
  const bool is_left = menu->convert_from_screen(above.left_top()).x == 0;
  // the diagonal of the rectangle, from the mouse to the far corner of the
  // submenu
  gfx::Point p1{};
  gfx::Point p2{};
  if (in_nav_area_rect_above) {
    if (!is_left) {
      p1 = {above.x0, above.y1};
      p2 = {above.x1, above.y0};
    } else {
      p2 = {above.x1, above.y1};
      p1 = above.left_top();
    }
  } else {
    if (!is_left) {
      p2 = below.left_top();
      p1 = {below.x1, below.y1};
    } else {
      p1 = {below.x1, below.y0};
      p2 = {below.x0, below.y1};
    }
  }
  return ((p1.y - p2.y) * position.x) + ((p2.x - p1.x) * position.y) +
             ((p1.x - p2.x) * p1.y) + ((p2.y - p1.y) * p1.x) >=
         0;
}

void MenuTracker::update_navigation_area(widgets::Menu* menu, gfx::Point screen,
                                         Level& level) {
  // The navigation area is a region in which mouse-overs won't select
  // the item under the cursor. This makes it easier to navigate to
  // submenus, as the cursor can be moved to submenu items directly instead
  // of having to move it horizontally into the submenu first.
  if (menu->selected_ == nullptr) {
    return;
  }

  const widgets::Menu* submenu = menu->selected_->submenu();
  if (submenu != nullptr && submenu->is_shown()) {
    const gfx::Rect menu_bounds = screen_bounds(menu);
    const gfx::Rect submenu_bounds = screen_bounds(submenu);

    // the mouse's own row belongs to the area below it
    if (menu_bounds.x0 < submenu_bounds.x0) {
      const float left = screen.x + nav_area_threshold;
      level.nav_area_rect_above = {left, submenu_bounds.y0, menu_bounds.x1,
                                   screen.y};
      level.nav_area_rect_below = {left, screen.y, menu_bounds.x1,
                                   submenu_bounds.y1};
    } else {
      const float right = screen.x - nav_area_threshold + 1;
      level.nav_area_rect_above = {menu_bounds.x0, submenu_bounds.y0, right,
                                   screen.y};
      level.nav_area_rect_below = {menu_bounds.x0, screen.y, right,
                                   submenu_bounds.y1};
    }
  } else {
    level.nav_area_rect_above = {};
    level.nav_area_rect_below = {};
  }
}

MenuFrame* MenuTracker::frame_of(const widgets::Menu* menu) {
  return dynamic_cast<MenuFrame*>(menu->popup_);
}

void MenuTracker::schedule_tick(Clock::Time when) {
  const Clock::Time now = Clock::get_default().now();
  const Clock::Time delay = std::max(when - now, Clock::Time(1ms));
  ticker_ = std::make_unique<MessageRunner>(
      Messenger(window_), Message(ngui::details::menu_tracker_tick), delay, 1);
}

void MenuTracker::invalidate_field() {
  if (!field_bar_) {
    return;
  }

  if (View* field = bar_->parent();
      field != nullptr && field->window() != nullptr) {
    field->invalidate();
  }
}

}  // namespace ngui::widgets::details
