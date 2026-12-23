/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Window::send_behind() with SDL's Win32 windows: the windows' Z order as
// Windows keeps it.

#include "running_app.hpp"
#include "stack_window.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/window.hpp>

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <chrono>
#include <cstring>
#include <memory>
#include <thread>

#ifndef NOMINMAX
#  define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// The HWND of SDL's window titled \a title, nullptr if there is none yet.
HWND handle_of(RunningApp& app, const char* title) {
  return app.on_main([title] {
    HWND found = nullptr;
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    for (int i = 0; windows != nullptr && i < count; i++) {
      const char* own = SDL_GetWindowTitle(windows[i]);
      if (own != nullptr && std::strcmp(own, title) == 0) {
        found = static_cast<HWND>(SDL_GetPointerProperty(
            SDL_GetWindowProperties(windows[i]),
            SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
      }
    }
    SDL_free(windows);
    return found;
  });
}

// Whether \a lower comes after \a upper in the Z order (behind it).
bool is_behind(HWND lower, HWND upper) {
  for (HWND next = GetWindow(upper, GW_HWNDNEXT); next != nullptr;
       next = GetWindow(next, GW_HWNDNEXT)) {
    if (next == lower) {
      return true;
    }
  }
  return false;
}

TEST(WinStackingTest, WindowsGoBehindOthers) {
  // What is tested: SDL's Win32 driver; two shown windows; the second
  // sent behind the first, then the first sent behind all.
  // Success criteria: send_behind() succeeds both times; in Windows' Z
  // order the second is then behind the first, and after that the first
  // behind the second.
  // Why it matters: SDL cannot restack windows; NewGUI restacks them with
  // SetWindowPos() so that Haiku's SendBehind() works on Windows.
  //
  // Given
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "windows");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no Win32 video";
  }
  auto owned_one =
      std::make_unique<StackWindow>(gfx::Rect{100, 100, 300, 200}, "One");
  owned_one->show();
  const Messenger one = *Looper::run(std::move(owned_one));
  auto owned_two =
      std::make_unique<StackWindow>(gfx::Rect{150, 150, 350, 250}, "Two");
  owned_two->show();
  const Messenger two = *Looper::run(std::move(owned_two));
  HWND one_handle = nullptr;
  HWND two_handle = nullptr;
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while ((one_handle == nullptr || two_handle == nullptr) &&
         std::chrono::steady_clock::now() < deadline) {
    one_handle = handle_of(app, "One");
    two_handle = handle_of(app, "Two");
    std::this_thread::sleep_for(20ms);
  }
  const auto wait_until_behind = [](HWND lower, HWND upper) {
    const auto until = std::chrono::steady_clock::now() + 5s;
    while (!is_behind(lower, upper) &&
           std::chrono::steady_clock::now() < until) {
      std::this_thread::sleep_for(20ms);
    }
    return is_behind(lower, upper);
  };

  // When
  const bool two_sent = ask_send_behind(two, one);
  const bool two_behind = wait_until_behind(two_handle, one_handle);
  const bool one_sent = ask_send_behind(one, Messenger());
  const bool one_behind = wait_until_behind(one_handle, two_handle);
  (void)one.send_message(msg_quit_requested);
  EXPECT_TRUE(one.wait_for_looper_quit(5s).has_value());
  (void)two.send_message(msg_quit_requested);
  EXPECT_TRUE(two.wait_for_looper_quit(5s).has_value());

  // Then
  ASSERT_NE(one_handle, nullptr);
  ASSERT_NE(two_handle, nullptr);
  EXPECT_TRUE(two_sent);
  EXPECT_TRUE(two_behind);
  EXPECT_TRUE(one_sent);
  EXPECT_TRUE(one_behind);
}

}  // namespace
