/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The application's menu bar on macOS (module P3): with SDL's Cocoa driver,
// the window's key menu bar goes into NSApp's main menu. Cocoa wants the
// process's main thread, so the application runs on the test's own thread
// and the test steps on another one; without a window server the test is
// skipped.

#include <libngui/platform/sdl_platform.hpp>

#import <AppKit/AppKit.h>

#include <atomic>
#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <string>
#include <thread>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/looper.hpp>
#include <libngui/messenger.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/window.hpp>

#include "support/scoped_environment.hpp"

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_open = 0x6f70656e;       // 'open'
constexpr std::uint32_t msg_check_bar = 0x63686b62;  // 'chkb'

// A window "Menus" with the menu bar "bar": File (Open with Command+O, a
// separator, Recent with "a.txt" marked, Quit disabled). Counts Open and
// tells whether the bar is hidden in it.
class MenuWindow : public Window {
 public:
  MenuWindow(std::atomic<int>& opened, std::atomic<int>& hidden)
      : Window({200, 200, 500, 360}, "Menus", WindowLook::titled),
        opened_(opened),
        hidden_(hidden) {
    auto bar = std::make_unique<widgets::MenuBar>(gfx::Rect{0, 0, 300, 20}, "bar");
    auto file = std::make_unique<widgets::Menu>("File");
    auto open = std::make_unique<widgets::MenuItem>("Open", std::make_unique<Message>(msg_open));
    open->set_shortcut('O', {});
    file->add_item(std::move(open));
    file->add_item(std::make_unique<widgets::SeparatorItem>());
    auto recent = std::make_unique<widgets::Menu>("Recent");
    auto a = std::make_unique<widgets::MenuItem>("a.txt", nullptr);
    a->set_marked(true);
    recent->add_item(std::move(a));
    file->add_item(std::move(recent));
    auto quit = std::make_unique<widgets::MenuItem>("Quit", nullptr);
    quit->set_enabled(false);
    file->add_item(std::move(quit));
    bar->add_item(std::move(file));
    add_child(std::move(bar));
  }

  void message_received(Message* message) override {
    if (message->what == msg_open) {
      opened_++;
      return;
    }
    if (message->what == msg_check_bar) {
      View* bar = find_view("bar");
      hidden_ = bar != nullptr && bar->is_hidden() ? 1 : 0;
      return;
    }
    Window::message_received(message);
  }

 private:
  std::atomic<int>& opened_;
  std::atomic<int>& hidden_;
};

std::string Utf8(NSString* string) {
  return string != nil ? std::string([string UTF8String]) : std::string();
}

TEST(SdlCocoaMenuBarTest, TheWindowsMenusAreInTheMenuBar) {
  // What is tested: An application on the SDL platform with SDL's Cocoa
  // driver and a window with a menu bar (File: Open with Command+O, a
  // separator, Recent with "a.txt" marked, Quit disabled); NSApp's main
  // menu once the window's menus are there; "Open" performed through it.
  // Success criteria: The main menu has the application menu first (its
  // last entry quits with Command+Q), then File with Open (key "o",
  // Command), a separator, Recent with "a.txt" checked, Quit disabled;
  // performing Open sends its message once; the bar is hidden in the
  // window. Skipped without a window server.
  // Why it matters: Mac programs have their menus at the top of the
  // screen (module P3); a program written for Haiku's menu bar must get
  // there without changes and react to its menus there.
  //
  // Given
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "cocoa");
  auto platform = SdlPlatform::create();
  if (!platform.has_value()) {
    GTEST_SKIP() << "no Cocoa video: " << platform.error().message;
  }
  SdlPlatform* raw = platform->get();
  Application app("application/x-vnd.ngui-cocoa-menu-test");
  app.set_pulse_rate(Clock::Time::zero());
  (void)app.use_platform(std::move(*platform));
  std::atomic<int> opened = 0;
  std::atomic<int> hidden = -1;
  bool found = false;
  std::string quitTitle;
  std::string quitKey;
  std::string openKey;
  bool open_command = false;
  bool separator = false;
  bool marked = false;
  bool quit_disabled = false;

  // When
  std::thread steps([&] {
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    // until run() has made the platform the current one: the
    // application's messenger is valid before, but a window made then
    // gets no Cocoa window
    while (ngui::platform::extension::current() != raw &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(10ms);
    }
    auto owned = std::make_unique<MenuWindow>(opened, hidden);
    owned->show();
    const Messenger window = *Looper::run(std::move(owned));
    const auto on_main = [raw](std::function<void()> work) {
      std::promise<void> done;
      raw->run_on_main_thread([&work, &done] {
        work();
        done.set_value();
      });
      done.get_future().wait();
    };
    while (!found && std::chrono::steady_clock::now() < deadline) {
      on_main([&] {
        NSMenu* bar = NSApp.mainMenu;
        if (bar.numberOfItems < 2 || ![[bar itemAtIndex:1].title isEqualToString:@"File"]) {
          return;
        }
        found = true;
        NSMenu* application = [bar itemAtIndex:0].submenu;
        NSMenuItem* quit = [application itemAtIndex:application.numberOfItems - 1];
        quitTitle = Utf8(quit.title);
        quitKey = Utf8(quit.keyEquivalent);
        NSMenu* file = [bar itemAtIndex:1].submenu;
        NSMenuItem* open = [file itemAtIndex:0];
        openKey = Utf8(open.keyEquivalent);
        open_command = (open.keyEquivalentModifierMask & NSEventModifierFlagCommand) != 0;
        separator = [file itemAtIndex:1].isSeparatorItem;
        marked = [[file itemAtIndex:2].submenu itemAtIndex:0].state == NSControlStateValueOn;
        quit_disabled = ![file itemAtIndex:3].enabled;
        [file performActionForItemAtIndex:0];
      });
      if (!found) {
        std::this_thread::sleep_for(50ms);
      }
    }
    while (found && opened == 0 && std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(10ms);
    }
    (void)window.send_message(msg_check_bar);
    while (hidden < 0 && std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(10ms);
    }
    (void)app_messenger().send_message(msg_quit_requested);
  });
  (void)app.run();
  steps.join();

  // Then
  ASSERT_TRUE(found);
  EXPECT_TRUE(quitTitle.starts_with("Quit ")) << quitTitle;
  EXPECT_EQ(quitKey, "q");
  EXPECT_EQ(openKey, "o");
  EXPECT_TRUE(open_command);
  EXPECT_TRUE(separator);
  EXPECT_TRUE(marked);
  EXPECT_TRUE(quit_disabled);
  EXPECT_EQ(opened, 1);
  EXPECT_EQ(hidden, 1);
}

}  // namespace
