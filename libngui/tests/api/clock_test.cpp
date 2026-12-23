/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/clock.hpp>
#include <libngui/details/platform_config.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <ctime>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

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

#if !LIBNGUI_IS(OS_WINDOWS)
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
#if LIBNGUI_IS(OS_WINDOWS)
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

// Cancels a timer of its clock when it is destroyed, as a MessageRunner
// does with its own.
class CancelsAtItsEnd {
 public:
  CancelsAtItsEnd(Clock& clock, Clock::TimerId timer)
      : clock_(clock), timer_(timer) {}
  ~CancelsAtItsEnd() { (void)clock_.cancel(timer_); }
  CancelsAtItsEnd(const CancelsAtItsEnd&) = delete;
  CancelsAtItsEnd& operator=(const CancelsAtItsEnd&) = delete;
  CancelsAtItsEnd(CancelsAtItsEnd&&) = delete;
  CancelsAtItsEnd& operator=(CancelsAtItsEnd&&) = delete;

 private:
  Clock& clock_;
  Clock::TimerId timer_;
};

// An action for a clock that does nothing and is the only owner of an
// object that cancels \a timer of \a clock at its end.
std::function<void()> owning_action(Clock& clock, Clock::TimerId timer) {
  auto owner = std::make_shared<CancelsAtItsEnd>(clock, timer);
  return [kept = std::move(owner)] {};
}

// What became of the timers whose cancellation hung on the end of another
// timer's action.
struct OwnedTimersOutcome {
  bool manual_canceled;
  bool manual_cancel_dropped_the_other;
  bool manual_advance_dropped_the_other;
  bool system_canceled;
  bool system_cancel_dropped_the_other;
  bool system_run_dropped_the_other;
};

// Ends actions that own a CancelsAtItsEnd in every way a clock ends them:
// cancel(), after they ran, and with the clock; on a thread of its own, so
// that a clock that destroys them under its lock (a self-deadlock) cannot
// hang the test. The outcome is set after the last clock is destroyed.
void end_owning_actions(
    const std::shared_ptr<std::promise<OwnedTimersOutcome>>& outcome) {
  OwnedTimersOutcome result{};
  {
    ManualClock clock;
    const Clock::TimerId other = clock.schedule(Time(1h), [] {});
    const Clock::TimerId owning =
        clock.schedule(Time(2h), owning_action(clock, other));
    result.manual_canceled = clock.cancel(owning);
    result.manual_cancel_dropped_the_other = !clock.next_timer().has_value();

    const Clock::TimerId later = clock.schedule(Time(3h), [] {});
    clock.schedule(Time(10ms), owning_action(clock, later));
    clock.advance(20ms);
    result.manual_advance_dropped_the_other = !clock.next_timer().has_value();
  }
  {
    SystemClock clock;
    const Time start = clock.now();
    const Clock::TimerId other = clock.schedule(start + Time(1h), [] {});
    const Clock::TimerId owning =
        clock.schedule(start + Time(2h), owning_action(clock, other));
    result.system_canceled = clock.cancel(owning);
    result.system_cancel_dropped_the_other = !clock.next_timer().has_value();

    const Clock::TimerId later = clock.schedule(start + Time(3h), [] {});
    clock.schedule(clock.now() + Time(10ms), owning_action(clock, later));
    for (int i = 0; i < 500 && clock.next_timer().has_value(); i++) {
      std::this_thread::sleep_for(10ms);
    }
    result.system_run_dropped_the_other = !clock.next_timer().has_value();

    // pending when the clock ends: dropped with it
    const Clock::TimerId last = clock.schedule(start + Time(4h), [] {});
    clock.schedule(start + Time(5h), owning_action(clock, last));
  }
  outcome->set_value(result);
}

