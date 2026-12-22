/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The keyboard shortcuts of a window (Window::add_shortcut()), outside
// window.hpp, which most of the library includes; window_keyboard.cpp
// defines them. On the window's thread.

#include <libngui/error.hpp>
#include <libngui/handler.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>

#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <vector>

namespace ngui::details {

// A keyboard shortcut (Haiku's BWindow::Shortcut): a key with prepared
// modifiers and either a menu item or a message for a target.
struct Shortcut {
  std::uint32_t key = 0;
  ModifierFlags modifiers;
  // Invokes the menu item; false if it cannot be chosen now. Empty without
  // one.
  std::function<bool()> invoke_item;
  std::unique_ptr<Message> message;
  Handler* target = nullptr;
  // The target's token (details::handler_token()), 0 without a target: what
  // the target is looked up by when the key comes. The pointer is only
  // compared, never followed: a handler that is no view may be destroyed
  // while its shortcut stays.
  std::int64_t target_token = 0;

  static ModifierFlags allowed_modifiers() {
    // NewGUI: no Menu key
    return Modifier::command | Modifier::option | Modifier::shift |
           Modifier::control;
  }

  static std::uint32_t prepare_key(std::uint32_t key) {
    // NewGUI: ASCII only (Haiku: BUnicodeChar::ToUpper())
    if (key >= 'a' && key <= 'z') {
      return key - 'a' + 'A';
    }
    return key;
  }

  static ModifierFlags prepare_modifiers(ModifierFlags modifiers) {
    ModifierFlags allowed = modifiers & allowed_modifiers();
    if (modifiers.has(Modifier::no_command)) {
      return allowed.clear(Modifier::command);
    }
    return allowed | Modifier::command;
  }
};

// The shortcuts of a window, one for each prepared key and modifiers.
class ShortcutTable {
 public:
  // A shortcut that posts \a message to \a target (the focus if nullptr),
  // in place of one for the same keys.
  void add(std::uint32_t key, ModifierFlags modifiers,
           std::unique_ptr<Message> message, Handler* target);
  // A shortcut that calls \a invoke, which invokes a menu item or returns
  // false, in place of one for the same keys; the prepared key and modifiers
  // come back in \a key and \a modifiers.
  void add_item(std::uint32_t* key, ModifierFlags* modifiers,
                std::function<bool()> invoke);
  // Removes the shortcut for these keys; Command+Q, which is handled
  // directly, is removed once (quit_removed()).
  [[nodiscard]] std::expected<void, Error> remove(std::uint32_t key,
                                                  ModifierFlags modifiers);
  // Removes the shortcut for these keys only if it still goes to \a target:
  // one the application added for the same keys in the meantime stays
  // (TextView::deactivate()).
  void remove_to(std::uint32_t key, ModifierFlags modifiers,
                 const Handler* target);
  // Removes the shortcuts that go to \a target (a view that left the
  // window).
  void remove_all_to(const Handler* target);
  [[nodiscard]] Shortcut* find(std::uint32_t key,
                               ModifierFlags modifiers) const;
  // whether Command+Q was removed (remove())
  [[nodiscard]] bool quit_removed() const { return quit_removed_; }

 private:
  void erase(const Shortcut* shortcut);

  std::vector<std::unique_ptr<Shortcut>> shortcuts_;
  bool quit_removed_ = false;
};

}  // namespace ngui::details
