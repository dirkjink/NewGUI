/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/clock.hpp>

#include <atomic>
#include <ctime>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

namespace {

using namespace ngui;
using namespace std::chrono_literals;
using Time = Clock::Time;

TEST(ClockTest, ManualClockRunsDueActionsInOrder) {
  // What is tested: A ManualClock with actions at 30, 10, 20 and 50 ms,
  // one of them canceled, one scheduling another 5 ms later; advance()
  // by 25 ms and by 10 ms.
  // Success criteria: Nothing runs before advance(); the first advance
  // runs 10, 20 and the follow-up at 15 in order of time, each seeing
  // now() at its own time; the second runs 30; the canceled action never
  // runs; next_timer() names the earliest pending action.
  // Why it matters: Rule T1 (specification 20.3): tests drive time
  // themselves, e.g. a blinking cursor or a message runner, without
  // waiting and without races.
  //
  // Given
  ManualClock clock;
  std::vector<std::string> ran;
  const auto log = [&](const std::string& name) {
    return [&ran, &clock, name] {
      ran.push_back(name + "@" + std::to_string(clock.now().count() / 1000));
    };
  };
  clock.schedule(Time(30ms), log("c"));
  clock.schedule(Time(10ms), [&] {
    log("a")();
    clock.schedule(clock.now() + Time(5ms), log("follow"));
  });
  clock.schedule(Time(20ms), log("b"));
  const Clock::TimerId canceled = clock.schedule(Time(50ms), log("never"));

  // When / Then
  EXPECT_TRUE(ran.empty());
  EXPECT_EQ(clock.next_timer(), Time(10ms));
  clock.advance(25ms);
  EXPECT_EQ(ran, (std::vector<std::string>{"a@10", "follow@15", "b@20"}));
  EXPECT_EQ(clock.now(), Time(25ms));
  EXPECT_TRUE(clock.cancel(canceled));
  EXPECT_FALSE(clock.cancel(canceled));
  clock.advance(100ms);
  EXPECT_EQ(ran.back(), "c@30");
  EXPECT_EQ(ran.size(), 4U);
  EXPECT_EQ(clock.next_timer(), std::nullopt);
  EXPECT_EQ(clock.now(), Time(125ms));
}

TEST(ClockTest, SystemClockRunsActionsOnItsThread) {
  // What is tested: The system clock with an action 20 ms ahead and a
  // canceled one.
  // Success criteria: The action runs once, not before its time, on a
  // thread other than the caller's; the canceled one does not run.
  // Why it matters: The real clock drives timers in a running program;
  // the clock's own thread keeps the loopers free.
  //
  // Given
  SystemClock& clock = SystemClock::instance();
  std::promise<std::pair<Time, std::thread::id>> ran;
  std::atomic<bool> cancelled_ran = false;
  const Time start = clock.now();

  // When
  const Clock::TimerId canceled =
      clock.schedule(start + Time(5ms), [&] { cancelled_ran = true; });
  EXPECT_TRUE(clock.cancel(canceled));
  clock.schedule(start + Time(20ms), [&] {
    ran.set_value({clock.now(), std::this_thread::get_id()});
  });
  auto future = ran.get_future();
  ASSERT_EQ(future.wait_for(5s), std::future_status::ready);
  const auto [when, thread] = future.get();
  std::this_thread::sleep_for(10ms);

  // Then
  EXPECT_GE(when - start, Time(20ms));
  EXPECT_NE(thread, std::this_thread::get_id());
  EXPECT_FALSE(cancelled_ran);
}

#if !defined(_WIN32)
// What a system clock with a timer at the end of Clock::Time's range did
// in 500 ms.
struct FarTimerOutcome {
  bool near_ran;
  bool far_ran;
  double processor_seconds;
};

// Runs a system clock of its own with an action at Clock::Time::max() and
// another 20 ms ahead, on a thread of its own, so that a clock that spins
// and starves its callers cannot hang the test; the outcome is set before
// the clock is destroyed.
void run_a_far_timer(
    const std::shared_ptr<std::promise<FarTimerOutcome>>& outcome) {
  std::atomic<bool> far_ran = false;
  std::promise<void> near_ran;
  SystemClock clock;
  clock.schedule(Time::max(), [&] { far_ran = true; });
  const std::clock_t start = std::clock();
  clock.schedule(clock.now() + Time(20ms), [&] { near_ran.set_value(); });
  const bool near_in_time =
      near_ran.get_future().wait_for(5s) == std::future_status::ready;
  std::this_thread::sleep_for(500ms);
  outcome->set_value(
      {.near_ran = near_in_time,
       .far_ran = far_ran,
       .processor_seconds =
           static_cast<double>(std::clock() - start) / CLOCKS_PER_SEC});
}
#endif

TEST(ClockTest, ATimerBeyondTheSteadyClocksRangeLetsTheClockSleep) {
  // What is tested: A system clock of its own with an action at the end
  // of Clock::Time's range, beyond that of the steady clock, and a second
  // action 20 ms ahead; the process's processor time over 500 ms.
  // Success criteria: Within 10 s: the near action runs, the far one
  // does not, and the process uses less than 50 ms of processor time
  // while the clock waits.
  // Why it matters: A due time beyond the steady clock's range overflowed
  // when it was converted for the wait (undefined behavior); in practice
  // the wait ended at once, and the clock's thread spun at full load and
  // starved everyone who needed its lock.
  //
  // Given
#if defined(_WIN32)
  GTEST_SKIP() << "std::clock() measures wall time on Windows";
#else
  auto outcome = std::make_shared<std::promise<FarTimerOutcome>>();
  std::future<FarTimerOutcome> future = outcome->get_future();

  // When
  std::thread(run_a_far_timer, outcome).detach();

  // Then
  ASSERT_EQ(future.wait_for(10s), std::future_status::ready)
      << "the clock's thread spins and starves its callers";
  const FarTimerOutcome result = future.get();
  EXPECT_TRUE(result.near_ran);
  EXPECT_FALSE(result.far_ran);
  EXPECT_LT(result.processor_seconds, 0.05);
#endif
}

TEST(ClockTest, TheDefaultClockCanBeReplaced) {
  // What is tested: Clock::get_default() before, during and after
  // set_default() with a ManualClock.
  // Success criteria: The system clock by default, the manual clock while
  // it is set, the system clock again after set_default(nullptr).
  // Why it matters: The test environment (M22) swaps in a manual clock
  // for the whole toolkit.
  //
  // Given
  ManualClock manual;

  // When / Then
  EXPECT_EQ(&Clock::get_default(), &SystemClock::instance());
  Clock::set_default(&manual);
  EXPECT_EQ(&Clock::get_default(), &manual);
  Clock::set_default(nullptr);
  EXPECT_EQ(&Clock::get_default(), &SystemClock::instance());
}

}  // namespace
