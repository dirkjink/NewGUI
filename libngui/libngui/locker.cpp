/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/locker.hpp>

#include <cassert>
#include <cstdint>
#include <expected>
#include <mutex>
#include <string_view>
#include <thread>

#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/private/looper_port.hpp>

namespace ngui {

Locker::Locker(std::string_view name) : name_(name) {}

Locker::~Locker() = default;

bool Locker::lock() { return lock_with_timeout(infinite_timeout).has_value(); }

std::expected<void, Error> Locker::lock_with_timeout(
    std::chrono::microseconds timeout) {
  const std::thread::id self = std::this_thread::get_id();
  std::unique_lock guard(mutex_);
  if (owner_ == self) {
    count_++;
    return {};
  }

  // A steady deadline, so that changes of the system time do not shorten
  // or lengthen the wait; a timeout beyond the range of the clock counts
  // as infinite. NewGUI: the main thread goes on with the platform's work
  // meanwhile (WaitingWork): the holder may be waiting for it, e.g. a
  // window that holds a lock shared with the application and creates a
  // platform window.
  waiting_++;
  const bool acquired = details::wait_serving_work(
      free_, guard, timeout, [this] { return count_ == 0; });
  waiting_--;
  if (!acquired) {
    return failure(ErrorCode::timed_out, "the lock \"" + name_ + "\" is held");
  }
  owner_ = self;
  count_ = 1;
  return {};
}

void Locker::unlock() {
  std::unique_lock guard(mutex_);
  const bool owned = owner_ == std::this_thread::get_id() && count_ > 0;
  assert(owned &&
         "BLocker::Unlock() from a thread that does not hold the lock");
  if (!owned) {
    return;
  }
  if (--count_ > 0) {
    return;
  }
  owner_ = std::thread::id();
  guard.unlock();
  free_.notify_one();
}

std::thread::id Locker::locking_thread() const {
  const std::scoped_lock guard(mutex_);
  return owner_;
}

bool Locker::is_locked() const {
  const std::scoped_lock guard(mutex_);
  return count_ > 0 && owner_ == std::this_thread::get_id();
}

std::int32_t Locker::count_locks() const {
  const std::scoped_lock guard(mutex_);
  return count_;
}

std::int32_t Locker::count_lock_requests() const {
  const std::scoped_lock guard(mutex_);
  return waiting_ + (count_ > 0 ? 1 : 0);
}

const std::string& Locker::name() const { return name_; }

bool Locker::try_lock() {
  return lock_with_timeout(std::chrono::microseconds::zero()).has_value();
}

}  // namespace ngui
