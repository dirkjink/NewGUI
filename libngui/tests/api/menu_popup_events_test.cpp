/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Menus with the events of a window system: each open menu is a popup of
// its own, which gets the mouse events while the mouse is over it, in its
// own coordinates, and a leave (be:exited at -1, -1) when the mouse goes on
// to another surface, as the SDL platform passes them on (X11 and Wayland).

#include <libngui/gfx/point.hpp>
#include <libngui/messenger.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu.hpp>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/window.hpp>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

std::unique_ptr<widgets::MenuItem> item(std::string_view label,
                                        std::uint32_t what) {
  return std::make_unique<widgets::MenuItem>(label,
                                             std::make_unique<Message>(what));
}

// A window at (100, 100) with the menus "File" (New) and "Edit" (Cut and
// the submenu "Paste as" with Text and HTML); "Edit" is the second title, so
// the point just above and left of its menu lies on "File". It counts the
// items chosen.
class PopupMenuWindow : public Window {
 public:
  explicit PopupMenuWindow(std::atomic<std::uint32_t>& chosen)
      : Window({100, 100, 500, 400}, "Popups"), chosen_(chosen) {
    auto bar =
        std::make_unique<widgets::MenuBar>(gfx::Rect{0, 0, 400, 20}, "bar");
    auto file = std::make_unique<widgets::Menu>("File");
    file->add_item(item("New", 1));
    auto edit = std::make_unique<widgets::Menu>("Edit");
    edit->add_item(item("Cut", 2));
    auto paste_as = std::make_unique<widgets::Menu>("Paste as");
    paste_as->add_item(item("Text", 3));
    paste_as->add_item(item("HTML", 4));
    edit->add_item(std::move(paste_as));
    bar->add_item(std::move(file));
    bar->add_item(std::move(edit));
    add_child(std::move(bar));
  }

  void message_received(Message* message) override {
    if (message->what >= 1 && message->what <= 4) {
      chosen_ = message->what;
      return;
    }
    Window::message_received(message);
  }

 private:
  std::atomic<std::uint32_t>& chosen_;
};

Message mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons,
              bool exited = false) {
  Message message(what);
  (void)message.add_point("where", where);
  (void)message.add_int32("buttons", buttons);
  (void)message.add_int32("modifiers", 0);
  if (what == msg_mouse_down) {
    (void)message.add_int32("clicks", 1);
  }
  if (exited) {
    (void)message.add_bool("be:exited", true);
  }
  return message;
}

// The popups of \a window, in the order they opened
std::vector<HeadlessWindow*> popups_of(Driver& driver,
                                       const HeadlessWindow* window) {
  std::vector<HeadlessWindow*> popups;
  for (HeadlessWindow* candidate : driver.platform().windows()) {
    if (candidate->is_popup() && candidate->parent() == window) {
      popups.push_back(candidate);
    }
  }
  return popups;
}

// \a screen in the coordinates of \a popup
gfx::Point in(const HeadlessWindow* popup, gfx::Point screen) {
  const gfx::Rect frame = popup->frame();
  return {screen.x - frame.x0, screen.y - frame.y0};
}

