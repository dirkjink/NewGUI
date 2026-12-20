/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The part of Window that handles the keyboard in a window: key events,
// keyboard navigation, shortcuts, the key menu bar and the system menu bar. The
// other parts are in window.cpp and the other window_*.cpp files.

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/material.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/private/application_private.hpp>
#include <libngui/private/byte_view.hpp>
#include <libngui/private/cursor_state.hpp>
#include <libngui/private/drag_data.hpp>
#include <libngui/private/frame_trace.hpp>
#include <libngui/private/looper_port.hpp>
#include <libngui/private/scripting_support.hpp>
#include <libngui/private/view_private.hpp>
#include <libngui/private/window_internal.hpp>
#include <libngui/private/window_list.hpp>
#include <libngui/property_info.hpp>
#include <libngui/remote/private/recorder.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/private/menu_private.hpp>
#include <libngui/widgets/private/tool_tip_popup.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/widgets/tool_tip.hpp>
#include <libngui/window.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <format>
#include <functional>
#include <future>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace ngui {

namespace {

// NewGUI: whether the key opens a context menu: the Menu key, or Shift+F10
// (Windows and the Linux desktops do so).
bool opens_context_menu(std::int32_t key_code, ModifierFlags modifiers) {
  return key_code == keys::menu_key_code ||
         (key_code == keys::f10_key_code && modifiers.has(Modifier::shift) &&
          !modifiers.has_any(Modifier::command | Modifier::control |
                             Modifier::option));
}

// NewGUI: the root of the surface of \a focus, where the navigation goes
// round: the window's root view \a root, or a popup's when the focus is in
// one (in Haiku a popup is a window of its own); \a root without a focus.
View* navigation_top(View* focus, View* root) {
  if (focus == nullptr) {
    return root;
  }
  View* top = focus;
  while (top->parent() != nullptr) {
    top = top->parent();
  }
  return top;
}

// The items of \a menu for the system's menu bar; the id of an
// entry is its item's address, checked against the menus when chosen.
std::vector<platform::extension::SystemMenuItem> system_items_of(
    const widgets::Menu& menu) {
  std::vector<platform::extension::SystemMenuItem> items;
  for (std::int32_t index = 0; index < menu.count_items(); index++) {
    const widgets::MenuItem* item = menu.item_at(index);
    platform::extension::SystemMenuItem entry;
    entry.id = std::bit_cast<std::uintptr_t>(item);
    if (dynamic_cast<const widgets::SeparatorItem*>(item) != nullptr) {
      entry.separator = true;
      items.push_back(std::move(entry));
      continue;
    }
    entry.label = item->label();
    entry.enabled = item->is_enabled();
    entry.marked = item->is_marked();
    entry.shortcut = item->shortcut(&entry.modifiers);
    if (const widgets::Menu* submenu = item->submenu()) {
      entry.items = system_items_of(*submenu);
    }
    items.push_back(std::move(entry));
  }
  return items;
}

// The item of \a menu or its submenus with the address \a id.
widgets::MenuItem* find_system_item(const widgets::Menu& menu,
                                    std::uint64_t id) {
  for (std::int32_t index = 0; index < menu.count_items(); index++) {
    widgets::MenuItem* item = menu.item_at(index);
    if (std::bit_cast<std::uintptr_t>(item) == id) {
      return item;
    }
    if (const widgets::Menu* submenu = item->submenu()) {
      if (widgets::MenuItem* found = find_system_item(*submenu, id)) {
        return found;
      }
    }
  }
  return nullptr;
}

}  // namespace

void Window::key_event(Message* message) {
  // NewGUI: what the key needs is read here, before the first hook, and the
  // typed text is copied. A hook may take the current message
  // (detach_current_message()), which is its own then, and destroy it:
  // \a message is not read further down, also not for the views that hear
  // the key after the focus view.
  const std::uint32_t what = message->what;
  const std::string bytes(message->get_string("bytes", ""));
  const auto modifiers = modifiers_of(*message);
  const std::int32_t key_code = message->get_int32("key", 0);
  // A key hides a tooltip that is not sticky (Haiku's ToolTipView::KeyDown()).
  if (what == msg_key_down && tool_tip_ != nullptr) {
    tool_tip_->key_down();
  }
  // While menus are open, their tracking gets the keys first.
  if (menu_tracking_ != nullptr && menu_tracking_->track_key(what, bytes)) {
    return;
  }
  // Then the window's own keys (Haiku's _HandleKeyDown()).
  if (what == msg_key_down && handle_key_down(bytes, modifiers)) {
    return;
  }
  // NewGUI: the Menu key, or Shift+F10, opens the context menu of the
  // focus view or of a parent (Windows and the Linux desktops do so)
  if (what == msg_key_down && focus_ != nullptr &&
      opens_context_menu(key_code, modifiers) && focus_context_menu()) {
    return;
  }
  if (what == msg_key_down && bytes == "\t" &&
      modifiers.has(Modifier::option)) {
    // Option+Tab navigates even out of views that use Tab themselves.
    keyboard_navigation();
    return;
  }
  // The default button hears Enter without modifiers, as in Haiku's
  // _DetermineTarget(); not while the focus is in a popup, which in Haiku
  // would be a window of its own, without the default button.
  if (default_button_ != nullptr && !in_popup(focus_) && bytes.size() == 1 &&
      bytes[0] == keys::enter &&
      !modifiers.has_any(Modifier::shift | Modifier::command |
                         Modifier::control | Modifier::option)) {
    if (what == msg_key_down) {
      default_button_->key_down(bytes);
    } else {
      default_button_->key_up(bytes);
    }
    return;
  }
  key_to_views(what, bytes);
}

