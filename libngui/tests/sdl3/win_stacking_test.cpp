/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// BWindow::SendBehind() with SDL's Win32 windows: the windows' Z order as
// Windows keeps it.

#include <chrono>
#include <cstring>
#include <memory>
#include <thread>

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/window.hpp>

#include "running_app.hpp"
#include "stack_window.hpp"
#include "support/scoped_environment.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
// windows.h's macros would turn Messenger::send_message() into
// SendMessageA() and Looper::dispatch_message() into DispatchMessageA()
#ifdef send_message
#undef send_message
#endif
#ifdef dispatch_message
#undef dispatch_message
#endif

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// The HWND of SDL's window titled \a title, nullptr if there is none yet.
HWND HandleOf(RunningApp& app, const char* title) {
  return app.OnMain([title] {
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
bool IsBehind(HWND lower, HWND upper) {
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
  // Success criteria: SendBehind() succeeds both times; in Windows' Z
  // order the second is then behind the first, and after that the first
  // behind the second.
  // Why it matters: SDL cannot restack windows; NewGUI restacks them with
  // SetWindowPos() so that Haiku's SendBehind() works on Windows.
  //
  // Given
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "windows");
  RunningApp app;
  if (app.Platform() == nullptr) {
    GTEST_SKIP() << "no Win32 video";
  }
  auto ownedOne =
      std::make_unique<StackWindow>(gfx::Rect{100, 100, 300, 200}, "One");
  ownedOne->Show();
  const Messenger one = *Looper::run(std::move(ownedOne));
  auto ownedTwo =
      std::make_unique<StackWindow>(gfx::Rect{150, 150, 350, 250}, "Two");
  ownedTwo->Show();
  const Messenger two = *Looper::run(std::move(ownedTwo));
  HWND oneHandle = nullptr;
  HWND twoHandle = nullptr;
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while ((oneHandle == nullptr || twoHandle == nullptr) &&
         std::chrono::steady_clock::now() < deadline) {
    oneHandle = HandleOf(app, "One");
    twoHandle = HandleOf(app, "Two");
    std::this_thread::sleep_for(20ms);
  }
  const auto waitUntilBehind = [](HWND lower, HWND upper) {
    const auto until = std::chrono::steady_clock::now() + 5s;
    while (!IsBehind(lower, upper) &&
           std::chrono::steady_clock::now() < until) {
      std::this_thread::sleep_for(20ms);
    }
    return IsBehind(lower, upper);
  };

  // When
  const bool twoSent = AskSendBehind(two, one);
  const bool twoBehind = waitUntilBehind(twoHandle, oneHandle);
  const bool oneSent = AskSendBehind(one, Messenger());
  const bool oneBehind = waitUntilBehind(oneHandle, twoHandle);
  (void)one.send_message(msg_quit_requested);
  (void)one.wait_for_looper_quit(5s);
  (void)two.send_message(msg_quit_requested);
  (void)two.wait_for_looper_quit(5s);

  // Then
  ASSERT_NE(oneHandle, nullptr);
  ASSERT_NE(twoHandle, nullptr);
  EXPECT_TRUE(twoSent);
  EXPECT_TRUE(twoBehind);
  EXPECT_TRUE(oneSent);
  EXPECT_TRUE(oneBehind);
}

}  // namespace
