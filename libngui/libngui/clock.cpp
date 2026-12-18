/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/clock.hpp>

#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <functional>
#include <mutex>
#include <optional>
#include <utility>

namespace ngui {

namespace {

std::atomic<Clock*>& default_text_system() {
  static std::atomic<Clock*> value = nullptr;
  return value;
}

// The latest time the steady clock can wait for.
constexpr Clock::Time latest = std::chrono::duration_cast<Clock::Time>(
    std::chrono::steady_clock::duration::max());

// Removes the timer \a id from \a timers; whether it was there.
template <typename Timers>
bool erase(Timers& timers, Clock::TimerId id) {
  const auto found = std::find_if(
      timers.begin(), timers.end(),
      [id](const auto& entry) { return entry.second.first == id; });
  if (found == timers.end()) {
    return false;
  }
  timers.erase(found);
  return true;
}

}  // namespace

Clock& Clock::get_default() {
  Clock* clock = default_text_system().load();
  return clock != nullptr ? *clock : SystemClock::instance();
}

void Clock::set_default(Clock* clock) { default_text_system().store(clock); }

SystemClock::SystemClock() : thread_([this] { run(); }) {}

SystemClock::~SystemClock() {
  {
    const std::scoped_lock lock(lock_);
    stopping_ = true;
    timers_.clear();
  }
  changed_.notify_all();
  thread_.join();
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
  {
    const std::scoped_lock lock(lock_);
    id = next_id_++;
    timers_.emplace(when, std::make_pair(id, std::move(action)));
  }
  changed_.notify_all();
  return id;
}

bool SystemClock::cancel(TimerId timer) {
  const std::scoped_lock lock(lock_);
  return erase(timers_, timer);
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
    const std::function<void()> action =
        std::move(timers_.begin()->second.second);
    timers_.erase(timers_.begin());
    lock.unlock();
    action();
    lock.lock();
  }
}

ManualClock::ManualClock(Time start) : now_(start) {}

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
  const std::scoped_lock lock(lock_);
  return erase(timers_, timer);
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
  const Time end = now_ + std::max(duration, Time::zero());
  while (!timers_.empty() && timers_.begin()->first <= end) {
    now_ = std::max(now_, timers_.begin()->first);
    const std::function<void()> action =
        std::move(timers_.begin()->second.second);
    timers_.erase(timers_.begin());
    lock.unlock();
    action();
    lock.lock();
  }
  now_ = end;
}

}  // namespace ngui
