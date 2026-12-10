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
        fMessenger(*BLooper::Run(std::make_unique<RecordingLooper>(fRecord))) {}

  ~Target() {
    (void)fMessenger.SendMessage(kQuitRequested);
    (void)fMessenger.WaitForLooperQuit(5s);
  }

  const BMessenger& Messenger() const { return fMessenger; }

  // The ticks received; the marker sent behind them makes sure that
  // every tick sent before has arrived (the queue keeps its order).
  int Ticks() {
    fMarkers++;
    EXPECT_TRUE(fMessenger.SendMessage(kMarker).has_value());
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
  BMessenger fMessenger;
  std::size_t fMarkers = 0;
};

// A clock whose due actions the test takes out and runs itself, as
// SystemClock's thread does: it removes a due action under its lock and
// runs it later, unlocked, when a Cancel() can no longer reach it.
class HeldClock final : public Clock {
 public:
  Time Now() const override { return Time::zero(); }

  TimerId Schedule(Time when, std::function<void()> action) override {
    fTimers.emplace(++fLast, std::make_pair(when, std::move(action)));
    return fLast;
  }

  bool Cancel(TimerId timer) override { return fTimers.erase(timer) > 0; }

  std::optional<Time> NextTimer() const override {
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
  // one per interval after it; none after the third; Count() goes down
  // to 0 and no timer is left.
  // Why it matters: BMessageRunner drives periodic work (cursor blinking,
  // pulse, repeat); with the manual clock its timing is exact in tests.
  //
  // Given
  ManualClock clock;
  Target target;
  BMessageRunner runner(target.Messenger(), BMessage(kTick), Time(100ms), 3, {},
                        &clock);
  ASSERT_TRUE(runner.InitCheck().has_value());

  // When / Then
  clock.Advance(99ms);
  EXPECT_EQ(target.Ticks(), 0);
  clock.Advance(1ms);
  EXPECT_EQ(target.Ticks(), 1);
  EXPECT_EQ(runner.Count(), 2);
  clock.Advance(250ms);
  EXPECT_EQ(target.Ticks(), 3);
  EXPECT_EQ(runner.Count(), 0);
  clock.Advance(1000ms);
  EXPECT_EQ(target.Ticks(), 3);
  EXPECT_EQ(clock.NextTimer(), std::nullopt);
}

TEST(MessageRunnerTest, DestructionAndChangesTakeEffect) {
  // What is tested: An unlimited runner: SetInterval() to 50 ms,
  // SetCount(1), SetCount(-1) again, then its destruction; and a runner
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
  auto runner =
      std::make_unique<BMessageRunner>(target.Messenger(), BMessage(kTick),
                                       Time(100ms), -1, BMessenger(), &clock);

  // When / Then
  clock.Advance(250ms);
  EXPECT_EQ(target.Ticks(), 2);
  ASSERT_TRUE(runner->SetInterval(Time(50ms)).has_value());
  EXPECT_EQ(runner->Interval(), Time(50ms));
  clock.Advance(100ms);
  EXPECT_EQ(target.Ticks(), 4);
  ASSERT_TRUE(runner->SetCount(1).has_value());
  clock.Advance(200ms);
  EXPECT_EQ(target.Ticks(), 5);
  ASSERT_TRUE(runner->SetCount(-1).has_value());
  clock.Advance(50ms);
  EXPECT_EQ(target.Ticks(), 6);
  runner.reset();
  clock.Advance(500ms);
  EXPECT_EQ(target.Ticks(), 6);

  auto gone = std::make_unique<Target>();
  BMessageRunner orphan(gone->Messenger(), BMessage(kTick), Time(10ms), -1, {},
                        &clock);
  gone.reset();
  clock.Advance(10ms);
  EXPECT_EQ(orphan.Count(), 0);
  EXPECT_EQ(clock.NextTimer(), std::nullopt);
}

TEST(MessageRunnerTest, InvalidRunnersAndStartSending) {
  // What is tested: Runners with interval 0, count 0 and an invalid
  // target; StartSending() with a count of 2 and with an unlimited count.
  // Success criteria: InitCheck() gives InvalidArgument for the invalid
  // ones and they schedule nothing; StartSending() sends exactly two
  // messages without a runner object, and refuses an unlimited count.
  // Why it matters: Haiku's InitCheck() pattern and its fire-and-forget
  // form; a detached runner must neither stop early nor leak.
  //
  // Given
  ManualClock clock;
  Target target;

  // When / Then
  EXPECT_EQ(BMessageRunner(target.Messenger(), BMessage(kTick), Time(0), -1, {},
                           &clock)
                .InitCheck()
                .error()
                .code,
            ErrorCode::InvalidArgument);
  EXPECT_EQ(BMessageRunner(target.Messenger(), BMessage(kTick), Time(10ms), 0,
                           {}, &clock)
                .InitCheck()
                .error()
                .code,
            ErrorCode::InvalidArgument);
  EXPECT_EQ(
      BMessageRunner(BMessenger(), BMessage(kTick), Time(10ms), -1, {}, &clock)
          .InitCheck()
          .error()
          .code,
      ErrorCode::InvalidArgument);
  EXPECT_EQ(clock.NextTimer(), std::nullopt);

  ASSERT_TRUE(BMessageRunner::StartSending(target.Messenger(), BMessage(kTick),
                                           Time(10ms), 2, &clock)
                  .has_value());
  EXPECT_EQ(BMessageRunner::StartSending(target.Messenger(), BMessage(kTick),
                                         Time(10ms), -1, &clock)
                .error()
                .code,
            ErrorCode::InvalidArgument);
  clock.Advance(100ms);
  EXPECT_EQ(target.Ticks(), 2);
  EXPECT_EQ(clock.NextTimer(), std::nullopt);
}

TEST(MessageRunnerTest, AnIntervalBeyondTheClocksRangeNeverComes) {
  // What is tested: A runner with the largest interval and a count of 3
  // on a ManualClock that starts at 1 ms, which is then advanced by
  // 1000 s.
  // Success criteria: Its due time is the end of the clock's range; no
  // message arrives.
  // Why it matters: The constructor accepts any positive interval (also
  // through SetPulseRate()); the due time must not overflow, which is
  // undefined behavior and in practice a due time in the past, so a
  // flood of messages.
  //
  // Given
  ManualClock clock(Time(1ms));
  Target target;
  BMessageRunner runner(target.Messenger(), BMessage(kTick), Time::max(), 3, {},
                        &clock);
  ASSERT_TRUE(runner.InitCheck().has_value());

  // When
  clock.Advance(1000s);

  // Then
  EXPECT_EQ(clock.NextTimer(), Time::max());
  EXPECT_EQ(target.Ticks(), 0);
  EXPECT_EQ(runner.Count(), 3);
}

TEST(MessageRunnerTest, AChangeWhileItFiresKeepsOneChain) {
  // What is tested: Two unlimited runners whose due action the clock has
  // taken out but not yet run: one gets SetInterval(50 ms), the other
  // SetCount(0) and SetCount(-1) in that gap; then the taken actions run.
  // Success criteria: Afterwards each clock has exactly one action
  // scheduled, and the late actions send nothing.
  // Why it matters: SystemClock runs a due action on its own thread,
  // unlocked, after removing it; a change in between could not cancel
  // it, and the late action scheduled a successor next to the new one:
  // two chains, so the runner sent at twice its rate for good (e.g. the
  // pulse after SetPulseRate()).
  //
  // Given
  HeldClock intervalClock;
  HeldClock countClock;
  Target target;
  BMessageRunner interval(target.Messenger(), BMessage(kTick), Time(100ms), -1,
                          {}, &intervalClock);
  BMessageRunner count(target.Messenger(), BMessage(kTick), Time(100ms), -1, {},
                       &countClock);
  ASSERT_EQ(intervalClock.Pending(), 1u);
  ASSERT_EQ(countClock.Pending(), 1u);

  // When
  const std::function<void()> lateInterval = intervalClock.Take();
  ASSERT_TRUE(interval.SetInterval(Time(50ms)).has_value());
  lateInterval();
  const std::function<void()> lateCount = countClock.Take();
  ASSERT_TRUE(count.SetCount(0).has_value());
  ASSERT_TRUE(count.SetCount(-1).has_value());
  lateCount();

  // Then
  EXPECT_EQ(intervalClock.Pending(), 1u);
  EXPECT_EQ(countClock.Pending(), 1u);
  EXPECT_EQ(intervalClock.NextTimer(), Time(50ms));
  EXPECT_EQ(target.Ticks(), 0);
  EXPECT_EQ(interval.Count(), -1);
  EXPECT_EQ(count.Count(), -1);
}

}  // namespace
