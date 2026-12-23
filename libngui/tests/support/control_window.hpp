/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "support/fixed_text_system.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace ngui::test {

// A running window on the headless platform with the fixed text system,
// driven: \a build fills it before it runs, and it is shown and active.
// For the tests of controls that need the window's thread, its current
// message (the buttons and modifiers of an event) or its focus.
class ControlWindow {
 public:
  ControlWindow(std::string_view title, gfx::Rect frame,
                const std::function<void(Window&)>& build)
      : title_(title), app_("application/x-vnd.ngui-control-window-test") {
    text::TextSystem::set_default(&text_);
    (void)app_.use_platform(std::make_unique<platform::HeadlessPlatform>());
    driver_ = std::make_unique<Driver>(app_);
    auto window = std::make_unique<Window>(frame, title_);
    build(*window);
    window->show();
    window_ = *Looper::run(std::move(window));
    (void)driver_->wait_for_idle();
    Message activated(msg_window_activated);
    (void)activated.add_bool("active", true);
    EXPECT_TRUE(window_.send_message(activated).has_value());
    (void)driver_->wait_for_idle();
  }

  ~ControlWindow() {
    (void)window_.send_message(msg_quit_requested);
    EXPECT_TRUE(
        window_.wait_for_looper_quit(std::chrono::seconds(5)).has_value());
    driver_.reset();
    text::TextSystem::set_default(nullptr);
  }
  ControlWindow(const ControlWindow&) = delete;
  ControlWindow& operator=(const ControlWindow&) = delete;
  ControlWindow(ControlWindow&&) = delete;
  ControlWindow& operator=(ControlWindow&&) = delete;

  Driver& drive() { return *driver_; }

  WindowRef window() { return driver_->window(title_); }

  [[nodiscard]] Messenger messenger() const { return window_; }

  // \a work with the view \a name as a \a T on the window's thread; its
  // result. The window is idle afterwards.
  template <typename T, typename Work>
  auto with(std::string_view name, Work work) {
    auto result = window().find(name).with<T>(std::move(work));
    EXPECT_TRUE(result.has_value()) << "no view " << name;
    (void)driver_->wait_for_idle();
    // the expectation above reports a missing view; value() then throws
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
    return std::move(result).value();
  }

  // A click with \a buttons at \a where in the window; the window is idle
  // afterwards.
  void click(gfx::Point where, MouseButtons buttons = MouseButton::primary) {
    EXPECT_TRUE(Driver::click_at(window(), where, buttons).has_value());
    (void)driver_->wait_for_idle();
  }

  // The key \a key with \a modifiers to the focused view; the window is
  // idle afterwards.
  void key(char key, ModifierFlags modifiers = {}) {
    EXPECT_TRUE(driver_->key(key, modifiers).has_value());
    (void)driver_->wait_for_idle();
  }

  // \a message sent to the window and handled.
  void send(const Message& message) {
    EXPECT_TRUE(window_.send_message(message).has_value());
    (void)driver_->wait_for_idle();
  }

 private:
  FixedTextSystem text_;
  std::string title_;
  Application app_;
  std::unique_ptr<Driver> driver_;
  Messenger window_;
};

}  // namespace ngui::test
