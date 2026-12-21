/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/messenger.hpp>

#include <chrono>
#include <future>
#include <thread>

namespace ngui::test {

// Runs an application on a thread of its own and ends it, also when an
// ASSERT_* leaves the test: a std::thread destroyed while it runs ends the
// process. Declared after the application.
class ApplicationRunner {
 public:
  explicit ApplicationRunner(Application& app)
      : thread_([this, &app] {
          (void)app.run();
          ended_.set_value();
        }) {}

  ~ApplicationRunner() { finish(); }

  ApplicationRunner(const ApplicationRunner&) = delete;
  ApplicationRunner& operator=(const ApplicationRunner&) = delete;
  ApplicationRunner(ApplicationRunner&&) = delete;
  ApplicationRunner& operator=(ApplicationRunner&&) = delete;

  // Asks the application to quit and waits for its thread; nothing the second
  // time. A window that refuses leaves the thread running, which ends the
  // process as the runner goes: better than a test that hangs.
  void finish() {
    if (!thread_.joinable()) {
      return;
    }
    (void)app_messenger().send_message(msg_quit_requested);
    if (has_ended_.wait_for(std::chrono::seconds(30)) ==
        std::future_status::ready) {
      thread_.join();
    }
  }

 private:
  std::promise<void> ended_;
  std::future<void> has_ended_ = ended_.get_future();
  std::thread thread_;
};

}  // namespace ngui::test
