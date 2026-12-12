/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/message_runner.hpp>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/looper.hpp>

#include "support/recording_looper.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;
using Time = Clock::Time;

constexpr std::uint32_t kTick = 7;
constexpr std::uint32_t kMarker = 99;

// A looper recording what it receives, with helpers to count the ticks
// once everything sent so far has arrived.
class Target {
 public:
  Target()
      : fRecord(std::make_shared<LooperRecord>()),
        fMessenger(*Looper::run(std::make_unique<RecordingLooper>(fRecord))) {}

  ~Target() {
    (void)fMessenger.send_message(msg_quit_requested);
    (void)fMessenger.wait_for_looper_quit(5s);
  }

  const Messenger& messenger() const { return fMessenger; }

  // The ticks received; the marker sent behind them makes sure that
  // every tick sent before has arrived (the queue keeps its order).
  int Ticks() {
    fMarkers++;
    EXPECT_TRUE(fMessenger.send_message(kMarker).has_value());
    EXPECT_TRUE(
        fRecord->WaitForEntry("looper:" + std::to_string(kMarker), fMarkers));
    int ticks = 0;
    for (const std::string& entry : fRecord->Received()) {
      ticks += entry == "looper:" + std::to_string(kTick) ? 1 : 0;
    }
    return ticks;
  }

 private:
  std::shared_ptr<LooperRecord> fRecord;
  Messenger fMessenger;
  std::size_t fMarkers = 0;
};

// A clock whose due actions the test takes out and runs itself, as
// SystemClock's thread does: it removes a due action under its lock and
// runs it later, unlocked, when a cancel() can no longer reach it.
class HeldClock final : public Clock {
 public:
  Time now() const override { return Time::zero(); }

  TimerId schedule(Time when, std::function<void()> action) override {
    fTimers.emplace(++fLast, std::make_pair(when, std::move(action)));
    return fLast;
  }

  bool cancel(TimerId timer) override { return fTimers.erase(timer) > 0; }

  std::optional<Time> next_timer() const override {
    std::optional<Time> next;
    for (const auto& entry : fTimers) {
      if (!next.has_value() || entry.second.first < *next) {
        next = entry.second.first;
      }
    }
    return next;
  }

  // Removes the action scheduled first and gives it, unrun.
  std::function<void()> Take() {
    std::function<void()> action = std::move(fTimers.begin()->second.second);
    fTimers.erase(fTimers.begin());
    return action;
  }

  std::size_t Pending() const { return fTimers.size(); }

 private:
  std::map<TimerId, std::pair<Time, std::function<void()>>> fTimers;
  TimerId fLast = 0;
};

TEST(MessageRunnerTest, SendsEveryIntervalUntilItsCount) {
  // What is tested: A runner with an interval of 100 ms and a count of 3
  // on a ManualClock, advanced in steps.
  // Success criteria: No message before the first interval has passed;
  // one per interval after it; none after the third; count() goes down
  // to 0 and no timer is left.
  // Why it matters: MessageRunner drives periodic work (cursor blinking,
  // pulse, repeat); with the manual clock its timing is exact in tests.
  //
  // Given
  ManualClock clock;
  Target target;
  MessageRunner runner(target.messenger(), Message(kTick), Time(100ms), 3, {},
                       &clock);
  ASSERT_TRUE(runner.init_check().has_value());

  // When / Then
  clock.advance(99ms);
  EXPECT_EQ(target.Ticks(), 0);
  clock.advance(1ms);
  EXPECT_EQ(target.Ticks(), 1);
  EXPECT_EQ(runner.count(), 2);
  clock.advance(250ms);
  EXPECT_EQ(target.Ticks(), 3);
  EXPECT_EQ(runner.count(), 0);
  clock.advance(1000ms);
  EXPECT_EQ(target.Ticks(), 3);
  EXPECT_EQ(clock.next_timer(), std::nullopt);
}

TEST(MessageRunnerTest, DestructionAndChangesTakeEffect) {
  // What is tested: An unlimited runner: set_interval() to 50 ms,
  // set_count(1), set_count(-1) again, then its destruction; and a runner
  // whose target quits.
  // Success criteria: The new interval counts from the change; a count of
  // 1 sends one more message and stops; destroying the runner stops it at
  // once; a runner stops when its target is gone.
  // Why it matters: Controls change their repeat rate and stop runners
  // when they are done; a runner must never send after its owner let go.
  //
  // Given
  ManualClock clock;
  Target target;
  auto runner = std::make_unique<MessageRunner>(
      target.messenger(), Message(kTick), Time(100ms), -1, Messenger(), &clock);

  // When / Then
  clock.advance(250ms);
  EXPECT_EQ(target.Ticks(), 2);
  ASSERT_TRUE(runner->set_interval(Time(50ms)).has_value());
  EXPECT_EQ(runner->interval(), Time(50ms));
  clock.advance(100ms);
  EXPECT_EQ(target.Ticks(), 4);
  ASSERT_TRUE(runner->set_count(1).has_value());
  clock.advance(200ms);
  EXPECT_EQ(target.Ticks(), 5);
  ASSERT_TRUE(runner->set_count(-1).has_value());
  clock.advance(50ms);
  EXPECT_EQ(target.Ticks(), 6);
  runner.reset();
  clock.advance(500ms);
  EXPECT_EQ(target.Ticks(), 6);

  auto gone = std::make_unique<Target>();
  MessageRunner orphan(gone->messenger(), Message(kTick), Time(10ms), -1, {},
                       &clock);
  gone.reset();
  clock.advance(10ms);
  EXPECT_EQ(orphan.count(), 0);
  EXPECT_EQ(clock.next_timer(), std::nullopt);
}

