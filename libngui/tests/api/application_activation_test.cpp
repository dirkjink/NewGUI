/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// What the application learns about itself: whether it is active
// (AppActivated(), Haiku's B_APP_ACTIVATED), its windows by index
// (WindowAt()), what identifies it (GetAppInfo()) and which files it is to
// open (RefsReceived(), Haiku's B_REFS_RECEIVED).

#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/looper.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/window.hpp>

#include "support/pixel_backend.hpp"

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

// An application that keeps what AppActivated() was told, and the thread
// it was told on.
class ActivationApp : public BApplication {
 public:
  ActivationApp() : BApplication("application/x-vnd.ngui-activation-test") {}

  void AppActivated(bool active) override {
    std::scoped_lock lock(fLock);
    fCalls.push_back(active);
    fThread = std::this_thread::get_id();
  }

  // What AppActivated() was told since the last call, oldest first.
  std::vector<bool> TakeCalls() {
    std::scoped_lock lock(fLock);
    return std::exchange(fCalls, {});
  }

  std::thread::id CalledOn() const {
    std::scoped_lock lock(fLock);
    return fThread;
  }

 private:
  mutable std::mutex fLock;
  std::vector<bool> fCalls;
  std::thread::id fThread;
};

// A shown window titled \a title, running.
BMessenger ShowWindow(const char* title, float left) {
  auto window = std::make_unique<BWindow>(gfx::Rect{left, 100, left + 100, 200},
                                          title, BWindowLook::Titled);
  (void)window->UseBackend(std::make_unique<PixelBackend>());
  window->Show();
  return *BLooper::Run(std::move(window));
}

TEST(ApplicationActivationTest, TheApplicationHearsWhenItsFocusComesAndGoes) {
  // What is tested: Two windows of an application on the headless
  // platform: none active, then one activated, then the other, then the
  // user switching to another application (deactivate_all()), then the
  // first window activated again and closed while active.
  // Success criteria: AppActivated() is told true, false, true, false, on
  // the application's thread: once each time the focus enters the
  // application's windows or leaves them, not when it moves from one of
  // its windows to the other.
  // Why it matters: Haiku's applications react to B_APP_ACTIVATED (a
  // floating palette hides, a clock stops ticking); a focus move inside
  // the application must not look like leaving it.
  //
  // Given
  TestEnvironment environment;
  ActivationApp app;
  Driver driver(app);
  ASSERT_TRUE(driver.init_check().has_value());
  const BMessenger one = ShowWindow("One", 0);
  const BMessenger two = ShowWindow("Two", 200);
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  driver.platform().deactivate_all();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  (void)app.TakeCalls();
  HeadlessWindow* first = driver.window("One").platform_window();
  HeadlessWindow* second = driver.window("Two").platform_window();
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);

  // When
  first->activate();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  second->activate();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::vector<bool> afterMove = app.TakeCalls();
  driver.platform().deactivate_all();
  driver.platform().deactivate_all();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::vector<bool> afterLeaving = app.TakeCalls();
  driver.window("One").platform_window()->activate();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  ASSERT_TRUE(one.SendMessage(kQuitRequested).has_value());
  ASSERT_TRUE(one.WaitForLooperQuit(5s).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::vector<bool> afterClosing = app.TakeCalls();

  // Then
  EXPECT_EQ(afterMove, std::vector<bool>{true});
  EXPECT_EQ(afterLeaving, std::vector<bool>{false});
  EXPECT_EQ(afterClosing, (std::vector<bool>{true, false}));
  EXPECT_EQ(app.CalledOn(), app.Thread());
  (void)two.SendMessage(kQuitRequested);
  (void)two.WaitForLooperQuit(5s);
}