TEST(ClockTest, AnActionMayCancelTimersWhenItIsDestroyed) {
  // What is tested: A ManualClock and a SystemClock of its own, each with
  // a timer whose action is the only owner of an object that cancels
  // another timer of the same clock in its destructor (as the last owner
  // of a MessageRunner does): the owning timer is canceled; an owning
  // timer runs and is dropped; the system clock is destroyed with such a
  // timer pending. All on a thread of its own.
  // Success criteria: Everything ends within 10 s; cancel() returns true,
  // and each time the other timer is gone as well (next_timer() is empty).
  // Why it matters: Finding 3 of the defect analysis 2026-12-19T12-40-14: the
  // clocks destroyed actions while holding their lock, so that such a
  // destructor locked the same std::mutex again: the thread that canceled,
  // advanced or ended the clock blocked for ever.
  //
  // Given
  auto outcome = std::make_shared<std::promise<OwnedTimersOutcome>>();
  std::future<OwnedTimersOutcome> future = outcome->get_future();

  // When
  std::thread(end_owning_actions, outcome).detach();

  // Then
  ASSERT_EQ(future.wait_for(10s), std::future_status::ready)
      << "a clock destroyed an action under its lock";
  const OwnedTimersOutcome result = future.get();
  EXPECT_TRUE(result.manual_canceled);
  EXPECT_TRUE(result.manual_cancel_dropped_the_other);
  EXPECT_TRUE(result.manual_advance_dropped_the_other);
  EXPECT_TRUE(result.system_canceled);
  EXPECT_TRUE(result.system_cancel_dropped_the_other);
  EXPECT_TRUE(result.system_run_dropped_the_other);
}

TEST(ClockTest, AManualClockEndsWithActionsThatCancelEachOther) {
  // What is tested: A ManualClock destroyed with three pending timers; the
  // action of the middle one is the only owner of an object that cancels
  // the latest timer of the same clock when it ends (as the last owner of a
  // MessageRunner does).
  // Success criteria: No freed memory is touched (the address sanitizer
  // tells). The owned object ends once, and its cancel() finds no timer:
  // the clock is empty by then.
  // Why it matters: What an action owns may use the clock as it ends
  // (Clock::schedule()). ManualClock had no destructor of its own, so its
  // list of timers destroyed the actions while it took itself apart, and a
  // cancel() from there walked nodes that were freed already (a heap use
  // after free); SystemClock detaches its timers first.
  //
  // Given
  int ended = 0;
  bool found = true;

  // When
  {
    ManualClock clock;
    clock.schedule(Time(1h), [] {});
    const Clock::TimerId latest = clock.schedule(Time(3h), [] {});
    std::shared_ptr<void> owner(nullptr, [&](void* /*unused*/) {
      ended++;
      found = clock.cancel(latest);
    });
    clock.schedule(Time(2h), [kept = std::move(owner)] {});
  }

  // Then
  EXPECT_EQ(ended, 1);
  EXPECT_FALSE(found);
}

TEST(ClockTest, AManualClockStopsAtTheEndOfItsRange) {
  // What is tested: A ManualClock that starts 10 µs before Clock::Time's
  // largest value, with an action 5 µs later and one at the largest value;
  // advance() by an hour, then by 1 µs more.
  // Success criteria: Both actions run, and now() is the largest value
  // after each advance.
  // Why it matters: The start of a ManualClock is the test's choice, and
  // advance() added the duration to it unchecked: beyond the range that is
  // a signed overflow, which is undefined behavior and in practice a clock
  // that jumps back by 584 000 years.
  //
  // Given
  ManualClock clock(Time::max() - Time(10us));
  bool before_the_end = false;
  bool at_the_end = false;
  clock.schedule(Time::max() - Time(5us), [&] { before_the_end = true; });
  clock.schedule(Time::max(), [&] { at_the_end = true; });

  // When
  clock.advance(1h);
  const Time after_an_hour = clock.now();
  clock.advance(1us);

  // Then
  EXPECT_TRUE(before_the_end);
  EXPECT_TRUE(at_the_end);
  EXPECT_EQ(after_an_hour, Time::max());
  EXPECT_EQ(clock.now(), Time::max());
  EXPECT_EQ(clock.next_timer(), std::nullopt);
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