// The key to the focus view, then to the views that hear keys besides it;
// without a focus the window navigates, as Haiku's MessageReceived().
void Window::key_to_views(std::uint32_t what, std::string_view bytes) {
  // set_mouse_event_mask(EventMask::keyboard) while the buttons are down, and
  // set_event_mask(EventMask::keyboard): they hear the key besides the focus
  const auto to_listener = [what, bytes](View& view) {
    if (what == msg_key_down) {
      view.key_down(bytes);
    } else {
      view.key_up(bytes);
    }
  };
  if (focus_ == nullptr) {
    if (what == msg_key_down) {
      keyboard_navigation();
    }
  } else if (what == msg_key_down) {
    focus_->key_down(bytes);
  } else {
    focus_->key_up(bytes);
  }
  // after the focus; the hook may have removed them
  if (key_capture_ != nullptr && key_capture_ != focus_ &&
      std::ranges::find(key_listeners_, key_capture_) == key_listeners_.end()) {
    to_listener(*key_capture_);
  }
  to_listeners(key_listeners_, focus_, to_listener);
}

void Window::keyboard_navigation() {
  // Ported from Haiku: src/kits/interface/Window.cpp (commit b1d497bb69).
  const Message* message = current_message();
  if (message == nullptr || message->get_string("bytes", "") != "\t") {
    return;
  }
  const auto modifiers = modifiers_of(*message);
  const ViewFlags jump_groups = modifiers.has(Modifier::option)
                                    ? ViewFlags(ViewFlag::navigable_jump)
                                    : ViewFlags(ViewFlag::navigable);
  View* next_focus = modifiers.has(Modifier::shift)
                         ? find_previous_navigable(focus_, jump_groups)
                         : find_next_navigable(focus_, jump_groups);
  if (next_focus != nullptr && next_focus != focus_) {
    next_focus->make_focus(true);
  }
}

View* Window::find_next_navigable(View* focus, ViewFlags flags) const {
  // Ported from Haiku: the next view in depth-first order, wrapping
  // around at navigation_top() (the root view, or a popup's root while
  // the focus is in a popup).
  View* const top = navigation_top(focus, root_.get());
  if (focus == nullptr) {
    focus = top;
  }
  View* next_focus = focus;
  while (true) {
    if (next_focus->child_at(0) != nullptr) {
      next_focus = next_focus->child_at(0);
    } else if (next_focus->next_sibling() != nullptr) {
      next_focus = next_focus->next_sibling();
    } else {
      // go to the nearest parent with a next sibling
      while (next_focus->next_sibling() == nullptr &&
             next_focus->parent() != nullptr) {
        next_focus = next_focus->parent();
      }
      if (next_focus == top) {
        // if we started with the top view, we traversed the whole
        // tree already
        if (next_focus == focus) {
          return nullptr;
        }
        next_focus = next_focus->child_at(0);
      } else {
        next_focus = next_focus->next_sibling();
      }
    }
    if (next_focus == focus || next_focus == nullptr) {
      return nullptr;
    }
    if (!next_focus->is_hidden() && next_focus->flags().has_any(flags)) {
      return next_focus;
    }
  }
}

View* Window::find_previous_navigable(View* focus, ViewFlags flags) const {
  View* const top = navigation_top(focus, root_.get());
  if (focus == nullptr) {
    focus = top;
  }
  View* previous_focus = focus;
  while (true) {
    if (previous_focus->previous_sibling() != nullptr) {
      // find the last child in the previous sibling
      previous_focus = last_view_child(previous_focus->previous_sibling());
    } else {
      previous_focus = previous_focus->parent();
      // NewGUI: without a focus the walk starts at the last view (Haiku
      // returns NULL); back at the top view, it went through the whole
      // tree then, as in find_next_navigable()
      if (previous_focus == top && focus == top) {
        return nullptr;
      }
      if (previous_focus == top || previous_focus == nullptr) {
        previous_focus = last_view_child(top);
      }
    }
    if (previous_focus == focus || previous_focus == nullptr) {
      return nullptr;
    }
    if (!previous_focus->is_hidden() &&
        previous_focus->flags().has_any(flags)) {
      return previous_focus;
    }
  }
}

