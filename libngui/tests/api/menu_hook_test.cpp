/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Menus that end while one of them opens or an item is chosen (ADR-150): the
// attach hook of a submenu, and an item's invoke(), take the menu bar out of
// its window or destroy it. The bar's other hooks are in widget_hook_test.cpp.

#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_ask = four_char_code("ASK ");

// A menu that calls a function once when it is attached.
class HookedMenu : public widgets::Menu {
 public:
  using widgets::Menu::Menu;

  void attached_to_window() override {
    widgets::Menu::attached_to_window();
    if (on_attached) {
      const std::function<void()> once = std::exchange(on_attached, nullptr);
      once();
    }
  }

  std::function<void()> on_attached;
};

// An item that calls a function in place of sending its message.
class HookedItem : public widgets::MenuItem {
 public:
  HookedItem(std::string_view label, std::function<void()> chosen)
      : widgets::MenuItem(label, nullptr), chosen_(std::move(chosen)) {}

  std::expected<void, Error> invoke(const Message* /*message*/) override {
    // a copy: the item may go with its bar
    const std::function<void()> chosen = chosen_;
    chosen();
    return {};
  }

 private:
  std::function<void()> chosen_;
};

enum class Hook : std::uint8_t { top_menu, submenu, item };

// A window with the bar "File", whose menu has "More" > "Deep" and "Last". The
// hook of the menu of "File", of the one of "More" or of the item "Last" takes
// the bar out of the window, and destroys it unless \a keep.
class HookWindow : public Window {
 public:
  HookWindow(Hook hook, bool keep) : Window({0, 0, 200, 100}, "hooks") {
    const auto end_bar = [this, keep] {
      ran_++;
      if (View* bar = find_view("bar"); bar != nullptr) {
        kept_ = bar->remove_self();
        if (!keep) {
          kept_.reset();
        }
      }
    };
    auto more = std::make_unique<HookedMenu>("More");
    (void)more->add_item(std::make_unique<widgets::MenuItem>("Deep", nullptr));
    if (hook == Hook::submenu) {
      more->on_attached = end_bar;
    }
    auto file = std::make_unique<HookedMenu>("File");
    (void)file->add_item(std::move(more));
    if (hook == Hook::top_menu) {
      file->on_attached = end_bar;
    }
    (void)file->add_item(std::make_unique<HookedItem>(
        "Last", hook == Hook::item ? std::function<void()>(end_bar) : [] {}));
    auto bar =
        std::make_unique<widgets::MenuBar>(gfx::Rect{0, 0, 200, 20}, "bar");
    (void)bar->add_item(std::move(file));
    add_child(std::move(bar));
  }

  void menus_ended() override { ended_++; }

  void message_received(Message* message) override {
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    (void)reply.add_bool("bar", find_view("bar") != nullptr);
    (void)reply.add_int32("popups", count_popups());
    (void)reply.add_int32("ran", ran_);
    (void)reply.add_int32("ended", ended_);
    (void)message->send_reply(reply);
  }

 private:
  int ran_ = 0;
  int ended_ = 0;
  std::unique_ptr<View> kept_;
};

Message mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons) {
  Message message(what);
  (void)message.add_point("where", where);
  (void)message.add_int32("buttons", buttons);
  return message;
}

Message key(char byte, ModifierFlags modifiers = {}) {
  Message message(msg_key_down);
  (void)message.add_string("bytes", std::string(1, byte));
  (void)add_modifiers(message, modifiers);
  return message;
}

// Opens the menus of \a window and uses them until \a hook runs. File is in the
// bar; in its menu below are More and then Last.
void use_menus(const Messenger& window, Hook hook, bool with_mouse) {
  constexpr gfx::Point at_file = {15, 10};
  constexpr gfx::Point at_more = {20, 30};
  constexpr gfx::Point at_last = {20, 47};
  if (with_mouse) {
    (void)window.send_message(mouse(msg_mouse_down, at_file, 1));
    (void)window.send_message(mouse(msg_mouse_moved, at_more, 1));
    if (hook == Hook::item) {
      (void)window.send_message(mouse(msg_mouse_moved, at_last, 1));
      (void)window.send_message(mouse(msg_mouse_up, at_last, 0));
    }
    return;
  }
  (void)window.send_message(key(keys::escape, Modifier::command));
  (void)window.send_message(key(keys::down_arrow));
  if (hook == Hook::submenu) {
    (void)window.send_message(key(keys::right_arrow));
  } else if (hook == Hook::item) {
    (void)window.send_message(key(keys::down_arrow));
    (void)window.send_message(key(keys::enter));
  }
}

TEST(MenuHookTest, AMenuBarMayEndWhileASubmenuOpensOrAnItemIsInvoked) {
  // What is tested: Running windows with the bar "File" > "More" > "Deep". The
  //   attach hook of the menu of "File" or of "More", or the invoke() of an
  //   item, takes the bar out of its window and keeps or destroys it, while
  //   the menus are used with the mouse and with the keys.
  // Success criteria: The hook ran once; the window has no bar and no open
  //   menu, heard once that the menus ended, and still answers; the address
  //   sanitizer sees no access to the bar, its menus or their tracking.
  // Why it matters: An attach hook may take views out of the window (ADR-150);
  //   the tracking kept a reference into its state across it, and a menu that
  //   was only being opened was not closed (defect analysis
  //   2026-12-23T20-33-14, findings 23 and 24).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  for (const Hook hook : {Hook::top_menu, Hook::submenu, Hook::item}) {
    for (const bool keep : {false, true}) {
      for (const bool with_mouse : {false, true}) {
        SCOPED_TRACE(testing::Message()
                     << "hook " << static_cast<int>(hook) << ", keep " << keep
                     << ", mouse " << with_mouse);
        const Messenger window =
            *Looper::run(std::make_unique<HookWindow>(hook, keep));

        // When
        use_menus(window, hook, with_mouse);
        Message reply;
        // menus_ended() may come with a message after the one that closed them
        for (int i = 0; i < 3; i++) {
          (void)window.send_message(Message(msg_ask), &reply, 5s);
        }
        (void)window.send_message(msg_quit_requested);
        EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());

        // Then
        EXPECT_EQ(reply.get_int32("ran", -1), 1);
        EXPECT_FALSE(reply.get_bool("bar", true));
        EXPECT_EQ(reply.get_int32("popups", -1), 0);
        EXPECT_EQ(reply.get_int32("ended", -1), 1);
      }
    }
  }
}

}  // namespace
