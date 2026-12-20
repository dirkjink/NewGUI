/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// ngui::sdl3 as an application gets it, with SDL hidden in it (ADR-072).
// Unlike tests/sdl3/, these sources include no SDL header.
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl_platform.hpp>

#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <future>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <stdio.h>  // NOLINT(modernize-deprecated-headers): popen()

using namespace ngui;
using namespace ngui::platform;
using namespace std::chrono_literals;

namespace {

// Runs \a command through the shell and returns its exit status and what it
// printed on both streams.
std::pair<int, std::string> run_shell(const std::string& command) {
  std::string output;
  FILE* pipe = popen((command + " 2>&1").c_str(), "r");
  if (pipe == nullptr) {
    return {-1, output};
  }
  std::array<char, 4096> buffer{};
  while (std::fgets(buffer.data(), buffer.size(), pipe) != nullptr) {
    output += buffer.data();
  }
  return {pclose(pipe), output};
}

}  // namespace

TEST(SdlHiddenTest, AnApplicationRunsOnTheHiddenSdl) {
  // What is tested: ngui::sdl3 with SDL's symbols made local: the SDL
  // platform created and run as an application's main loop with SDL's
  // offscreen driver; its screens asked and a window created, shown and
  // closed from another thread; the application asked to quit.
  // Success criteria: The platform starts with the driver "offscreen" and
  // reports a screen; the window is created; run() returns after
  // msg_quit_requested.
  // Why it matters: Hiding SDL merges the platform and SDL into one object;
  // the platform must work in it as it does beside a visible SDL.
  //
  // Given
  std::promise<SdlPlatform*> started;
  std::atomic<bool> ended = false;
  std::thread main([&started, &ended] {
    auto platform = SdlPlatform::create();
    if (!platform.has_value()) {
      started.set_value(nullptr);
      return;
    }
    SdlPlatform* raw = platform->get();
    Application app("application/x-vnd.ngui-sdl-hidden-test");
    app.set_pulse_rate(Clock::Time::zero());
    (void)app.use_platform(std::move(*platform));
    started.set_value(raw);
    (void)app.run();
    ended = true;
  });
  SdlPlatform* platform = started.get_future().get();
  if (platform == nullptr) {
    main.join();
    FAIL() << "SdlPlatform::create() failed";
  }
  // run() makes the platform the current one and the application's
  // messenger valid only after the thread has signaled.
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while ((extension::current() != platform || !app_messenger().is_valid()) &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }

  // When
  const std::string driver(ngui::platform::SdlPlatform::video_driver());
  const std::vector<extension::DisplayInfo> displays = platform->displays();
  extension::WindowSpec spec;
  spec.title = "hidden";
  spec.frame = {10, 20, 110, 120};
  auto window = platform->create_platform_window(spec);
  const bool created = window.has_value() && *window != nullptr;
  if (created) {
    (*window)->show();
    window->reset();
  }
  (void)app_messenger().send_message(msg_quit_requested);
  main.join();

  // Then
  EXPECT_EQ(driver, "offscreen");
  EXPECT_FALSE(displays.empty());
  EXPECT_TRUE(created);
  EXPECT_TRUE(ended);
}

TEST(SdlHiddenTest, AnApplicationThatCallsSdlDoesNotLink) {
  // What is tested: Building ngui_sdl3_probe, a program that uses
  // ngui::sdl3 and also calls SDL_Init() itself (declared by hand, as no
  // SDL header reaches it), with the build of these tests.
  // Success criteria: The build fails, and the linker names SDL_Init as
  // undefined.
  // Why it matters: SDL belongs to the platform layer (ADR-072); an
  // application that calls it bypasses Application and Window. With SDL
  // hidden, it cannot do so by accident.
  //
  // Given
  const std::string command = std::string("LC_ALL=C \"") + LIBNGUI_TEST_CMAKE +
                              "\" --build \"" + LIBNGUI_TEST_BUILD_DIR +
                              "\" --target ngui_sdl3_probe";

  // When
  const auto [status, output] = run_shell(command);

  // Then
  EXPECT_NE(status, 0) << output;
  // GNU ld: "undefined reference to `SDL_Init'", lld: "undefined symbol:
  // SDL_Init", Apple's ld: "\"_SDL_Init\", referenced from".
  const bool named =
      output.find("reference to `SDL_Init'") != std::string::npos ||
      output.find("undefined symbol: SDL_Init") != std::string::npos ||
      output.find("\"_SDL_Init\", referenced from") != std::string::npos;
  EXPECT_TRUE(named) << output;
}