void Window::add_shortcut(std::uint32_t key, ModifierFlags modifiers,
                          std::unique_ptr<Message> message) {
  add_shortcut(key, modifiers, std::move(message), this);
}

void Window::add_shortcut(std::uint32_t key, ModifierFlags modifiers,
                          std::unique_ptr<Message> message, Handler* target) {
  if (message == nullptr) {
    return;
  }

  auto shortcut = std::make_unique<Shortcut>();
  shortcut->key = Shortcut::prepare_key(key);
  shortcut->modifiers = Shortcut::prepare_modifiers(modifiers);
  shortcut->message = std::move(message);
  shortcut->target = target;
  shortcut->target_token = target != nullptr ? target->token_ : 0;

  // removes the shortcut if it already exists!
  (void)remove_shortcut(shortcut->key,
                        shortcut->modifiers.has(Modifier::command)
                            ? shortcut->modifiers
                            : shortcut->modifiers | Modifier::no_command);
  shortcuts_.push_back(std::move(shortcut));
}

std::expected<void, Error> Window::remove_shortcut(std::uint32_t key,
                                                   ModifierFlags modifiers) {
  Shortcut* shortcut = find_shortcut(key, modifiers);
  if (shortcut != nullptr) {
    std::erase_if(shortcuts_,
                  [shortcut](const std::unique_ptr<Shortcut>& entry) {
                    return entry.get() == shortcut;
                  });
    return {};
  }
  if (Shortcut::prepare_key(key) == 'Q' &&
      Shortcut::prepare_modifiers(modifiers) ==
          ModifierFlags(Modifier::command) &&
      !no_quit_shortcut_) {
    no_quit_shortcut_ = true;  // the quit shortcut is a fake shortcut
    return {};
  }
  return failure(ErrorCode::not_found, "no such shortcut");
}

// Removes the shortcut for these keys only if it still goes to \a target:
// one the application added for the same keys in the meantime stays
// (TextView::deactivate()).
void Window::remove_shortcut_to(std::uint32_t key, ModifierFlags modifiers,
                                const Handler* target) {
  const Shortcut* shortcut = find_shortcut(key, modifiers);
  if (shortcut == nullptr || shortcut->target != target) {
    return;
  }
  std::erase_if(shortcuts_, [shortcut](const std::unique_ptr<Shortcut>& entry) {
    return entry.get() == shortcut;
  });
}

bool Window::has_shortcut(std::uint32_t key, ModifierFlags modifiers) const {
  return find_shortcut(key, modifiers) != nullptr;
}

void Window::set_key_menu_bar(widgets::MenuBar* bar) { key_menu_bar_ = bar; }

widgets::MenuBar* Window::key_menu_bar() const { return key_menu_bar_; }

// Passes the key menu bar on to the system's menu bar when it changed, and
// hides it in the window.
void Window::update_system_menu_bar() {
  if (platform_window_ == nullptr || !platform_window_->has_system_menu_bar()) {
    return;
  }
  std::vector<platform::extension::SystemMenuItem> menus;
  if (key_menu_bar_ != nullptr && key_menu_bar_->uses_system_menu_bar()) {
    if (!key_menu_bar_->hidden_for_system_menu_bar_) {
      key_menu_bar_->hidden_for_system_menu_bar_ = true;
      key_menu_bar_->hide();
    }
    menus = system_items_of(*key_menu_bar_);
  }
  if (menus == system_menus_) {
    return;
  }
  system_menus_ = menus;
  platform_window_->set_system_menu_bar(std::move(menus));
}

widgets::MenuItem* Window::system_menu_item(std::uint64_t id) const {
  if (id == 0 || key_menu_bar_ == nullptr ||
      !key_menu_bar_->uses_system_menu_bar()) {
    return nullptr;
  }
  return find_system_item(*key_menu_bar_, id);
}

