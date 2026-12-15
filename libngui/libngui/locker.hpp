/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Locker: a recursive lock that knows its owner thread.

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <expected>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>

#include <libngui/error.hpp>
#include <libngui/export.hpp>

namespace ngui {

/// A recursive lock that knows its owner thread, as Haiku's BLocker (module
/// G1): the thread that holds it may lock it again and must unlock it as often.
/// Loopers and windows build on it.
///
/// Differences to Haiku:
/// - lock_with_timeout() takes a std::chrono duration and returns
///   std::expected; a timeout or a zero timeout on a held lock gives
///   ErrorCode::timed_out (B_TIMED_OUT, B_WOULD_BLOCK).
/// - Thread ids are std::thread::id; there is no semaphore (Sem()) and no
///   benaphore option, the lock is always cheap when it is free.
/// - lock(), try_lock() and unlock() make it a Lockable, so that
///   std::scoped_lock works (CONVENTION.md, section 6, Concurrency).
/// - Unlocking from a thread that does not hold the lock is a programming
///   error: debug builds stop with an assertion, release builds ignore it.
/// - Destroying a locker that a thread holds or waits for is undefined, as
///   for every C++ mutex.
/// - On the main thread of a running application a wait goes on with the
///   platform's work for that thread, which the holder may be waiting for
///   (e.g. a window that holds a lock shared with the application and
///   creates a platform window); Haiku's app_server has a thread of its
///   own.
class LIBNGUI_EXPORT Locker {
 public:
  /// Wait without a time limit (B_INFINITE_TIMEOUT).
  static constexpr std::chrono::microseconds infinite_timeout =
      (std::chrono::microseconds::max)();

  /// An unlocked locker; \a name is for debugging.
  Locker(std::string_view name = {});
  /// See the class description.
  ~Locker();

  /// Not copyable.
  Locker(const Locker&) = delete;
  /// Not copyable.
  Locker& operator=(const Locker&) = delete;
  Locker(Locker&&) = delete;
  Locker& operator=(Locker&&) = delete;

  /// Waits until the calling thread holds the lock; always true. With unlock()
  /// and try_lock() for std::scoped_lock.
  bool lock();
  /// As lock(), but waits at most \a timeout; timed_out if the lock stays held
  /// by another thread.
  std::expected<void, Error> lock_with_timeout(
      std::chrono::microseconds timeout);
  /// Releases one level; the lock is free when every lock() is matched.
  void unlock();

  /// The holder; std::thread::id() if it is free.
  std::thread::id locking_thread() const;
  /// Whether the calling thread holds the lock.
  bool is_locked() const;
  /// How often the holder has locked it, 0 if free.
  std::int32_t count_locks() const;
  /// Threads that hold or wait for the lock.
  std::int32_t count_lock_requests() const;
  /// The name given to the constructor.
  const std::string& name() const;

  /// lock_with_timeout(0) succeeded.
  bool try_lock();

 private:
  std::string name_;
  mutable std::mutex mutex_;
  std::condition_variable free_;
  std::thread::id owner_;
  std::int32_t count_ = 0;
  std::int32_t waiting_ = 0;
};

}  // namespace ngui