TEST(MenuPopupEventsTest, ALeaveDoesNotMoveTheMenus) {
  // What is tested: The menu "Edit" opened by a click on its title, the
  // mouse moved in its popup onto "Paste as", whose submenu opens; then
  // the leave the window system sends as the mouse goes on from the popup
  // (-1, -1 with be:exited), the mouse moved in the submenu's popup onto
  // "HTML" and a click there.
  // Success criteria: After the leave both menus are still open (two
  // popups); the click chooses HTML and closes the menus.
  // Why it matters: A leave says where the mouse is not. Taken for a
  // place, -1, -1 of the popup lay on the title "File" just above and left
  // of it: the bar opened "File" instead, and the submenu closed before
  // the mouse reached it - no item of a submenu could be chosen with the
  // mouse under X11 and Wayland (found by Beezer's "Extract to").
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-menu-popup-events-test");
  Driver driver(app);
  std::atomic<std::uint32_t> chosen = 0;
  auto owned = std::make_unique<PopupMenuWindow>(chosen);
  owned->show();
  const Messenger messenger = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  WindowRef window = driver.window("Popups");
  HeadlessWindow* main = window.platform_window();
  ASSERT_NE(main, nullptr);
  // the middles of the title "Edit", of "Paste as" and of "HTML" on the
  // screen, once their menus are open
  const auto middle_of = [&window](std::vector<std::string_view> path) {
    gfx::Point middle{-1, -1};
    (void)window.find("bar").run([&](View& view) {
      auto* menu = dynamic_cast<widgets::Menu*>(&view);
      for (std::size_t i = 0; i < path.size(); i++) {
        widgets::MenuItem* item = menu->find_item(path[i]);
        if (item == nullptr) {
          return;
        }
        if (i + 1 == path.size()) {
          const gfx::Rect frame = item->frame();
          middle = menu->convert_to_screen(
              {(frame.x0 + frame.x1) / 2, (frame.y0 + frame.y1) / 2});
          return;
        }
        menu = item->submenu();
      }
    });
    return middle;
  };

  // When
  const gfx::Point edit = middle_of({"Edit"});
  const gfx::Point in_main{edit.x - main->frame().x0,
                           edit.y - main->frame().y0};
  ASSERT_TRUE(main->send(mouse(msg_mouse_moved, in_main, 0)).has_value());
  ASSERT_TRUE(main->send(mouse(msg_mouse_down, in_main, 1)).has_value());
  ASSERT_TRUE(main->send(mouse(msg_mouse_up, in_main, 0)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::vector<HeadlessWindow*> opened = popups_of(driver, main);
  ASSERT_EQ(opened.size(), 1U);
  HeadlessWindow* edit_menu = opened[0];
  const gfx::Point paste_as = middle_of({"Edit", "Paste as"});
  ASSERT_TRUE(
      edit_menu->send(mouse(msg_mouse_moved, in(edit_menu, paste_as), 0))
          .has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::vector<HeadlessWindow*> with_submenu = popups_of(driver, main);
  ASSERT_EQ(with_submenu.size(), 2U);
  HeadlessWindow* submenu = with_submenu[1];

  ASSERT_TRUE(
      edit_menu->send(mouse(msg_mouse_moved, {-1, -1}, 0, true)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::size_t after_leave = popups_of(driver, main).size();
  const gfx::Point html = middle_of({"Edit", "Paste as", "HTML"});
  const gfx::Point in_submenu = in(submenu, html);
  if (after_leave == 2) {
    ASSERT_TRUE(
        submenu->send(mouse(msg_mouse_moved, in_submenu, 0)).has_value());
    ASSERT_TRUE(
        submenu->send(mouse(msg_mouse_down, in_submenu, 1)).has_value());
    ASSERT_TRUE(submenu->send(mouse(msg_mouse_up, in_submenu, 0)).has_value());
    ASSERT_TRUE(driver.wait_for_idle().has_value());
  }
  const std::size_t after_click = popups_of(driver, main).size();
  ASSERT_TRUE(messenger.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(messenger.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(after_leave, 2U);
  EXPECT_EQ(chosen, 4U);
  EXPECT_EQ(after_click, 0U);
}

TEST(MenuPopupEventsTest, TheWindowSystemClosingAMenuEndsTheMenus) {
  // What is tested: The menu "Edit" opened by a click on its title; the
  // wheel and a key sent to its popup, then msg_quit_requested to its
  // popup, as Wayland sends when the user clicks elsewhere.
  // Success criteria: The wheel and the key leave the menu open; the
  // close request ends the menus: no popup is left and no item was
  // chosen.
  // Why it matters: Wayland closes a popup on a click outside the
  // application by itself; the menus have to end with it, or the window
  // stays in menu tracking with no menu on the screen.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-menu-popup-events-test");
  Driver driver(app);
  std::atomic<std::uint32_t> chosen = 0;
  auto owned = std::make_unique<PopupMenuWindow>(chosen);
  owned->show();
  const Messenger messenger = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  HeadlessWindow* main = driver.window("Popups").platform_window();
  ASSERT_NE(main, nullptr);
  // "Edit" lies right of "File", within the first 80 pixels of the bar
  const gfx::Point edit_title{60, 10};
  Message wheel(msg_mouse_wheel_changed);
  (void)wheel.add_float("be:wheel_delta_y", 1);
  Message key(msg_key_down);
  (void)key.add_string("bytes", "z");
  (void)key.add_int32("modifiers", 0);

  // When
  ASSERT_TRUE(main->send(mouse(msg_mouse_moved, edit_title, 0)).has_value());
  ASSERT_TRUE(main->send(mouse(msg_mouse_down, edit_title, 1)).has_value());
  ASSERT_TRUE(main->send(mouse(msg_mouse_up, edit_title, 0)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::vector<HeadlessWindow*> opened = popups_of(driver, main);
  ASSERT_EQ(opened.size(), 1U);
  ASSERT_TRUE(opened[0]->send(wheel).has_value());
  ASSERT_TRUE(opened[0]->send(key).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::size_t after_wheel = popups_of(driver, main).size();
  ASSERT_TRUE(opened[0]->send(Message(msg_quit_requested)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::size_t after_close = popups_of(driver, main).size();
  ASSERT_TRUE(messenger.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(messenger.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(after_wheel, 1U);
  EXPECT_EQ(after_close, 0U);
  EXPECT_EQ(chosen, 0U);
}

}  // namespace
