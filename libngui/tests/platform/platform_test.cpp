/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/extension/platform.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>

#include "support/fake_platform.hpp"
#include "support/recording_looper.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// An application that records what reaches it.
class RecordingApp : public Application {
 public:
  explicit RecordingApp(std::shared_ptr<LooperRecord> record)
      : Application("application/x-vnd.ngui-platform-test"),
        record_(std::move(record)) {
    set_pulse_rate(Clock::Time::zero());
  }

  void ready_to_run() override { record_->add("ready"); }

  void message_received(Message* message) override {
    record_->add("message:" + std::to_string(message->what));
  }

 private:
  std::shared_ptr<LooperRecord> record_;
};

TEST(PlatformTest, TheMainLoopServesPlatformAndMessages) {
  // What is tested: An application with a platform whose events are
  // injected from another thread, interleaved with messages sent through
  // app_messenger() while the loop waits for platform events.
  // Success criteria: Events and messages are all handled on the main
  // thread; a message wakes the loop out of wait_for_events(); the
  // platform's events reach their target as messages;
  // platform::extension::current() is the platform while the application runs
  // and nullptr afterwards. Why it matters: On macOS and with SDL the window
  // system's events must be fetched on the main thread, which is also the
  // application's thread; neither may starve the other (module P1).
  //
  // Given
  auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<FakePlatform>();
  FakePlatform* platform = owned.get();
  RecordingApp app(record);
  ASSERT_TRUE(app.use_platform(std::move(owned)).has_value());
  EXPECT_EQ(app.platform(), platform);
  platform::extension::Platform* during = nullptr;
  std::thread::id main_thread;

  // When
  std::thread runner([&] {
    main_thread = std::this_thread::get_id();
    (void)app.run();
  });
  ASSERT_TRUE(record->wait_for_entry("ready", 1));
  platform->inject([&] {
    during = platform::extension::current();
    (void)app_messenger().send_message(1);
  });
  ASSERT_TRUE(record->wait_for_entry("message:1", 1));
  // Once the loop has gone back into wait_for_events(), a message must
  // wake it; without the waker this would hang until the timeout.
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (!platform->is_blocked() &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }
  const bool idle = platform->is_blocked();
  ASSERT_TRUE(app_messenger().send_message(2).has_value());
  ASSERT_TRUE(record->wait_for_entry("message:2", 1));
  platform->inject(
      [] { (void)app_messenger().send_message(msg_quit_requested); });
  runner.join();

  // Then
  EXPECT_EQ(during, platform);
  EXPECT_EQ(platform::extension::current(), nullptr);
  EXPECT_TRUE(idle);
  for (const std::thread::id thread : record->threads) {
    EXPECT_EQ(thread, main_thread);
  }
  for (const std::thread::id thread : platform->process_threads()) {
    EXPECT_EQ(thread, main_thread);
  }
  EXPECT_EQ(record->all_received(),
            (std::vector<std::string>{"ready", "message:1", "message:2"}));
}

TEST(PlatformTest, UsePlatformIsForBeforeRun) {
  // What is tested: use_platform() with nullptr, with a platform before
  // run(), and again after the application has run.
  // Success criteria: nullptr gives invalid_argument; before run() the
  // platform is taken; once the application has run it is refused with
  // invalid_argument; an application without a platform has none.
  // Why it matters: The loop decides at start whether it waits for a
  // platform; changing it later would leave events unserved.
  //
  // Given
  auto record = std::make_shared<LooperRecord>();
  RecordingApp app(record);

  // When / Then
  EXPECT_EQ(app.platform(), nullptr);
  EXPECT_EQ(app.use_platform(std::unique_ptr<platform::extension::Platform>())
                .error()
                .code,
            ErrorCode::invalid_argument);
  ASSERT_TRUE(app.use_platform(std::make_unique<FakePlatform>()).has_value());
  EXPECT_EQ(app.platform()->name(), "fake");
  std::thread runner([&] { (void)app.run(); });
  ASSERT_TRUE(record->wait_for_entry("ready", 1));
  ASSERT_TRUE(app_messenger().send_message(msg_quit_requested).has_value());
  runner.join();
  EXPECT_EQ(app.use_platform(std::make_unique<FakePlatform>()).error().code,
            ErrorCode::invalid_argument);
}

// What EndingPlatform shares with its test; it outlives the platform.
struct EndingState {
  std::mutex lock;
  std::condition_variable changed;
  std::thread::id main_thread;
  // work queued for the main thread, which run_queued_work() runs
  std::deque<std::function<void()>> work;
  int served = 0;
  // the next color_scheme() of another thread is held: it waits until the
  // application's loop has ended, then for work on the main thread
  bool hold_next = true;
  bool held = false;
  bool loop_ended = false;
  bool timed_out = false;
  bool destroyed = false;
  int used_destroyed = 0;
  int calls = 0;
};

// A platform that asks the main thread for its colors, as SdlPlatform's
// on_main() does, and notes a use after its destruction.
class EndingPlatform : public FakePlatform {
 public:
  explicit EndingPlatform(std::shared_ptr<EndingState> state)
      : state_(std::move(state)) {}

