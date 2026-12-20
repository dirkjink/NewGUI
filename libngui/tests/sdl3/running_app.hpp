/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The application of the SDL platform tests.

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/sdl_platform.hpp>

#include <SDL3/SDL.h>

#include <atomic>
#include <chrono>
#include <functional>
#include <future>
#include <thread>
#include <utility>

namespace ngui::test {

// An application with the SDL platform, run on a thread of the test as on
// a main thread. SDL is initialized on that thread, as it must be; the
// test thread uses the platform as any other thread of a program would.
class RunningApp {
 public:
  // \a app_activated hears app_activated() on the main thread.
  explicit RunningApp(std::function<void(bool)> app_activated = {}) {
    std::promise<platform::SdlPlatform*> started;
    thread_ = std::thread(
        [this, &started, app_activated = std::move(app_activated)]() mutable {
          auto platform = platform::SdlPlatform::create();
          if (!platform.has_value()) {
            started.set_value(nullptr);
            return;
          }
          platform::SdlPlatform* raw = platform->get();
          HookedApp app(std::move(app_activated));
          app.set_pulse_rate(Clock::Time::zero());
          (void)app.use_platform(std::move(*platform));
          started.set_value(raw);
          (void)app.run();
          ended_ = true;
        });
    platform_ = started.get_future().get();
    // run() makes the platform the current one only after the thread
    // has signaled; the system clipboard, cursors and dialogs reach
    // it through platform::extension::current().
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (platform_ != nullptr &&
           platform::extension::current() != platform_ &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::yield();
    }
  }

  ~RunningApp() {
    if (platform_ != nullptr && !ended_) {
      const Messenger app = wait_for_app();
      (void)app.send_message(msg_quit_requested);
    }
    thread_.join();
  }

  RunningApp(const RunningApp&) = delete;
  RunningApp& operator=(const RunningApp&) = delete;
  RunningApp(RunningApp&&) = delete;
  RunningApp& operator=(RunningApp&&) = delete;

  [[nodiscard]] platform::SdlPlatform* platform() const { return platform_; }

  // Runs \a work on the main thread and waits for it.
  template <typename Work>
  auto on_main(Work work) -> decltype(work()) {
    std::packaged_task<decltype(work())()> task(std::move(work));
    auto result = task.get_future();
    platform_->run_on_main_thread([&task] { task(); });
    return result.get();
  }

  // Whether the application's run() returned within \a timeout.
  bool wait_for_end(std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (!ended_ && std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return ended_;
  }

  // Puts SDL_EVENT_QUIT into SDL's queue, as SIGTERM does.
  void push_quit() {
    (void)on_main([] {
      SDL_Event quit{};
      quit.type = SDL_EVENT_QUIT;
      return SDL_PushEvent(&quit);
    });
  }

 private:
  class HookedApp : public Application {
   public:
    explicit HookedApp(std::function<void(bool)> app_activated)
        : Application("application/x-vnd.ngui-sdl-test"),
          app_activated_(std::move(app_activated)) {}

    void app_activated(bool active) override {
      if (app_activated_) {
        app_activated_(active);
      }
    }

   private:
    std::function<void(bool)> app_activated_;
  };

  static Messenger wait_for_app() {
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!app_messenger().is_valid() &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::yield();
    }
    return app_messenger();
  }

  std::thread thread_;
  platform::SdlPlatform* platform_ = nullptr;
  std::atomic<bool> ended_ = false;
};

}  // namespace ngui::test
