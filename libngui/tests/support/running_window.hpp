/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// A window that runs for the duration of a test, without an application and
// a platform, and the events a test sends it. A test derives its own class
// from RunningWindow for what it asks the window, before it from FixedText and
// TestClock if it needs them, which then outlive the window. With a platform
// and a test::Driver: ControlWindow (support/control_window.hpp).

#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/text_system.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace ngui::test {

// The fixed text system as the default one.
struct FixedText {
  FixedTextSystem fixed_text;
  ScopedDefault<text::TextSystem> scoped_text{&fixed_text};
};

// A clock the test moves as the default one.
struct TestClock {
  ManualClock manual_clock;
  ScopedDefault<Clock> scoped_clock{&manual_clock};
};

class RunningWindow {
 public:
  explicit RunningWindow(std::unique_ptr<Looper> window)
      : window_(*Looper::run(std::move(window))) {}

  // Closes the window; the test fails if its thread does not end.
  ~RunningWindow() {
    (void)window_.send_message(msg_quit_requested);
    EXPECT_TRUE(
        window_.wait_for_looper_quit(std::chrono::seconds(5)).has_value());
  }
  RunningWindow(const RunningWindow&) = delete;
  RunningWindow& operator=(const RunningWindow&) = delete;
  RunningWindow(RunningWindow&&) = delete;
  RunningWindow& operator=(RunningWindow&&) = delete;

  [[nodiscard]] const Messenger& messenger() const { return window_; }

  void send(const Message& message) const {
    EXPECT_TRUE(window_.send_message(message).has_value());
  }
  void send(std::uint32_t what) const { send(Message(what)); }

  void activate(bool active) const {
    Message message(msg_window_activated);
    (void)message.add_bool("active", active);
    send(message);
  }

  void mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons,
             ModifierFlags modifiers = {}) const {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    (void)add_modifiers(message, modifiers);
    send(message);
  }

  void click(gfx::Point where, ModifierFlags modifiers = {}) const {
    mouse(msg_mouse_down, where, 1, modifiers);
    mouse(msg_mouse_up, where, 0, modifiers);
  }

  // The key whose bytes are \a bytes goes down.
  void key(std::string_view bytes, ModifierFlags modifiers = {}) const {
    Message message(msg_key_down);
    (void)message.add_string("bytes", bytes);
    (void)add_modifiers(message, modifiers);
    send(message);
  }
  void key(char byte, ModifierFlags modifiers = {}) const {
    key(std::string(1, byte), modifiers);
  }

 private:
  Messenger window_;
};

}  // namespace ngui::test