  ~EndingPlatform() override {
    const std::scoped_lock lock(state_->lock);
    state_->destroyed = true;
  }
  EndingPlatform(const EndingPlatform&) = delete;
  EndingPlatform& operator=(const EndingPlatform&) = delete;
  EndingPlatform(EndingPlatform&&) = delete;
  EndingPlatform& operator=(EndingPlatform&&) = delete;

  [[nodiscard]] platform::extension::SystemColorScheme color_scheme()
      const override {
    // only the state from here on: the platform may be gone after a
    // wait
    const std::shared_ptr<EndingState> state = state_;
    std::unique_lock lock(state->lock);
    if (state->destroyed) {
      state->used_destroyed++;
    }
    if (std::this_thread::get_id() == state->main_thread) {
      return platform::extension::SystemColorScheme::light;
    }
    state->calls++;
    state->changed.notify_all();
    if (!state->hold_next) {
      return platform::extension::SystemColorScheme::light;
    }
    state->hold_next = false;
    state->held = true;
    state->changed.notify_all();
    (void)state->changed.wait_for(lock, 5s, [&] { return state->loop_ended; });
    state->work.emplace_back([state] {
      {
        const std::scoped_lock served(state->lock);
        state->served++;
      }
      state->changed.notify_all();
    });
    if (!state->changed.wait_for(lock, 5s, [&] { return state->served > 0; })) {
      state->timed_out = true;
    }
    return platform::extension::SystemColorScheme::light;
  }

  void run_queued_work() override {
    std::deque<std::function<void()>> work;
    {
      const std::scoped_lock lock(state_->lock);
      if (std::this_thread::get_id() != state_->main_thread) {
        return;
      }
      work.swap(state_->work);
    }
    for (std::function<void()> const& task : work) {
      task();
    }
  }

 private:
  std::shared_ptr<EndingState> state_;
};

// An application that tells EndingState when its loop ends.
class EndingApp : public Application {
 public:
  EndingApp(std::shared_ptr<LooperRecord> record,
            std::shared_ptr<EndingState> state)
      : Application("application/x-vnd.ngui-ending-test"),
        record_(std::move(record)),
        state_(std::move(state)) {
    set_pulse_rate(Clock::Time::zero());
  }

  void ready_to_run() override { record_->add("ready"); }

  bool quit_requested() override {
    {
      const std::scoped_lock lock(state_->lock);
      state_->loop_ended = true;
    }
    state_->changed.notify_all();
    return true;
  }

 private:
  std::shared_ptr<LooperRecord> record_;
  std::shared_ptr<EndingState> state_;
};

TEST(PlatformTest, CallsFromOtherThreadsAreSafeWhileRunEnds) {
  // What is tested: An application whose platform answers color_scheme()
  // on the main thread only (as SdlPlatform's on_main()). One thread is
  // inside Application::set_color_scheme() when the loop ends and only
  // then queues its work for the main thread; another calls
  // set_color_scheme() in a tight loop while run() ends, and on after the
  // application and its platform are gone.
  // Success criteria: run() serves the held call's work before it
  // returns (no time-out after 5 s); no call reaches the platform after
  // its destruction; the calls after the end do nothing.
  // Why it matters: set_color_scheme(), Notification::send(), the
  // clipboard and the cursor may be called from any thread at any time.
  // A call that got the platform just before run() ended would wait for
  // ever for a main thread that no longer runs its work, or use the
  // platform after the application destroyed it.
  //
  // Given
  auto record = std::make_shared<LooperRecord>();
  auto state = std::make_shared<EndingState>();
  auto app = std::make_unique<EndingApp>(record, state);
  ASSERT_TRUE(
      app->use_platform(std::make_unique<EndingPlatform>(state)).has_value());
  std::thread runner([&] {
    {
      const std::scoped_lock lock(state->lock);
      state->main_thread = std::this_thread::get_id();
    }
    (void)app->run();
  });
  ASSERT_TRUE(record->wait_for_entry("ready", 1));
  std::thread held([] { Application::set_color_scheme(ColorScheme::system); });
  {
    std::unique_lock lock(state->lock);
    ASSERT_TRUE(state->changed.wait_for(lock, 5s, [&] { return state->held; }));
  }
  std::atomic<bool> stop = false;
  std::thread busy([&] {
    while (!stop) {
      Application::set_color_scheme(ColorScheme::system);
    }
  });
  {
    // the tight loop is under way
    std::unique_lock lock(state->lock);
    ASSERT_TRUE(
        state->changed.wait_for(lock, 5s, [&] { return state->calls > 2; }));
  }

  // When
  ASSERT_TRUE(app_messenger().send_message(msg_quit_requested).has_value());
  runner.join();
  int calls_at_end = 0;
  {
    const std::scoped_lock lock(state->lock);
    calls_at_end = state->calls;
  }
  app.reset();
  std::this_thread::sleep_for(20ms);
  stop = true;
  busy.join();
  held.join();

  // Then
  const std::scoped_lock lock(state->lock);
  EXPECT_EQ(state->served, 1);
  EXPECT_FALSE(state->timed_out);
  EXPECT_EQ(state->used_destroyed, 0);
  EXPECT_EQ(state->calls, calls_at_end);
}

}  // namespace