void Window::add_item_shortcut(std::uint32_t* key, ModifierFlags* modifiers,
                               widgets::MenuItem* item) {
  auto shortcut = std::make_unique<Shortcut>();
  shortcut->key = Shortcut::prepare_key(*key);
  shortcut->modifiers = Shortcut::prepare_modifiers(*modifiers);
  shortcut->menu_item = item;

  // removes the shortcut if it already exists!
  (void)remove_shortcut(shortcut->key,
                        shortcut->modifiers.has(Modifier::command)
                            ? shortcut->modifiers
                            : shortcut->modifiers | Modifier::no_command);

  // pass the prepared key and modifiers back to caller (Haiku's
  // Shortcut::Modifiers(): with B_NO_COMMAND_KEY if without Command)
  *key = shortcut->key;
  *modifiers = shortcut->modifiers.has(Modifier::command)
                   ? shortcut->modifiers
                   : shortcut->modifiers | Modifier::no_command;
  shortcuts_.push_back(std::move(shortcut));
}

Window::Shortcut* Window::find_shortcut(std::uint32_t key,
                                        ModifierFlags modifiers) const {
  key = Shortcut::prepare_key(key);
  const ModifierFlags prepared = Shortcut::prepare_modifiers(modifiers);
  for (const std::unique_ptr<Shortcut>& shortcut : shortcuts_) {
    if (shortcut->key == key && shortcut->modifiers == prepared) {
      return shortcut.get();
    }
  }
  return nullptr;
}

// Posts the message of \a shortcut, to its target or else to the focus or
// the window.
void Window::post_shortcut_message(const Shortcut& shortcut) {
  Handler* target = nullptr;
  if (shortcut.target == nullptr) {
    target = current_focus();
  } else {
    // NewGUI: the target is the handler of the window that has its token.
    // One that left the window gets nothing, and it may be destroyed by
    // now: a view takes its shortcuts with it, another handler does not
    // (WindowMiscTest.AShortcutOutlivesItsTargetHandler; Haiku follows the
    // pointer it kept).
    for (std::int32_t i = 0; i < count_handlers() && target == nullptr; i++) {
      Handler* const candidate = handler_at(i);
      if (candidate->token_ == shortcut.target_token) {
        target = candidate;
      }
    }
    if (target == nullptr) {
      return;
    }
  }
  Message message(*shortcut.message);
  const auto now = Clock::get_default().now().count();
  (void)message.set_int64("when", now);
  (void)message.set_bool("shortcut", true);
  (void)post_message(message, target != nullptr ? target : this);
}

// The shortcut part of handle_key_down(): true if a shortcut took the key.
bool Window::handle_shortcut(std::uint32_t key, ModifierFlags modifiers) {
  // Pretend that the user opened a menu, to give the subclass a
  // chance to update its menus. This may install new shortcuts,
  // which is why we have to call it here, before trying to find
  // a shortcut for the given key.
  // Only do this if Command key is down, it's too expensive to
  // do this on every key press.
  if (modifiers.has(Modifier::command)) {
    menus_beginning();
  }

  Shortcut* shortcut = find_shortcut(
      key, modifiers.has(Modifier::command) ? modifiers
                                            : modifiers | Modifier::no_command);
  if (shortcut != nullptr) {
    if (shortcut->menu_item != nullptr) {
      widgets::Menu* menu = shortcut->menu_item->menu();
      if (menu != nullptr && shortcut->menu_item->is_enabled()) {
        (void)shortcut->menu_item->invoke();
      } else {
        // Process disabled shortcuts as if they did not exist.
        // (This lets shortcuts without Command, Haiku's B_NO_COMMAND_KEY
        // ones, fall back to regular key events.)
        shortcut = nullptr;
      }
    } else {
      post_shortcut_message(*shortcut);
    }
  }

  if (modifiers.has(Modifier::command)) {
    menus_ended();
  }

  return shortcut != nullptr;
}

bool Window::handle_key_down(std::string_view bytes, ModifierFlags modifiers) {
  // Ported from Haiku: src/kits/interface/Window.cpp (commit b1d497bb69),
  // the menu bar key, Command+Q and the shortcuts.
  if (bytes.empty()) {
    return false;
  }

  const std::uint32_t key =
      Shortcut::prepare_key(static_cast<unsigned char>(bytes[0]));

  // handle MenuBar key
  if (key == static_cast<std::uint32_t>(keys::escape) &&
      modifiers.has(Modifier::command) && key_menu_bar_ != nullptr) {
    key_menu_bar_->start_menu_bar(0, true, nullptr);
    return true;
  }

  // Special handling for Command+q
  if (modifiers.has(Modifier::command)) {
    // Command+q has been pressed, so, we will quit
    // the shortcut mechanism doesn't allow handlers outside the window
    if (!no_quit_shortcut_ && key == 'Q') {
      Message message(msg_quit_requested);
      (void)message.add_bool("shortcut", true);
      (void)app_messenger().send_message(message);
      return true;
    }
  }

  // Handle shortcuts
  if (handle_shortcut(key, modifiers)) {
    return true;
  }

  // we always eat the event if the command key was pressed
  return modifiers.has(Modifier::command);
}

}  // namespace ngui
