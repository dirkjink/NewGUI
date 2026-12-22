/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/recording_looper.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/message_runner.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;
using Time = Clock::Time;

constexpr std::uint32_t msg_tick = 7;
constexpr std::uint32_t msg_marker = 99;

// A looper recording what it receives, with helpers to count the ticks
// once everything sent so far has arrived.
class Target {
 public:
  Target()
      : record_(std::make_shared<LooperRecord>()),
        messenger_(*Looper::run(std::make_unique<RecordingLooper>(record_))) {}

  ~Target() {
    (void)messenger_.send_message(msg_quit_requested);
    EXPECT_TRUE(messenger_.wait_for_looper_quit(5s).has_value());
  }
  Target(const Target&) = delete;
  Target& operator=(const Target&) = delete;
  Target(Target&&) = delete;
  Target& operator=(Target&&) = delete;

  [[nodiscard]] const Messenger& messenger() const { return messenger_; }

  // The ticks received; the marker sent behind them makes sure that
  // every tick sent before has arrived (the queue keeps its order).
  int ticks() {
    markers_++;
    EXPECT_TRUE(messenger_.send_message(msg_marker).has_value());
    EXPECT_TRUE(record_->wait_for_entry("looper:" + std::to_string(msg_marker),
                                        markers_));
    int ticks = 0;
    for (const std::string& entry : record_->all_received()) {
      ticks += entry == "looper:" + std::to_string(msg_tick) ? 1 : 0;
    }
    return ticks;
  }

 private:
  std::shared_ptr<LooperRecord> record_;
  Messenger messenger_;
  std::size_t markers_ = 0;
};

// A clock whose due actions the test takes out and runs itself, as
// SystemClock's thread does: it removes a due action under its lock and
// runs it later, unlocked, when a cancel() can no longer reach it.
class HeldClock final : public Clock {
 public:
  [[nodiscard]] Time now() const override { return Time::zero(); }

  TimerId schedule(Time when, std::function<void()> action) override {
    timers_.emplace(++last_, std::make_pair(when, std::move(action)));
    return last_;
  }

  bool cancel(TimerId timer) override { return timers_.erase(timer) > 0; }

  [[nodiscard]] std::optional<Time> next_timer() const override {
    std::optional<Time> next;
    for (const auto& entry : timers_) {
      if (!next.has_value() || entry.second.first < *next) {
        next = entry.second.first;
      }
    }
    return next;
  }

  // Removes the action scheduled first and gives it, unrun.
  std::function<void()> take() {
    std::function<void()> action = std::move(timers_.begin()->second.second);
    timers_.erase(timers_.begin());
    return action;
  }

  [[nodiscard]] std::size_t pending() const { return timers_.size(); }

 private:
  std::map<TimerId, std::pair<Time, std::function<void()>>> timers_;
  TimerId last_ = 0;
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
  const MessageRunner runner(target.messenger(), Message(msg_tick), Time(100ms),
                             3, {}, &clock);
  ASSERT_TRUE(runner.init_check().has_value());

  // When / Then
  clock.advance(99ms);
  EXPECT_EQ(target.ticks(), 0);
  clock.advance(1ms);
  EXPECT_EQ(target.ticks(), 1);
  EXPECT_EQ(runner.count(), 2);
  clock.advance(250ms);
  EXPECT_EQ(target.ticks(), 3);
  EXPECT_EQ(runner.count(), 0);
  clock.advance(1000ms);
  EXPECT_EQ(target.ticks(), 3);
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
  auto runner =
      std::make_unique<MessageRunner>(target.messenger(), Message(msg_tick),
                                      Time(100ms), -1, Messenger(), &clock);

