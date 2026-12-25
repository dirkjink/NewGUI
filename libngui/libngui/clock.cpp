// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/clock.hpp>

#include <libngui/private/foundation/report_diagnostic.hpp>
#include <libngui/private/foundation/start_thread.hpp>

#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <format>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

namespace ngui {

namespace {

// The clock set_default() set; nullptr for the system clock.
std::atomic<Clock*>& default_clock() {
  static std::atomic<Clock*> value = nullptr;
  return value;
}

// The latest time the steady clock can wait for.
constexpr Clock::Time latest = std::chrono::duration_cast<Clock::Time>(
    std::chrono::steady_clock::duration::max());

// Takes the timer \a id out of \a timers; empty if it was not there.
// Invariant: the caller unlocks the clock before the node ends: what an action
// owns may cancel timers of the clock when it is destroyed (the last owner
// of a MessageRunner), which locks the clock again
// (ClockTest.AnActionMayCancelTimersWhenItIsDestroyed).
template <typename Timers>
typename Timers::node_type take(Timers& timers, Clock::TimerId id) {
  const auto found = std::ranges::find_if(
      timers, [id](const auto& entry) { return entry.second.first == id; });
  if (found == timers.end()) {
    return {};
  }
  return timers.extract(found);
}

}  // namespace

Clock& Clock::get_default() {
  Clock* clock = default_clock().load();
  return clock != nullptr ? *clock : SystemClock::instance();
}

void Clock::set_default(Clock* clock) { default_clock().store(clock); }

SystemClock::SystemClock() = default;

SystemClock::~SystemClock() {
  // the pending actions end without the lock, as everywhere (take())
  decltype(timers_) dropped;
  {
    const std::scoped_lock lock(lock_);
    stopping_ = true;
    dropped.swap(timers_);
  }
  changed_.notify_all();
  if (thread_.joinable()) {
    thread_.join();
  }
}

SystemClock& SystemClock::instance() {
  static SystemClock clock;
  return clock;
}

Clock::Time SystemClock::now() const {
  return std::chrono::duration_cast<Time>(
      std::chrono::steady_clock::now().time_since_epoch());
}

Clock::TimerId SystemClock::schedule(Time when, std::function<void()> action) {
  TimerId id = 0;
  std::optional<std::string> refused;
  {
    const std::scoped_lock lock(lock_);
    id = next_id_++;
    timers_.emplace(when, std::make_pair(id, std::move(action)));
    if (!thread_.joinable()) {
      // The system may refuse a thread. No exception crosses the API
      // (ADR-015): the action waits, and the next one tries again.
      try {
        thread_ = details::start_thread([this] { run(); });
      } catch (const std::system_error& error) {
        refused = error.what();
      }
    }
  }
  changed_.notify_all();
  if (refused.has_value()) {
    details::report_diagnostic(std::format(
        "no thread for the system clock, its timers wait: {}", *refused));
  }
  return id;
}

bool SystemClock::cancel(TimerId timer) {
  decltype(timers_)::node_type canceled;
  {
    const std::scoped_lock lock(lock_);
    canceled = take(timers_, timer);
  }
  return !canceled.empty();
}

std::optional<Clock::Time> SystemClock::next_timer() const {
  const std::scoped_lock lock(lock_);
  if (timers_.empty()) {
    return std::nullopt;
  }
  return timers_.begin()->first;
}

void SystemClock::run() {
  std::unique_lock lock(lock_);
  while (!stopping_) {
    if (timers_.empty()) {
      changed_.wait(lock);
      continue;
    }
    const Time due = timers_.begin()->first;
    // A due time beyond the steady clock's range never comes; the wait
    // ends only for a new timer or the end of the clock.
    if (due >= latest) {
      changed_.wait(lock);
      continue;
    }
    if (due > now()) {
      changed_.wait_until(
          lock,
          std::chrono::steady_clock::time_point(
              std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                  due)));
      continue;
    }
    auto due_timer = timers_.extract(timers_.begin());
    lock.unlock();
    due_timer.mapped().second();
    // the action ends before the lock is taken again (take())
    due_timer = {};
    lock.lock();
  }
}

ManualClock::ManualClock(Time start) : now_(start) {}

ManualClock::~ManualClock() {
  // The pending actions end before the list of timers does, and without the
  // lock, as everywhere (take()): what an action owns may cancel a timer of
  // this clock as it ends, and must then find a clock without timers, not a
  // list that is taking itself apart. One of them may also schedule anew,
  // which is dropped in the next round.
  for (;;) {
    decltype(timers_) dropped;
    {
      const std::scoped_lock lock(lock_);
      dropped.swap(timers_);
    }
    if (dropped.empty()) {
      return;
    }
  }
}

Clock::Time ManualClock::now() const {
  const std::scoped_lock lock(lock_);
  return now_;
}

Clock::TimerId ManualClock::schedule(Time when, std::function<void()> action) {
  const std::scoped_lock lock(lock_);
  const TimerId id = next_id_++;
  timers_.emplace(when, std::make_pair(id, std::move(action)));
  return id;
}

bool ManualClock::cancel(TimerId timer) {
  decltype(timers_)::node_type canceled;
  {
    const std::scoped_lock lock(lock_);
    canceled = take(timers_, timer);
  }
  return !canceled.empty();
}

std::optional<Clock::Time> ManualClock::next_timer() const {
  const std::scoped_lock lock(lock_);
  if (timers_.empty()) {
    return std::nullopt;
  }
  return timers_.begin()->first;
}

void ManualClock::advance(Time duration) {
  assert(duration >= Time::zero() && "ManualClock::advance(): negative");
  std::unique_lock lock(lock_);
  // the end of the clock's range is the furthest it goes; the sum beyond
  // it would be a signed overflow
  const Time step = std::max(duration, Time::zero());
  const Time end = now_ > Time::max() - step ? Time::max() : now_ + step;
  while (!timers_.empty() && timers_.begin()->first <= end) {
    now_ = std::max(now_, timers_.begin()->first);
    auto due_timer = timers_.extract(timers_.begin());
    lock.unlock();
    due_timer.mapped().second();
    // the action ends before the lock is taken again (take())
    due_timer = {};
    lock.lock();
  }
  now_ = end;
}

}  // namespace ngui
