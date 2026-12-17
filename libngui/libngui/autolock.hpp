/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Autolock: holds a Locker for the lifetime of a scope.

#include <libngui/locker.hpp>

namespace ngui {

/// Locks a Locker for the lifetime of a scope, as Haiku's BAutolock
/// (module G1). Unlike std::scoped_lock it can be asked whether the lock
/// was taken and can unlock early. Locking a Locker always succeeds; locking
/// a Looper fails only from a thread other than its own, a programming error
/// that asserts (ADR-138).
///
/// \code
/// Autolock lock(locker_);
/// if (!lock.is_locked())
///     return;
/// \endcode
class Autolock {
 public:
  /// Locks \a locker.
  /// \param locker The lock to take; it must outlive this object.
  explicit Autolock(Locker& locker);
  /// Locks \a locker; holds nothing if it is nullptr.
  /// \param locker The lock to take, or nullptr; it must outlive this object.
  explicit Autolock(Locker* locker);
  /// Unlocks, unless unlock() did already.
  ~Autolock();

  /// Not copyable.
  Autolock(const Autolock&) = delete;
  /// Not copyable.
  Autolock& operator=(const Autolock&) = delete;
  Autolock(Autolock&&) = delete;
  Autolock& operator=(Autolock&&) = delete;

  /// Whether this object holds the lock.
  /// \return true if the lock was taken and not yet released by unlock();
  /// false if locking failed or the locker was nullptr.
  [[nodiscard]] bool is_locked() const;
  /// Unlocks early; the destructor then does nothing.
  void unlock();

 private:
  Locker* locker_;
  bool locked_;
};

inline Autolock::Autolock(Locker& locker) : Autolock(&locker) {}

inline Autolock::Autolock(Locker* locker)
    : locker_(locker), locked_(locker != nullptr && locker->lock()) {}

inline Autolock::~Autolock() { unlock(); }

inline bool Autolock::is_locked() const { return locked_; }

inline void Autolock::unlock() {
  if (locked_) {
    locker_->unlock();
    locked_ = false;
  }
}

}  // namespace ngui