  // When / Then
  clock.advance(250ms);
  EXPECT_EQ(target.ticks(), 2);
  ASSERT_TRUE(runner->set_interval(Time(50ms)).has_value());
  EXPECT_EQ(runner->interval(), Time(50ms));
  clock.advance(100ms);
  EXPECT_EQ(target.ticks(), 4);
  ASSERT_TRUE(runner->set_count(1).has_value());
  clock.advance(200ms);
  EXPECT_EQ(target.ticks(), 5);
  ASSERT_TRUE(runner->set_count(-1).has_value());
  clock.advance(50ms);
  EXPECT_EQ(target.ticks(), 6);
  runner.reset();
  clock.advance(500ms);
  EXPECT_EQ(target.ticks(), 6);

  auto gone = std::make_unique<Target>();
  const MessageRunner orphan(gone->messenger(), Message(msg_tick), Time(10ms),
                             -1, {}, &clock);
  gone.reset();
  clock.advance(10ms);
  EXPECT_EQ(orphan.count(), 0);
  EXPECT_EQ(clock.next_timer(), std::nullopt);
}

TEST(MessageRunnerTest, InvalidRunnersAndStartSending) {
  // What is tested: Runners with interval 0, count 0, count -5 and an
  // invalid target; start_sending() with a count of 2 and with an unlimited
  // count.
  // Success criteria: init_check() gives invalid_argument for the invalid
  // ones (count -5 as set_count() refuses it, API consistency analysis
  // 2026-12-16T15-02-14, finding 11) and they schedule nothing; start_sending()
  // sends exactly two messages without a runner object, and refuses an
  // unlimited count.
  // Why it matters: Haiku's InitCheck() pattern and its fire-and-forget
  // form; a detached runner must neither stop early nor leak.
  //
  // Given
  ManualClock clock;
  Target target;

  // When / Then
  EXPECT_EQ(MessageRunner(target.messenger(), Message(msg_tick), Time(0), -1,
                          {}, &clock)
                .init_check()
                .error()
                .code,
            ErrorCode::invalid_argument);
  EXPECT_EQ(MessageRunner(target.messenger(), Message(msg_tick), Time(10ms), 0,
                          {}, &clock)
                .init_check()
                .error()
                .code,
            ErrorCode::invalid_argument);
  EXPECT_EQ(MessageRunner(target.messenger(), Message(msg_tick), Time(10ms), -5,
                          {}, &clock)
                .init_check()
                .error()
                .code,
            ErrorCode::invalid_argument);
  EXPECT_EQ(
      MessageRunner(Messenger(), Message(msg_tick), Time(10ms), -1, {}, &clock)
          .init_check()
          .error()
          .code,
      ErrorCode::invalid_argument);
  EXPECT_EQ(clock.next_timer(), std::nullopt);

  ASSERT_TRUE(MessageRunner::start_sending(
                  target.messenger(), Message(msg_tick), Time(10ms), 2, &clock)
                  .has_value());
  EXPECT_EQ(MessageRunner::start_sending(target.messenger(), Message(msg_tick),
                                         Time(10ms), -1, &clock)
                .error()
                .code,
            ErrorCode::invalid_argument);
  clock.advance(100ms);
  EXPECT_EQ(target.ticks(), 2);
  EXPECT_EQ(clock.next_timer(), std::nullopt);
}