TEST(MessageRunnerTest, InvalidRunnersAndStartSending) {
  // What is tested: Runners with interval 0, count 0 and an invalid
  // target; start_sending() with a count of 2 and with an unlimited count.
  // Success criteria: init_check() gives invalid_argument for the invalid
  // ones and they schedule nothing; start_sending() sends exactly two
  // messages without a runner object, and refuses an unlimited count.
  // Why it matters: Haiku's InitCheck() pattern and its fire-and-forget
  // form; a detached runner must neither stop early nor leak.
  //
  // Given
  ManualClock clock;
  Target target;

  // When / Then
  EXPECT_EQ(
      MessageRunner(target.messenger(), Message(kTick), Time(0), -1, {}, &clock)
          .init_check()
          .error()
          .code,
      ErrorCode::invalid_argument);
  EXPECT_EQ(MessageRunner(target.messenger(), Message(kTick), Time(10ms), 0, {},
                          &clock)
                .init_check()
                .error()
                .code,
            ErrorCode::invalid_argument);
  EXPECT_EQ(
      MessageRunner(Messenger(), Message(kTick), Time(10ms), -1, {}, &clock)
          .init_check()
          .error()
          .code,
      ErrorCode::invalid_argument);
  EXPECT_EQ(clock.next_timer(), std::nullopt);

  ASSERT_TRUE(MessageRunner::start_sending(target.messenger(), Message(kTick),
                                           Time(10ms), 2, &clock)
                  .has_value());
  EXPECT_EQ(MessageRunner::start_sending(target.messenger(), Message(kTick),
                                         Time(10ms), -1, &clock)
                .error()
                .code,
            ErrorCode::invalid_argument);
  clock.advance(100ms);
  EXPECT_EQ(target.Ticks(), 2);
  EXPECT_EQ(clock.next_timer(), std::nullopt);
}

TEST(MessageRunnerTest, AnIntervalBeyondTheClocksRangeNeverComes) {
  // What is tested: A runner with the largest interval and a count of 3
  // on a ManualClock that starts at 1 ms, which is then advanced by
  // 1000 s.
  // Success criteria: Its due time is the end of the clock's range; no
  // message arrives.
  // Why it matters: The constructor accepts any positive interval (also
  // through set_pulse_rate()); the due time must not overflow, which is
  // undefined behavior and in practice a due time in the past, so a
  // flood of messages.
  //
  // Given
  ManualClock clock(Time(1ms));
  Target target;
  MessageRunner runner(target.messenger(), Message(kTick), Time::max(), 3, {},
                       &clock);
  ASSERT_TRUE(runner.init_check().has_value());

  // When
  clock.advance(1000s);

  // Then
  EXPECT_EQ(clock.next_timer(), Time::max());
  EXPECT_EQ(target.Ticks(), 0);
  EXPECT_EQ(runner.count(), 3);
}

TEST(MessageRunnerTest, AChangeWhileItFiresKeepsOneChain) {
  // What is tested: Two unlimited runners whose due action the clock has
  // taken out but not yet run: one gets set_interval(50 ms), the other
  // set_count(0) and set_count(-1) in that gap; then the taken actions run.
  // Success criteria: Afterwards each clock has exactly one action
  // scheduled, and the late actions send nothing.
  // Why it matters: SystemClock runs a due action on its own thread,
  // unlocked, after removing it; a change in between could not cancel
  // it, and the late action scheduled a successor next to the new one:
  // two chains, so the runner sent at twice its rate for good (e.g. the
  // pulse after set_pulse_rate()).
  //
  // Given
  HeldClock intervalClock;
  HeldClock countClock;
  Target target;
  MessageRunner interval(target.messenger(), Message(kTick), Time(100ms), -1,
                         {}, &intervalClock);
  MessageRunner count(target.messenger(), Message(kTick), Time(100ms), -1, {},
                      &countClock);
  ASSERT_EQ(intervalClock.Pending(), 1u);
  ASSERT_EQ(countClock.Pending(), 1u);

  // When
  const std::function<void()> lateInterval = intervalClock.Take();
  ASSERT_TRUE(interval.set_interval(Time(50ms)).has_value());
  lateInterval();
  const std::function<void()> lateCount = countClock.Take();
  ASSERT_TRUE(count.set_count(0).has_value());
  ASSERT_TRUE(count.set_count(-1).has_value());
  lateCount();

  // Then
  EXPECT_EQ(intervalClock.Pending(), 1u);
  EXPECT_EQ(countClock.Pending(), 1u);
  EXPECT_EQ(intervalClock.next_timer(), Time(50ms));
  EXPECT_EQ(target.Ticks(), 0);
  EXPECT_EQ(interval.count(), -1);
  EXPECT_EQ(count.count(), -1);
}

}  // namespace
