/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// What the application learns about itself: whether it is active
// (app_activated(), Haiku's B_APP_ACTIVATED), its windows by index
// (window_at()), what identifies it (get_app_info()) and which files it is to
// open (refs_received(), Haiku's B_REFS_RECEIVED).

#include "support/pixel_backend.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

// An application that keeps what app_activated() was told, and the thread
// it was told on.
class ActivationApp : public Application {
 public:
  ActivationApp() : Application("application/x-vnd.ngui-activation-test") {}

  void app_activated(bool active) override {
    const std::scoped_lock lock(lock_);
    calls_.push_back(active);
    thread_ = std::this_thread::get_id();
  }

  // What app_activated() was told since the last call, oldest first.
  std::vector<bool> take_calls() {
    const std::scoped_lock lock(lock_);
    return std::exchange(calls_, {});
  }

  std::thread::id called_on() const {
    const std::scoped_lock lock(lock_);
    return thread_;
  }

 private:
  mutable std::mutex lock_;
  std::vector<bool> calls_;
  std::thread::id thread_;
};

// A shown window titled \a title, running.
Messenger show_window(const char* title, float left) {
  auto window = std::make_unique<Window>(gfx::Rect{left, 100, left + 100, 200},
                                         title, WindowLook::titled);
  (void)window->use_backend(std::make_unique<PixelBackend>());
  window->show();
  return *Looper::run(std::move(window));
}