TEST(ApplicationActivationTest, WindowsByIndexAndTheApplicationsIdentity) {
  // What is tested: WindowAt() of a running application with two windows,
  // at 0, 1, 2 and -1; GetAppInfo().
  // Success criteria: WindowAt() gives the windows in the order they were
  // made (as Windows()), an invalid messenger outside; the info has the
  // signature, this process's id (positive), the application's thread and
  // the test executable.
  // Why it matters: Haiku's code walks its windows with WindowAt() and
  // identifies itself with GetAppInfo() (signature, team, ref).
  //
  // Given
  TestEnvironment environment;
  ActivationApp app;
  Driver driver(app);
  ASSERT_TRUE(driver.init_check().has_value());
  const BMessenger one = ShowWindow("One", 0);
  const BMessenger two = ShowWindow("Two", 200);
  ASSERT_TRUE(driver.wait_for_idle().has_value());

  // When
  const BMessenger at0 = app.WindowAt(0);
  const BMessenger at1 = app.WindowAt(1);
  const BMessenger at2 = app.WindowAt(2);
  const BMessenger atMinus = app.WindowAt(-1);
  const BAppInfo info = app.GetAppInfo();

  // Then
  EXPECT_TRUE(at0 == one);
  EXPECT_TRUE(at1 == two);
  EXPECT_FALSE(at2.IsValid());
  EXPECT_FALSE(atMinus.IsValid());
  EXPECT_EQ(info.signature, "application/x-vnd.ngui-activation-test");
  EXPECT_GT(info.process, 0);
  EXPECT_EQ(info.thread, app.Thread());
  EXPECT_NE(info.thread, std::thread::id());
  EXPECT_NE(info.executable.filename().string().find("libngui-tests.api"),
            std::string::npos)
      << info.executable;
  (void)one.SendMessage(kQuitRequested);
  (void)one.WaitForLooperQuit(5s);
  (void)two.SendMessage(kQuitRequested);
  (void)two.WaitForLooperQuit(5s);
}

// An application that keeps the paths each RefsReceived() was given.
class RefsApp : public BApplication {
 public:
  RefsApp() : BApplication("application/x-vnd.ngui-refs-test") {}

  void RefsReceived(BMessage* message) override {
    std::scoped_lock lock(fLock);
    fCalls.push_back(
        message->FindStrings("paths").value_or(std::vector<std::string>{}));
  }

  std::vector<std::vector<std::string>> Calls() {
    std::scoped_lock lock(fLock);
    return fCalls;
  }

 private:
  std::mutex fLock;
  std::vector<std::vector<std::string>> fCalls;
};

TEST(ApplicationActivationTest, FilesToOpenReachRefsReceived) {
  // What is tested: A drop without a window, as SDL reports files the
  // system gives the application (macOS: the Finder, the Dock icon):
  // kDropBegin, two kDropFile, kDropComplete to the application; a
  // kDropComplete without files (a drag that left); kRefsReceived as a
  // file panel sends it.
  // Success criteria: RefsReceived() is called twice: with both paths in
  // their order, then with the panel's path; the drop without files calls
  // nothing.
  // Why it matters: Haiku's applications open documents in
  // RefsReceived(); on macOS that is how double-clicked documents arrive.
  //
  // Given
  TestEnvironment environment;
  RefsApp app;
  Driver driver(app);
  ASSERT_TRUE(driver.init_check().has_value());
  const auto file = [](std::string_view path) {
    BMessage message(kDropFile);
    (void)message.AddString("path", path);
    return message;
  };
  BMessage panel(kRefsReceived);
  (void)panel.AddString("paths", "/home/user/c.txt");

  // When
  ASSERT_TRUE(AppMessenger().SendMessage(kDropBegin).has_value());
  ASSERT_TRUE(AppMessenger().SendMessage(file("/home/user/a.txt")).has_value());
  ASSERT_TRUE(
      AppMessenger().SendMessage(file("/home/user/b b.txt")).has_value());
  ASSERT_TRUE(AppMessenger().SendMessage(kDropComplete).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  ASSERT_TRUE(AppMessenger().SendMessage(kDropBegin).has_value());
  ASSERT_TRUE(AppMessenger().SendMessage(kDropComplete).has_value());
  ASSERT_TRUE(AppMessenger().SendMessage(panel).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const auto calls = app.Calls();

  // Then
  ASSERT_EQ(calls.size(), 2u);
  EXPECT_EQ(calls[0], (std::vector<std::string>{"/home/user/a.txt",
                                                "/home/user/b b.txt"}));
  EXPECT_EQ(calls[1], (std::vector<std::string>{"/home/user/c.txt"}));
}

}  // namespace
