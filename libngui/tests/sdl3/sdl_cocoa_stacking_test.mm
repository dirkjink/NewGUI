/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Window::send_behind() with SDL's Cocoa windows: their order as AppKit
// keeps it (NSApp.orderedWindows, front to back). The application runs on
// the test's main thread, as Cocoa requires.

#include "stack_window.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/looper.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/sdl_platform.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <thread>

#import <AppKit/AppKit.h>

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

// The place of the window titled \a title in NSApp.orderedWindows (front
// to back), -1 if it is not there. On the main thread.
NSInteger place_of(NSString* title) {
  NSArray<NSWindow*>* windows = NSApp.orderedWindows;
  for (NSUInteger i = 0; i < windows.count; i++) {
    if ([windows[i].title isEqualToString:title]) {
      return static_cast<NSInteger>(i);
    }
  }
  return -1;
}

TEST(SdlCocoaStackingTest, WindowsGoBehindOthers) {
  // What is tested: SDL's Cocoa driver; two shown windows; the second
  // sent behind the first, then the first sent behind all.
  // Success criteria: send_behind() succeeds both times; in AppKit's
  // order the second is then behind the first, and after that the first
  // behind the second. Skipped without a window server.
  // Why it matters: SDL cannot restack windows; NewGUI orders them with
  // orderWindow:relativeTo: so that Haiku's SendBehind() works on macOS.
  //
  // Given
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "cocoa");
  auto platform = SdlPlatform::create();
  if (!platform.has_value()) {
    GTEST_SKIP() << "no Cocoa video: " << platform.error().message;
  }
  SdlPlatform* raw = platform->get();
  Application app("application/x-vnd.ngui-cocoa-stacking-test");
  app.set_pulse_rate(Clock::Time::zero());
  (void)app.use_platform(std::move(*platform));
  bool shown = false;
  bool two_sent = false;
  bool two_behind = false;
  bool one_sent = false;
  bool one_behind = false;

  // When
  std::thread steps([&] {
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    // until run() has made the platform the current one: a window made
    // before gets no Cocoa window
    while (ngui::platform::extension::current() != raw &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(10ms);
    }
    const auto on_main = [raw](std::function<void()> work) {
      std::promise<void> done;
      raw->run_on_main_thread([&work, &done] {
        work();
        done.set_value();
      });
      done.get_future().wait();
    };
    // whether \a lower is behind \a upper, waited for
    const auto behind = [&](NSString* lower, NSString* upper) {
      bool is = false;
      while (!is && std::chrono::steady_clock::now() < deadline) {
        on_main([&] {
          const NSInteger lower_at = place_of(lower);
          const NSInteger upper_at = place_of(upper);
          is = lower_at >= 0 && upper_at >= 0 && lower_at > upper_at;
        });
        if (!is) {
          std::this_thread::sleep_for(20ms);
        }
      }
      return is;
    };
    auto owned_one = std::make_unique<StackWindow>(gfx::Rect{100, 100, 300, 200}, "One");
    owned_one->show();
    const Messenger one = *Looper::run(std::move(owned_one));
    auto owned_two = std::make_unique<StackWindow>(gfx::Rect{150, 150, 350, 250}, "Two");
    owned_two->show();
    const Messenger two = *Looper::run(std::move(owned_two));
    while (!shown && std::chrono::steady_clock::now() < deadline) {
      on_main([&] { shown = place_of(@"One") >= 0 && place_of(@"Two") >= 0; });
      if (!shown) {
        std::this_thread::sleep_for(20ms);
      }
    }
    two_sent = ask_send_behind(two, one);
    two_behind = behind(@"Two", @"One");
    one_sent = ask_send_behind(one, Messenger());
    one_behind = behind(@"One", @"Two");
    (void)one.send_message(msg_quit_requested);
    EXPECT_TRUE(one.wait_for_looper_quit(5s).has_value());
    (void)two.send_message(msg_quit_requested);
    EXPECT_TRUE(two.wait_for_looper_quit(5s).has_value());
    (void)app_messenger().send_message(msg_quit_requested);
  });
  (void)app.run();
  steps.join();

  // Then
  ASSERT_TRUE(shown);
  EXPECT_TRUE(two_sent);
  EXPECT_TRUE(two_behind);
  EXPECT_TRUE(one_sent);
  EXPECT_TRUE(one_behind);
}

}  // namespace
