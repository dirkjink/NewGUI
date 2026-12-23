/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Locker: a recursive lock that knows its owner thread.

#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/export.hpp>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <expected>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>

namespace ngui {

/// A recursive lock that knows its owner thread, as Haiku's BLocker: the
/// thread that holds it may lock it again and must unlock it as often. It
/// guards data that an application shares between threads; loopers and windows
/// have no lock, their thread alone touches them.
///
/// Differences to Haiku:
/// - lock_with_timeout() takes a std::chrono duration and returns
///   std::expected; a timeout or a zero timeout on a held lock gives
///   ErrorCode::timed_out (B_TIMED_OUT, B_WOULD_BLOCK).
/// - Thread ids are std::thread::id; there is no semaphore (Sem()) and no
///   benaphore option, the lock is always cheap when it is free.
/// - lock(), try_lock() and unlock() make it a Lockable, so that
///   std::scoped_lock works (the template's rule CODE-29, concurrency).
/// - Unlocking from a thread that does not hold the lock is a programming
///   error: debug builds stop with an assertion, release builds ignore it.
/// - Destroying a locker that a thread holds or waits for is undefined, as
///   for every C++ mutex.
/// - On the main thread of a running application a wait goes on with the
///   platform's work for that thread, which the holder may be waiting for
///   (e.g. a window that holds a lock shared with the application and
///   creates a platform window); Haiku's app_server has a thread of its
///   own. That work runs nested inside the wait (ADR-002). A zero timeout
///   is no wait: try_lock() and lock_with_timeout() with 0 run none of it.
class LIBNGUI_EXPORT Locker {
 public:
  /// An unlocked locker; \a name is for debugging.
  /// \param name A name for debugging, returned by name(); may be empty.
  explicit Locker(std::string_view name = {});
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
  /// \return true once the calling thread holds the lock.
  bool lock();
  /// As lock(), but waits at most \a timeout; timed_out if the lock stays held
  /// by another thread.
  /// \param timeout The longest wait. 0 does not wait: it fails at once if
  /// another thread holds the lock, on the main thread too, where it runs
  /// none of the platform's work. A negative timeout counts as 0 and is not
  /// asserted (ngui::infinite_timeout says why). ngui::infinite_timeout waits
  /// without a limit.
  /// \return Nothing once the calling thread holds the lock (at once if it held
  /// it already); ErrorCode::timed_out if another thread held it for all of
  /// \a timeout.
  [[nodiscard]] std::expected<void, Error> lock_with_timeout(
      std::chrono::microseconds timeout);
  /// Releases one level; the lock is free when every lock() is matched.
  void unlock();

  /// The holder; std::thread::id() if it is free.
  /// \return The id of the thread that holds the lock; std::thread::id() if it
  /// is free.
  [[nodiscard]] std::thread::id locking_thread() const;
  /// Whether the calling thread holds the lock.
  /// \return true if the calling thread holds the lock, false if it is free or
  /// another thread holds it.
  [[nodiscard]] bool is_locked() const;
  /// How often the holder has locked it, 0 if free.
  /// \return The holder's number of locks not yet unlocked; 0 if the lock is
  /// free.
  [[nodiscard]] std::int32_t count_locks() const;
  /// Threads that hold or wait for the lock.
  /// \return The number of threads waiting, plus one if the lock is held.
  [[nodiscard]] std::int32_t count_lock_requests() const;
  /// The name given to the constructor.
  /// \return The name; empty if none was given.
  [[nodiscard]] const std::string& name() const;

  /// lock_with_timeout(0) succeeded: it never waits, and on the main thread
  /// it runs none of the platform's work, so std::scoped_lock may call it
  /// with other locks held.
  /// \return true if the calling thread now holds the lock, false if another
  /// thread holds it.
  [[nodiscard]] bool try_lock();

 private:
  std::string name_;
  mutable std::mutex mutex_;
  std::condition_variable free_;
  std::thread::id owner_;
  std::int32_t count_ = 0;
  std::int32_t waiting_ = 0;
};

}  // namespace ngui
