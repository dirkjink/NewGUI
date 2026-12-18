/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/messenger.hpp>
#include <libngui/widgets/menu.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/window.hpp>

namespace {

using namespace ngui;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_ask = four_char_code("ASK ");
constexpr std::uint32_t msg_quit_menus = four_char_code("QUIT");

std::unique_ptr<widgets::MenuItem> item(std::string_view label) {
  return std::make_unique<widgets::MenuItem>(label,
                                             std::make_unique<Message>(1));
}

// A menu whose items are made when it opens: initial_add empties it and
// adds "First", each Processing one more, up to "Third". It records the
// states it was asked with.
class DynamicMenu : public widgets::Menu {
 public:
  explicit DynamicMenu(std::vector<std::string>& log)
      : widgets::Menu("Recent"), log_(log) {}

  bool add_dynamic_item(AddState state) override {
    static const auto labels =
        std::to_array<const char*>({"First", "Second", "Third"});
    if (state == AddState::initial_add) {
      log_.emplace_back("initial");
    } else if (state == AddState::processing) {
      log_.emplace_back("processing");
    } else {
      log_.emplace_back("abort");
    }
    if (state == AddState::initial_add) {
      (void)remove_items(0, count_items());
    }
    (void)add_item(item(labels.at(static_cast<std::size_t>(count_items()))));
    return count_items() < 3;
  }

 private:
  std::vector<std::string>& log_;
};

// A menu bar that adds a menu "Help" when it is attached.
class DynamicBar : public widgets::MenuBar {
 public:
  DynamicBar(std::vector<std::string>& log)
      : widgets::MenuBar(gfx::Rect{0, 0, 300, 20}, "bar"), log_(log) {}

  bool add_dynamic_item(AddState state) override {
    log_.push_back(std::string("bar ") +
                   (state == AddState::initial_add ? "initial" : "processing"));
    if (state == AddState::initial_add) {
      (void)add_item(std::make_unique<widgets::Menu>("Help"));
    }
    return false;
  }

 private:
  std::vector<std::string>& log_;
};

// A window with a DynamicBar holding a DynamicMenu "Recent" (first) and
// a menu "Edit" whose tracking hook counts its calls and ends the
// tracking once msg_quit_menus came. msg_ask is answered with the log, the
// labels of the bar and of "Recent", the open popups and the hook's calls.
class DynamicWindow : public Window {
 public:
  DynamicWindow() : Window({0, 0, 300, 200}, "dynamic") {
    auto bar = std::make_unique<DynamicBar>(log_);
    auto recent = std::make_unique<DynamicMenu>(log_);
    recent_ = recent.get();
    bar->add_item(std::move(recent));
    auto edit = std::make_unique<widgets::Menu>("Edit");
    edit->add_item(item("Cut"));
    edit->set_tracking_hook([this](widgets::Menu* menu) {
      hook_calls_++;
      hook_menu_ = menu->name();
      return quit_;
    });
    bar->add_item(std::move(edit));
    bar_ = dynamic_cast<widgets::MenuBar*>(add_child(std::move(bar)));
  }

  void message_received(Message* message) override {
    if (message->what == msg_quit_menus) {
      quit_ = true;
      return;
    }
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    for (const std::string& entry : log_) {
      (void)reply.add_string("log", entry);
    }
    for (std::int32_t i = 0; i < bar_->count_items(); i++) {
      (void)reply.add_string("bar", bar_->item_at(i)->label());
    }
    for (std::int32_t i = 0; i < recent_->count_items(); i++) {
      (void)reply.add_string("recent", recent_->item_at(i)->label());
    }
    (void)reply.add_int32("popups", count_popups());
    (void)reply.add_bool("tracking", bar_->is_tracking());
    (void)reply.add_int32("hookCalls", hook_calls_);
    (void)reply.add_string("hookMenu", hook_menu_);
    (void)message->send_reply(reply);
  }