TEST(ApplicationActivationTest, TheApplicationHearsWhenItsFocusComesAndGoes) {
  // What is tested: Two windows of an application on the headless
  // platform: none active, then one activated, then the other, then the
  // user switching to another application (deactivate_all()), then the
  // first window activated again and closed while active.
  // Success criteria: app_activated() is told true, false, true, false, on
  // the application's thread: once each time the focus enters the
  // application's windows or leaves them, not when it moves from one of
  // its windows to the other.
  // Why it matters: Haiku's applications react to B_APP_ACTIVATED (a
  // floating palette hides, a clock stops ticking); a focus move inside
  // the application must not look like leaving it.
  //
  // Given
  const TestEnvironment environment;
  ActivationApp app;
  Driver driver(app);
  ASSERT_TRUE(driver.init_check().has_value());
  const Messenger one = show_window("One", 0);
  const Messenger two = show_window("Two", 200);
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  driver.platform().deactivate_all();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  (void)app.take_calls();
  HeadlessWindow* first = driver.window("One").platform_window();
  HeadlessWindow* second = driver.window("Two").platform_window();
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);

  // When
  first->activate();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  second->activate();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::vector<bool> after_move = app.take_calls();
  driver.platform().deactivate_all();
  driver.platform().deactivate_all();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::vector<bool> after_leaving = app.take_calls();
  driver.window("One").platform_window()->activate();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  ASSERT_TRUE(one.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(one.wait_for_looper_quit(5s).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::vector<bool> after_closing = app.take_calls();

  // Then
  EXPECT_EQ(after_move, std::vector<bool>{true});
  EXPECT_EQ(after_leaving, std::vector<bool>{false});
  EXPECT_EQ(after_closing, (std::vector<bool>{true, false}));
  EXPECT_EQ(app.called_on(), app.thread());
  (void)two.send_message(msg_quit_requested);
  EXPECT_TRUE(two.wait_for_looper_quit(5s).has_value());
}

TEST(ApplicationActivationTest, WindowsByIndexAndTheApplicationsIdentity) {
  // What is tested: window_at() of a running application with two windows,
  // at 0, 1, 2 and -1; get_app_info().
  // Success criteria: window_at() gives the windows in the order they were
  // made (as windows()), an invalid messenger outside; the info has the
  // signature, this process's id (positive), the application's thread and
  // the test executable.
  // Why it matters: Haiku's code walks its windows with WindowAt() and
  // identifies itself with GetAppInfo() (signature, team, ref).
  //
  // Given
  const TestEnvironment environment;
  ActivationApp app;
  Driver driver(app);
  ASSERT_TRUE(driver.init_check().has_value());
  const Messenger one = show_window("One", 0);
  const Messenger two = show_window("Two", 200);
  ASSERT_TRUE(driver.wait_for_idle().has_value());

  // When
  const Messenger at0 = Application::window_at(0);
  const Messenger at1 = Application::window_at(1);
  const Messenger at2 = Application::window_at(2);
  const Messenger at_minus = Application::window_at(-1);
  const AppInfo info = app.get_app_info();

  // Then
  EXPECT_EQ(at0, one);
  EXPECT_EQ(at1, two);
  EXPECT_FALSE(at2.is_valid());
  EXPECT_FALSE(at_minus.is_valid());
  EXPECT_EQ(info.signature, "application/x-vnd.ngui-activation-test");
  EXPECT_GT(info.process, 0);
  EXPECT_EQ(info.thread, app.thread());
  EXPECT_NE(info.thread, std::thread::id());
  EXPECT_NE(info.executable.filename().string().find("libngui-tests.api"),
            std::string::npos)
      << info.executable;
  (void)one.send_message(msg_quit_requested);
  EXPECT_TRUE(one.wait_for_looper_quit(5s).has_value());
  (void)two.send_message(msg_quit_requested);
  EXPECT_TRUE(two.wait_for_looper_quit(5s).has_value());
}

// An application that keeps the paths each refs_received() was given.
class RefsApp : public Application {
 public:
  RefsApp() : Application("application/x-vnd.ngui-refs-test") {}

  void refs_received(Message* message) override {
    const std::scoped_lock lock(lock_);
    calls_.push_back(
        message->find_strings("paths").value_or(std::vector<std::string>{}));
  }

  std::vector<std::vector<std::string>> calls() {
    const std::scoped_lock lock(lock_);
    return calls_;
  }

 private:
  std::mutex lock_;
  std::vector<std::vector<std::string>> calls_;
};

TEST(ApplicationActivationTest, FilesToOpenReachRefsReceived) {
  // What is tested: A drop without a window, as SDL reports files the
  // system gives the application (macOS: the Finder, the Dock icon):
  // msg_drop_begin, two msg_drop_file, msg_drop_complete to the application; a
  // msg_drop_complete without files (a drag that left); msg_refs_received as a
  // file panel sends it.
  // Success criteria: refs_received() is called twice: with both paths in
  // their order, then with the panel's path; the drop without files calls
  // nothing.
  // Why it matters: Haiku's applications open documents in
  // refs_received(); on macOS that is how double-clicked documents arrive.
  //
  // Given
  const TestEnvironment environment;
  RefsApp app;
  Driver driver(app);
  ASSERT_TRUE(driver.init_check().has_value());
  const auto file = [](std::string_view path) {
    Message message(msg_drop_file);
    (void)message.add_string("path", path);
    return message;
  };
  Message panel(msg_refs_received);
  (void)panel.add_string("paths", "/home/user/c.txt");

  // When
  ASSERT_TRUE(app_messenger().send_message(msg_drop_begin).has_value());
  ASSERT_TRUE(
      app_messenger().send_message(file("/home/user/a.txt")).has_value());
  ASSERT_TRUE(
      app_messenger().send_message(file("/home/user/b b.txt")).has_value());
  ASSERT_TRUE(app_messenger().send_message(msg_drop_complete).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  ASSERT_TRUE(app_messenger().send_message(msg_drop_begin).has_value());
  ASSERT_TRUE(app_messenger().send_message(msg_drop_complete).has_value());
  ASSERT_TRUE(app_messenger().send_message(panel).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const auto calls = app.calls();

  // Then
  ASSERT_EQ(calls.size(), 2U);
  EXPECT_EQ(calls[0], (std::vector<std::string>{"/home/user/a.txt",
                                                "/home/user/b b.txt"}));
  EXPECT_EQ(calls[1], (std::vector<std::string>{"/home/user/c.txt"}));
}

}  // namespace
