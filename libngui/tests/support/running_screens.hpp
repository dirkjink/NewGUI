/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "support/fake_platform.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

namespace ngui::test {

// An application that runs on the fake platform with the given screens until
// the destructor ends it.
class RunningScreens {
 public:
  explicit RunningScreens(std::vector<platform::extension::DisplayInfo> screens)
      : app_("application/x-vnd.ngui-screens-test") {
    app_.set_pulse_rate(Clock::Time::zero());
    auto platform = std::make_unique<FakePlatform>();
    platform->screens = std::move(screens);
    EXPECT_TRUE(app_.use_platform(std::move(platform)).has_value());
    runner_ = std::thread([this] { (void)app_.run(); });
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (platform::extension::current() == nullptr &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::yield();
    }
  }

  ~RunningScreens() {
    (void)app_messenger().send_message(msg_quit_requested);
    runner_.join();
  }
  RunningScreens(const RunningScreens&) = delete;
  RunningScreens& operator=(const RunningScreens&) = delete;
  RunningScreens(RunningScreens&&) = delete;
  RunningScreens& operator=(RunningScreens&&) = delete;

 private:
  Application app_;
  std::thread runner_;
};

}  // namespace ngui::test