 private:
  widgets::MenuBar* bar_ = nullptr;
  DynamicMenu* recent_ = nullptr;
  std::vector<std::string> log_;
  bool quit_ = false;
  std::int32_t hook_calls_ = 0;
  std::string hook_menu_;
};

struct DynamicState {
  std::vector<std::string> log;
  std::vector<std::string> bar;
  std::vector<std::string> recent;
  std::int32_t popups = -1;
  bool tracking = false;
  std::int32_t hook_calls = 0;
  std::string hook_menu;
};

DynamicState ask(const Messenger& window) {
  Message reply;
  EXPECT_TRUE(window.send_message(Message(msg_ask), &reply).has_value());
  EXPECT_TRUE(window.send_message(Message(msg_ask), &reply).has_value());
  DynamicState state;
  for (std::int32_t i = 0; auto entry = reply.find_string("log", i); i++) {
    state.log.emplace_back(*entry);
  }
  for (std::int32_t i = 0; auto entry = reply.find_string("bar", i); i++) {
    state.bar.emplace_back(*entry);
  }
  for (std::int32_t i = 0; auto entry = reply.find_string("recent", i); i++) {
    state.recent.emplace_back(*entry);
  }
  state.popups = reply.get_int32("popups", -1);
  state.tracking = reply.get_bool("tracking", false);
  state.hook_calls = reply.get_int32("hookCalls", 0);
  state.hook_menu = reply.get_string("hookMenu", "");
  return state;
}

void key_event(const Messenger& window, char byte,
               ModifierFlags modifiers = {}) {
  Message message(msg_key_down);
  (void)message.add_string("bytes", std::string(1, byte));
  (void)message.add_int32("modifiers",
                          static_cast<std::int32_t>(modifiers.raw()));
  EXPECT_TRUE(window.send_message(message).has_value());
}

TEST(MenuDynamicTest, DynamicItemsComeWhenTheMenuOpens) {
  // What is tested: A running window whose menu bar adds "Help" when it
  // is attached, and whose first menu "Recent" makes its items when it
  // opens (initial_add empties it and adds "First", each Processing one
  // more up to "Third"): the state before opening; Command+Escape; Escape
  // and Command+Escape again.
  // Success criteria: The bar was asked once with initial_add and has
  // "Recent", "Edit" and "Help". Before it opens, "Recent" is empty and
  // was not asked; opening asks initial_add and Processing twice and shows
  // "First", "Second", "Third" in one popup; opening again makes them
  // anew (three items, not six).
  // Why it matters: Haiku's AddDynamicItem() lets menus show what is
  // current (recent files, windows) without keeping it up to date.
  //
  // Given
  const Messenger window = *Looper::run(std::make_unique<DynamicWindow>());

  // When
  const DynamicState before = ask(window);
  key_event(window, keys::escape, Modifier::command);
  const DynamicState opened = ask(window);
  key_event(window, keys::escape);
  key_event(window, keys::escape, Modifier::command);
  const DynamicState again = ask(window);
  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);

  // Then
  EXPECT_EQ(before.log, (std::vector<std::string>{"bar initial"}));
  EXPECT_EQ(before.bar, (std::vector<std::string>{"Recent", "Edit", "Help"}));
  EXPECT_TRUE(before.recent.empty());
  EXPECT_EQ(opened.popups, 1);
  EXPECT_EQ(opened.log, (std::vector<std::string>{"bar initial", "initial",
                                                  "processing", "processing"}));
  EXPECT_EQ(opened.recent,
            (std::vector<std::string>{"First", "Second", "Third"}));
  EXPECT_EQ(again.recent, opened.recent);
  EXPECT_EQ(again.log.size(), 7U);
}