TEST(MessageRunnerTest, BadChangesAreRefusedAndACountOfZeroPauses) {
  // What is tested: set_interval() and set_count() on an invalid runner;
  // on a valid one an interval of 0, a count of -2, a count of 0 and then
  // 2 again; start_sending() to an invalid target.
  // Success criteria: The invalid runner answers both with
  // invalid_argument; the valid one refuses the interval 0 and the count
  // -2 and keeps its settings; a count of 0 stops it (nothing scheduled,
  // nothing sent), a count of 2 restarts it for two more messages;
  // start_sending() to nobody is invalid_argument and schedules nothing.
  // Why it matters: Haiku's SetInterval() and SetCount() return an error
  // and change nothing; a runner set to 0 is paused, not dead.
  //
  // Given
  ManualClock clock;
  Target target;
  MessageRunner invalid(target.messenger(), Message(msg_tick), Time(0), -1, {},
                        &clock);
  MessageRunner runner(target.messenger(), Message(msg_tick), Time(10ms), -1,
                       {}, &clock);

  // When
  const auto invalid_interval = invalid.set_interval(Time(10ms));
  const auto invalid_count = invalid.set_count(1);
  const auto zero_interval = runner.set_interval(Time(0));
  const auto low_count = runner.set_count(-2);
  const auto paused = runner.set_count(0);
  const std::optional<Time> while_paused = clock.next_timer();
  clock.advance(50ms);
  const int ticks_paused = target.ticks();
  const auto restarted = runner.set_count(2);
  clock.advance(50ms);
  const int ticks_restarted = target.ticks();
  const auto to_nobody = MessageRunner::start_sending(
      Messenger(), Message(msg_tick), Time(10ms), 1, &clock);

  // Then
  EXPECT_EQ(invalid_interval.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(invalid_count.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(zero_interval.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(low_count.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(runner.interval(), Time(10ms));
  EXPECT_TRUE(paused.has_value());
  EXPECT_EQ(while_paused, std::nullopt);
  EXPECT_EQ(ticks_paused, 0);
  EXPECT_TRUE(restarted.has_value());
  EXPECT_EQ(ticks_restarted, 2);
  EXPECT_EQ(to_nobody.error().code, ErrorCode::invalid_argument);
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
  const MessageRunner runner(target.messenger(), Message(msg_tick), Time::max(),
                             3, {}, &clock);
  ASSERT_TRUE(runner.init_check().has_value());

  // When
  clock.advance(1000s);

  // Then
  EXPECT_EQ(clock.next_timer(), Time::max());
  EXPECT_EQ(target.ticks(), 0);
  EXPECT_EQ(runner.count(), 3);
}

TEST(MessageRunnerTest, ARunnerRestsAtTheEndOfTheClocksRange) {
  // What is tested: A runner with an interval of 1 µs and a count of 3 on a
  // ManualClock that starts 1 µs before the largest time, which is then
  // advanced by 1 µs, to the end of its range.
  // Success criteria: advance() returns; one message arrives, the one due
  // at the largest time; the count is 2 and the clock has no timer left.
  // Why it matters: The time after the largest one cannot be told, and the
  // runner took the largest one for it: at the end of the range that time
  // is now, so each message scheduled the next one at once. advance() sent
  // the whole count in one go, and never returned for an unlimited runner,
  // whose messages filled the memory.
  //
  // Given
  ManualClock clock(Time::max() - Time(1us));
  Target target;
  const MessageRunner runner(target.messenger(), Message(msg_tick), Time(1us),
                             3, {}, &clock);
  ASSERT_TRUE(runner.init_check().has_value());

  // When
  clock.advance(1us);

  // Then
  EXPECT_EQ(target.ticks(), 1);
  EXPECT_EQ(runner.count(), 2);
  EXPECT_EQ(clock.next_timer(), std::nullopt);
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
  HeldClock interval_clock;
  HeldClock count_clock;
  Target target;
  MessageRunner interval(target.messenger(), Message(msg_tick), Time(100ms), -1,
                         {}, &interval_clock);
  MessageRunner count(target.messenger(), Message(msg_tick), Time(100ms), -1,
                      {}, &count_clock);
  ASSERT_EQ(interval_clock.pending(), 1U);
  ASSERT_EQ(count_clock.pending(), 1U);

  // When
  const std::function<void()> late_interval = interval_clock.take();
  ASSERT_TRUE(interval.set_interval(Time(50ms)).has_value());
  late_interval();
  const std::function<void()> late_count = count_clock.take();
  ASSERT_TRUE(count.set_count(0).has_value());
  ASSERT_TRUE(count.set_count(-1).has_value());
  late_count();

  // Then
  EXPECT_EQ(interval_clock.pending(), 1U);
  EXPECT_EQ(count_clock.pending(), 1U);
  EXPECT_EQ(interval_clock.next_timer(), Time(50ms));
  EXPECT_EQ(target.ticks(), 0);
  EXPECT_EQ(interval.count(), -1);
  EXPECT_EQ(count.count(), -1);
}

}  // namespace
