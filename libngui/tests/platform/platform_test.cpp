/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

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
class RecordingApp : public BApplication {
 public:
  explicit RecordingApp(std::shared_ptr<LooperRecord> record)
      : BApplication("application/x-vnd.ngui-platform-test"),
        fRecord(std::move(record)) {
    SetPulseRate(Clock::Time::zero());
  }

  void ReadyToRun() override { fRecord->Add("ready"); }

  void MessageReceived(BMessage* message) override {
    fRecord->Add("message:" + std::to_string(message->what));
  }

 private:
  std::shared_ptr<LooperRecord> fRecord;
};

TEST(PlatformTest, TheMainLoopServesPlatformAndMessages) {
  // What is tested: An application with a platform whose events are
  // injected from another thread, interleaved with messages sent through
  // AppMessenger() while the loop waits for platform events.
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
  ASSERT_TRUE(app.UsePlatform(std::move(owned)).has_value());
  EXPECT_EQ(app.Platform(), platform);
  platform::extension::Platform* during = nullptr;
  std::thread::id mainThread;

  // When
  std::thread runner([&] {
    mainThread = std::this_thread::get_id();
    (void)app.Run();
  });
  ASSERT_TRUE(record->WaitForEntry("ready", 1));
  platform->Inject([&] {
    during = platform::extension::current();
    (void)AppMessenger().SendMessage(1);
  });
  ASSERT_TRUE(record->WaitForEntry("message:1", 1));
  // Once the loop has gone back into wait_for_events(), a message must
  // wake it; without the waker this would hang until the timeout.
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (!platform->IsBlocked() &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }
  const bool idle = platform->IsBlocked();
  ASSERT_TRUE(AppMessenger().SendMessage(2).has_value());
  ASSERT_TRUE(record->WaitForEntry("message:2", 1));
  platform->Inject([] { (void)AppMessenger().SendMessage(kQuitRequested); });
  runner.join();

  // Then
  EXPECT_EQ(during, platform);
  EXPECT_EQ(platform::extension::current(), nullptr);
  EXPECT_TRUE(idle);
  for (const std::thread::id thread : record->threads) {
    EXPECT_EQ(thread, mainThread);
  }
  for (const std::thread::id thread : platform->ProcessThreads()) {
    EXPECT_EQ(thread, mainThread);
  }
  EXPECT_EQ(record->Received(),
            (std::vector<std::string>{"ready", "message:1", "message:2"}));
}

TEST(PlatformTest, UsePlatformIsForBeforeRun) {
  // What is tested: UsePlatform() with nullptr, with a platform before
  // Run(), and again after the application has run.
  // Success criteria: nullptr gives InvalidArgument; before Run() the
  // platform is taken; once the application has run it is refused with
  // InvalidArgument; an application without a platform has none.
  // Why it matters: The loop decides at start whether it waits for a
  // platform; changing it later would leave events unserved.
  //
  // Given
  auto record = std::make_shared<LooperRecord>();
  RecordingApp app(record);

  // When / Then
  EXPECT_EQ(app.Platform(), nullptr);
  EXPECT_EQ(app.UsePlatform(std::unique_ptr<platform::extension::Platform>())
                .error()
                .code,
            ErrorCode::InvalidArgument);
  ASSERT_TRUE(app.UsePlatform(std::make_unique<FakePlatform>()).has_value());
  EXPECT_EQ(app.Platform()->name(), "fake");
  std::thread runner([&] { (void)app.Run(); });
  ASSERT_TRUE(record->WaitForEntry("ready", 1));
  ASSERT_TRUE(AppMessenger().SendMessage(kQuitRequested).has_value());
  runner.join();
  EXPECT_EQ(app.UsePlatform(std::make_unique<FakePlatform>()).error().code,
            ErrorCode::InvalidArgument);
}

// What EndingPlatform shares with its test; it outlives the platform.
struct EndingState {
  std::mutex lock;
  std::condition_variable changed;
  std::thread::id mainThread;
  // work queued for the main thread, which run_queued_work() runs
  std::deque<std::function<void()>> work;
  int served = 0;
  // the next ColorScheme() of another thread is held: it waits until the
  // application's loop has ended, then for work on the main thread
  bool holdNext = true;
  bool held = false;
  bool loopEnded = false;
  bool timedOut = false;
  bool destroyed = false;
  int usedDestroyed = 0;
  int calls = 0;
};

// A platform that asks the main thread for its colors, as SdlPlatform's
// on_main() does, and notes a use after its destruction.
class EndingPlatform : public FakePlatform {
 public:
  explicit EndingPlatform(std::shared_ptr<EndingState> state)
      : fState(std::move(state)) {}

  ~EndingPlatform() override {
    std::scoped_lock lock(fState->lock);
    fState->destroyed = true;
  }