TEST(MenuDynamicTest, ATrackingHookEndsTheTracking) {
  // What is tested: The menu "Edit" of a running window's bar has a
  // tracking hook that ends the tracking once told: Command+Escape and
  // Right (from "Recent" to "Edit"); waiting until a poll asked the hook;
  // the hook told to end it; no event, waiting until the menus close.
  // Success criteria: While "Edit" is the deepest open menu its hook is
  // asked with that menu, and the menus stay open while it says no.
  // Once it says yes, a poll (every 50 ms, without any event) closes the
  // menus within 5 s without choosing anything.
  // Why it matters: Haiku's SetTrackingHook() lets applications end
  // menu tracking from their own state (e.g. Deskbar).
  //
  // Given
  const Messenger window = *Looper::run(std::make_unique<DynamicWindow>());

  // When
  key_event(window, keys::escape, Modifier::command);
  key_event(window, keys::right_arrow);
  // until the hook was asked by a poll too, not only by the keys (a slow
  // machine may take longer than a few polls)
  DynamicState open = ask(window);
  for (const auto deadline = std::chrono::steady_clock::now() + 5s;
       open.hook_calls < 2 && std::chrono::steady_clock::now() < deadline;
       open = ask(window)) {
    std::this_thread::sleep_for(10ms);
  }
  EXPECT_TRUE(window.send_message(Message(msg_quit_menus)).has_value());
  // without any event, until a poll closed the menus
  DynamicState closed = ask(window);
  for (const auto deadline = std::chrono::steady_clock::now() + 5s;
       closed.tracking && std::chrono::steady_clock::now() < deadline;
       closed = ask(window)) {
    std::this_thread::sleep_for(10ms);
  }
  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);

  // Then
  EXPECT_TRUE(open.tracking);
  EXPECT_EQ(open.popups, 1);
  EXPECT_GE(open.hook_calls, 2);
  EXPECT_EQ(open.hook_menu, "Edit");
  EXPECT_FALSE(closed.tracking);
  EXPECT_EQ(closed.popups, 0);
  EXPECT_GT(closed.hook_calls, open.hook_calls);
}

TEST(MenuDynamicTest, ListsOfItemsGoInAtOnce) {
  // What is tested: add_list() of "B" and "C" at index 1 of a menu with "A"
  // and "D"; of one item at index 9; of "X", nothing and "Y" at 0; of an
  // empty list at 0; ListView::items() of a list with three items.
  // Success criteria: The menu holds "A", "B", "C", "D"; index 9 and a
  // list holding nothing are refused (false, the menu unchanged, "X" not
  // added either); an empty list succeeds. items() gives the list's items
  // in order, the same objects item_at() gives.
  // Why it matters: Haiku's BMenu::AddList() and ListView::items() are
  // used by ported code to fill and walk lists in one go. A batch is all
  // or nothing, as ListView::add_list() (API consistency finding 45);
  // Haiku's stopped at the first failure, leaving the items before it.
  //
  // Given
  widgets::Menu menu("menu");
  (void)menu.add_item(item("A"));
  (void)menu.add_item(item("D"));
  std::vector<std::unique_ptr<widgets::MenuItem>> two;
  two.push_back(item("B"));
  two.push_back(item("C"));
  std::vector<std::unique_ptr<widgets::MenuItem>> far;
  far.push_back(item("Z"));
  std::vector<std::unique_ptr<widgets::MenuItem>> with_null;
  with_null.push_back(item("X"));
  with_null.push_back(nullptr);
  with_null.push_back(item("Y"));
  widgets::ListView list(gfx::Rect{0, 0, 100, 100}, "list");
  for (const char* label : {"x", "y", "z"}) {
    (void)list.add_item(std::make_unique<widgets::StringItem>(label));
  }

  // When
  const bool added = menu.add_list(std::move(two), 1);
  const bool refused = menu.add_list(std::move(far), 9);
  const bool refused_null = menu.add_list(std::move(with_null), 0);
  const bool added_empty = menu.add_list({}, 0);
  const auto items = list.items();

  // Then
  EXPECT_TRUE(added);
  EXPECT_FALSE(refused);
  EXPECT_FALSE(refused_null);
  EXPECT_TRUE(added_empty);
  ASSERT_EQ(menu.count_items(), 4);
  for (const auto& [index, label] : {std::pair{0, "A"}, std::pair{1, "B"},
                                     std::pair{2, "C"}, std::pair{3, "D"}}) {
    EXPECT_EQ(menu.item_at(index)->label(), label);
  }
  ASSERT_EQ(items.size(), 3U);
  for (std::int32_t i = 0; i < 3; i++) {
    EXPECT_EQ(items[static_cast<std::size_t>(i)].get(), list.item_at(i));
  }
}

}  // namespace
