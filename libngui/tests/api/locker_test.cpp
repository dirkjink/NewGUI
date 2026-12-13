/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/error.hpp>
#include <libngui/locker.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/autolock.hpp>

namespace {

using namespace ngui;
using namespace std::chrono_literals;

// Runs \a body on another thread and waits for it.
template <typename Body>
void on_other_thread(Body body) {
  std::thread thread(body);
  thread.join();
}

TEST(LockerTest, TheOwnerMayLockAgain) {
  // What is tested: lock() twice from one thread, the state queries, and
  // unlock() twice.
  // Success criteria: Both locks succeed; while held, is_locked() is true
  // for the owner and false for another thread, locking_thread() is the
  // owner and count_locks() counts both; after two unlock() calls the
  // locker is free.
  // Why it matters: Locker is recursive like Haiku's: a looper locks
  // itself while dispatching, and the handlers it calls lock it again.
  //
  // Given
  Locker locker("test");
  bool locked_elsewhere = true;

  // When / Then
  EXPECT_TRUE(locker.lock());
  EXPECT_TRUE(locker.lock());
  EXPECT_TRUE(locker.is_locked());
  EXPECT_EQ(locker.locking_thread(), std::this_thread::get_id());
  EXPECT_EQ(locker.count_locks(), 2);
  EXPECT_EQ(locker.count_lock_requests(), 1);
  on_other_thread([&] { locked_elsewhere = locker.is_locked(); });
  EXPECT_FALSE(locked_elsewhere);
  locker.unlock();
  EXPECT_EQ(locker.count_locks(), 1);
  locker.unlock();
  EXPECT_FALSE(locker.is_locked());
  EXPECT_EQ(locker.locking_thread(), std::thread::id());
  EXPECT_EQ(locker.count_locks(), 0);
  EXPECT_EQ(locker.name(), "test");
}

TEST(LockerTest, TimeoutsEndTheWait) {
  // What is tested: lock_with_timeout() and try_lock() from another thread
  // while the lock is held, with 0, 20 ms and a negative timeout, and
  // again after the lock is released.
  // Success criteria: While held, every attempt fails with timed_out, the
  // 20 ms one after at least 20 ms; after release the other thread gets
  // the lock at once, and lock_with_timeout() by the owner always succeeds.
  // Why it matters: Haiku's LockWithTimeout() lets a caller give up, e.g.
  // BLooper::LockLooperWithTimeout(); B_WOULD_BLOCK and B_TIMED_OUT become
  // ErrorCode::timed_out.
  //
  // Given
  Locker locker;
  locker.lock();
  ErrorCode zero{};
  ErrorCode twenty{};
  ErrorCode negative{};
  bool tried = true;
  std::chrono::steady_clock::duration waited{};

  // When
  on_other_thread([&] {
    zero = locker.lock_with_timeout(0us).error().code;
    const auto start = std::chrono::steady_clock::now();
    twenty = locker.lock_with_timeout(20ms).error().code;
    waited = std::chrono::steady_clock::now() - start;
    negative = locker.lock_with_timeout(-5ms).error().code;
    tried = locker.try_lock();
  });
  const bool again = locker.lock_with_timeout(0us).has_value();
  locker.unlock();
  locker.unlock();
  bool later = false;
  on_other_thread([&] {
    later = locker.lock_with_timeout(0us).has_value();
    locker.unlock();
  });

  // Then
  EXPECT_EQ(zero, ErrorCode::timed_out);
  EXPECT_EQ(twenty, ErrorCode::timed_out);
  EXPECT_GE(waited, 20ms);
  EXPECT_EQ(negative, ErrorCode::timed_out);
  EXPECT_FALSE(tried);
  EXPECT_TRUE(again);
  EXPECT_TRUE(later);
}

TEST(LockerTest, WaitingThreadsAreCounted) {
  // What is tested: count_lock_requests() while one thread holds the lock
  // and another waits for it, and the hand-over when the holder unlocks.
  // Success criteria: Two requests while one waits; the waiting thread
  // gets the lock once it is released, and afterwards there are none.
  // Why it matters: Haiku's CountLockRequests() tells whether others
  // wait; a waiter must wake up when the lock becomes free.
  //
  // Given
  Locker locker;
  locker.lock();
  std::atomic<bool> got = false;
  std::thread waiter([&] {
    locker.lock();
    got = true;
    locker.unlock();
  });

  // When
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (locker.count_lock_requests() < 2 &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }
  const std::int32_t requests = locker.count_lock_requests();
  const bool got_early = got;
  locker.unlock();
  waiter.join();

  // Then
  EXPECT_EQ(requests, 2);
  EXPECT_FALSE(got_early);
  EXPECT_TRUE(got);
  EXPECT_EQ(locker.count_lock_requests(), 0);
}

TEST(LockerTest, LockingExcludesOtherThreads) {
  // What is tested: Four threads each increment a plain counter 20,000
  // times, under std::scoped_lock on the locker with a nested Autolock.
  // Success criteria: The counter ends at exactly 80,000.
  // Why it matters: Mutual exclusion is the point of the lock; the
  // Lockable interface makes std::scoped_lock usable, as the conventions
  // prefer it to AutoLock (CONVENTION.md, section 6, Concurrency).
  //
  // Given
  Locker locker;
  std::int64_t counter = 0;

  // When
  std::vector<std::thread> threads;
  threads.reserve(4);
  for (int t = 0; t < 4; t++) {
    threads.emplace_back([&] {
      for (int i = 0; i < 20000; i++) {
        const std::scoped_lock outer(locker);
        const Autolock inner(locker);
        counter++;
      }
    });
  }
  for (std::thread& thread : threads) {
    thread.join();
  }

  // Then
  EXPECT_EQ(counter, 80000);
  EXPECT_EQ(locker.count_locks(), 0);
}

TEST(LockerTest, UnlockWithoutLockIsAProgrammingError) {
  // What is tested: unlock() on a locker the calling thread does not hold.
  // Success criteria: Debug builds stop with an assertion; release builds
  // ignore the call, and the locker still works.
  // Why it matters: Haiku stops in the debugger here; releasing someone
  // else's lock would break the mutual exclusion silently.
  //
  // Given
  Locker locker;

  // When / Then
  EXPECT_DEBUG_DEATH(locker.unlock(), "does not hold the lock");
  EXPECT_TRUE(locker.lock());
  EXPECT_EQ(locker.count_locks(), 1);
  locker.unlock();
}

TEST(LockerTest, AutolockHoldsForItsScope) {
  // What is tested: Autolock with a locker, with nullptr, and with an
  // early unlock().
  // Success criteria: It holds the lock until its scope ends or unlock()
  // is called, and only once; with nullptr it holds nothing.
  // Why it matters: The classic Haiku pattern `BAutolock lock(x); if
  // (!lock.IsLocked()) return;` must work as it does there.
  //
  // Given
  Locker locker;

  // When / Then
  {
    Autolock lock(locker);
    EXPECT_TRUE(lock.is_locked());
    EXPECT_TRUE(locker.is_locked());
    lock.unlock();
    EXPECT_FALSE(lock.is_locked());
    EXPECT_FALSE(locker.is_locked());
  }
  EXPECT_EQ(locker.count_locks(), 0);
  {
    const Autolock lock(&locker);
    EXPECT_EQ(locker.count_locks(), 1);
  }
  EXPECT_EQ(locker.count_locks(), 0);
  const Autolock none(nullptr);
  EXPECT_FALSE(none.is_locked());
}

}  // namespace