  platform::extension::SystemColorScheme color_scheme() const override {
    // only the state from here on: the platform may be gone after a
    // wait
    const std::shared_ptr<EndingState> state = fState;
    std::unique_lock lock(state->lock);
    if (state->destroyed) {
      state->usedDestroyed++;
    }
    if (std::this_thread::get_id() == state->mainThread) {
      return platform::extension::SystemColorScheme::light;
    }
    state->calls++;
    state->changed.notify_all();
    if (!state->holdNext) {
      return platform::extension::SystemColorScheme::light;
    }
    state->holdNext = false;
    state->held = true;
    state->changed.notify_all();
    (void)state->changed.wait_for(lock, 5s, [&] { return state->loopEnded; });
    state->work.push_back([state] {
      {
        std::scoped_lock served(state->lock);
        state->served++;
      }
      state->changed.notify_all();
    });
    if (!state->changed.wait_for(lock, 5s, [&] { return state->served > 0; })) {
      state->timedOut = true;
    }
    return platform::extension::SystemColorScheme::light;
  }

  void run_queued_work() override {
    std::deque<std::function<void()>> work;
    {
      std::scoped_lock lock(fState->lock);
      if (std::this_thread::get_id() != fState->mainThread) {
        return;
      }
      work.swap(fState->work);
    }
    for (std::function<void()>& task : work) {
      task();
    }
  }

 private:
  std::shared_ptr<EndingState> fState;
};

// An application that tells EndingState when its loop ends.
class EndingApp : public BApplication {
 public:
  EndingApp(std::shared_ptr<LooperRecord> record,
            std::shared_ptr<EndingState> state)
      : BApplication("application/x-vnd.ngui-ending-test"),
        fRecord(std::move(record)),
        fState(std::move(state)) {
    SetPulseRate(Clock::Time::zero());
  }

  void ReadyToRun() override { fRecord->Add("ready"); }

  bool QuitRequested() override {
    {
      std::scoped_lock lock(fState->lock);
      fState->loopEnded = true;
    }
    fState->changed.notify_all();
    return true;
  }

 private:
  std::shared_ptr<LooperRecord> fRecord;
  std::shared_ptr<EndingState> fState;
};

TEST(PlatformTest, CallsFromOtherThreadsAreSafeWhileRunEnds) {
  // What is tested: An application whose platform answers ColorScheme()
  // on the main thread only (as SdlPlatform's on_main()). One thread is
  // inside BApplication::SetColorScheme() when the loop ends and only
  // then queues its work for the main thread; another calls
  // SetColorScheme() in a tight loop while Run() ends, and on after the
  // application and its platform are gone.
  // Success criteria: Run() serves the held call's work before it
  // returns (no time-out after 5 s); no call reaches the platform after
  // its destruction; the calls after the end do nothing.
  // Why it matters: SetColorScheme(), BNotification::Send(), the
  // clipboard and the cursor may be called from any thread at any time.
  // A call that got the platform just before Run() ended would wait for
  // ever for a main thread that no longer runs its work, or use the
  // platform after the application destroyed it.
  //
  // Given
  auto record = std::make_shared<LooperRecord>();
  auto state = std::make_shared<EndingState>();
  auto app = std::make_unique<EndingApp>(record, state);
  ASSERT_TRUE(
      app->UsePlatform(std::make_unique<EndingPlatform>(state)).has_value());
  std::thread runner([&] {
    {
      std::scoped_lock lock(state->lock);
      state->mainThread = std::this_thread::get_id();
    }
    (void)app->Run();
  });
  ASSERT_TRUE(record->WaitForEntry("ready", 1));
  std::thread held([] { BApplication::SetColorScheme(BColorScheme::System); });
  {
    std::unique_lock lock(state->lock);
    ASSERT_TRUE(state->changed.wait_for(lock, 5s, [&] { return state->held; }));
  }
  std::atomic<bool> stop = false;
  std::thread busy([&] {
    while (!stop) {
      BApplication::SetColorScheme(BColorScheme::System);
    }
  });
  {
    // the tight loop is under way
    std::unique_lock lock(state->lock);
    ASSERT_TRUE(
        state->changed.wait_for(lock, 5s, [&] { return state->calls > 2; }));
  }

  // When
  ASSERT_TRUE(AppMessenger().SendMessage(kQuitRequested).has_value());
  runner.join();
  int callsAtEnd = 0;
  {
    std::scoped_lock lock(state->lock);
    callsAtEnd = state->calls;
  }
  app.reset();
  std::this_thread::sleep_for(20ms);
  stop = true;
  busy.join();
  held.join();

  // Then
  std::scoped_lock lock(state->lock);
  EXPECT_EQ(state->served, 1);
  EXPECT_FALSE(state->timedOut);
  EXPECT_EQ(state->usedDestroyed, 0);
  EXPECT_EQ(state->calls, callsAtEnd);
}

}  // namespace
