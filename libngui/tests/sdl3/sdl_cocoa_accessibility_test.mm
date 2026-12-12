/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// NSAccessibility on macOS through AccessKit's adapter (toolkit scope 11.3):
// with SDL's Cocoa driver, whose windows are NSWindows. Cocoa wants the
// process's main thread, so the application runs on the test's own thread
// and the test steps on another one; without a window server (a machine
// without a login session) the test is skipped.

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
#include <libngui/widgets/button.hpp>
#include <libngui/window.hpp>

#include "support/scoped_environment.hpp"

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_pressed = 0x70726573;  // 'pres'

// A window "Accessible" with the button "Press me", counting its presses.
class ButtonWindow : public Window {
 public:
  explicit ButtonWindow(std::atomic<int>& presses)
      : Window({200, 200, 420, 300}, "Accessible", WindowLook::titled), presses_(presses) {
    add_child(std::make_unique<widgets::Button>(gfx::Rect{20, 20, 200, 60}, "press", "Press me",
                                                std::make_unique<Message>(msg_pressed)));
  }

  void message_received(Message* message) override {
    if (message->what == msg_pressed) {
      presses_++;
      return;
    }
    Window::message_received(message);
  }

 private:
  std::atomic<int>& presses_;
};

// The first element below \a element (depth first, at most \a depth levels)
// that is a button named \a name.
id find_button(id element, NSString* name, int depth) {
  if (depth < 0 || element == nil) {
    return nil;
  }
  if ([element respondsToSelector:@selector(accessibilityRole)] &&
      [[element accessibilityRole] isEqualToString:NSAccessibilityButtonRole] &&
      (([element respondsToSelector:@selector(accessibilityTitle)] &&
        [[element accessibilityTitle] isEqual:name]) ||
       ([element respondsToSelector:@selector(accessibilityLabel)] &&
        [[element accessibilityLabel] isEqual:name]))) {
    return element;
  }
  if (![element respondsToSelector:@selector(accessibilityChildren)]) {
    return nil;
  }
  for (id child in [element accessibilityChildren]) {
    if (id found = find_button(child, name, depth - 1)) {
      return found;
    }
  }
  return nil;
}

TEST(SdlCocoaAccessibilityTest, VoiceOverFindsAndPressesAButton) {
  // What is tested: An application on the SDL platform with SDL's Cocoa
  // driver, a window with the button "Press me"; its content view asked
  // for its accessibility children as VoiceOver asks (which starts
  // AccessKit's adapter), until the window's tree arrives; the button
  // found there pressed through NSAccessibility.
  // Success criteria: The content view has an element with the role
  // NSAccessibilityButtonRole named "Press me"; accessibilityPerformPress
  // on it succeeds and the button sends its message once. Skipped
  // without a window server.
  // Why it matters: On macOS screen readers see and work an application
  // through NSAccessibility; AccessKit's adapter must hang the window's
  // tree into the NSWindow SDL made, and its actions must reach the
  // views.
  //
  // Given
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "cocoa");
  auto platform = SdlPlatform::create();
  if (!platform.has_value()) {
    GTEST_SKIP() << "no Cocoa video: " << platform.error().message;
  }
  SdlPlatform* raw = platform->get();
  Application app("application/x-vnd.ngui-cocoa-test");
  app.set_pulse_rate(Clock::Time::zero());
  (void)app.use_platform(std::move(*platform));
  std::atomic<int> presses = 0;
  bool found = false;
  bool pressed = false;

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
    auto window = std::make_unique<ButtonWindow>(presses);
    window->show();
    (void)Looper::run(std::move(window));
    // on the main thread, as AppKit wants: until the tree is there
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
        for (NSWindow* nsWindow in [NSApp windows]) {
          if (![[nsWindow title] isEqualToString:@"Accessible"]) {
            continue;
          }
          if (id button = find_button([nsWindow contentView], @"Press me", 8)) {
            found = true;
            pressed = [button accessibilityPerformPress];
          }
        }
      });
      if (!found) {
        std::this_thread::sleep_for(50ms);
      }
    }
    while (found && presses == 0 && std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(10ms);
    }
    (void)app_messenger().send_message(msg_quit_requested);
  });
  (void)app.run();
  steps.join();

  // Then
  EXPECT_TRUE(found);
  EXPECT_TRUE(pressed);
  EXPECT_EQ(presses, 1);
}

}  // namespace
