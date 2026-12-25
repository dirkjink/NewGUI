// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief Clock: the time source of the toolkit; SystemClock, and ManualClock
/// for tests.

#include <libngui/export.hpp>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

namespace ngui {

/// The time source of the toolkit (rule T1 of specification 20.3):
/// everything that depends on time (timers of loopers, cursor blinking,
/// tooltips, key repeat, double clicks, animations) asks a Clock and never the
/// system clock, so that tests can control time.
///
/// Times are microseconds since the clock's own epoch, as Haiku's bigtime_t.
/// Actions run on the clock's own thread (SystemClock) or on the thread that
/// advances it (ManualClock), never with a lock of the clock held; they must be
/// short and should only send messages.
///
/// A program may install a clock of its own (set_default()). Its four members
/// are thread-safe (\ref threads), also while an action runs: every looper
/// thread schedules and cancels on the default clock, an action schedules
/// again on the thread it runs on, the test driver asks next_timer() from its
/// own. It runs and destroys an action with none of its locks held, as
/// schedule() says: a MessageRunner calls the clock with its own lock held,
/// and its action takes that lock.
class LIBNGUI_EXPORT Clock {
 public:
  /// A point in time: microseconds since the clock's epoch.
  using Time = std::chrono::microseconds;

  /// Identifies a scheduled action; never 0.
  using TimerId = std::uint64_t;

  Clock() = default;
  virtual ~Clock() = default;
  Clock(const Clock&) = delete;
  Clock& operator=(const Clock&) = delete;
  Clock(Clock&&) = delete;
  Clock& operator=(Clock&&) = delete;

  /// The current time.
  /// \return The current time, in microseconds since the clock's epoch.
  [[nodiscard]] virtual Time now() const = 0;
  /// Runs \a action once at \a when, or as soon as possible if that has passed.
  /// \param when When to run it, in microseconds since the clock's epoch.
  /// \param action What to run; it runs once, without a lock of the clock held,
  /// and is destroyed without one too, after it ran or was canceled: what it
  /// owns may use the clock as it ends.
  /// \return The id of the scheduled action, for cancel(); never 0.
  virtual TimerId schedule(Time when, std::function<void()> action) = 0;
  /// Cancels \a timer; false if it ran or is unknown. An action that is running
  /// is not waited for.
  /// \param timer The id schedule() returned.
  /// \return true if the action was still pending and is now canceled, false if
  /// it ran or is unknown.
  virtual bool cancel(TimerId timer) = 0;
  /// When the earliest scheduled action is due, for the idle check of the test
  /// driver (20.4, T3).
  /// \return The due time of the earliest scheduled action; std::nullopt if
  /// none is scheduled.
  [[nodiscard]] virtual std::optional<Time> next_timer() const = 0;

  /// The clock of the process: the system clock, unless set_default() replaced
  /// it.
  /// \return The default clock: the one set_default() set, else
  /// SystemClock::instance().
  [[nodiscard]] static Clock& get_default();
  /// Replaces the default clock, e.g. with a ManualClock in tests (M22);
  /// nullptr restores the system clock. Set it before anything schedules on it.
  /// \param clock The new default clock, not owned: it must outlive its use as
  /// the default; nullptr restores the system clock.
  static void set_default(Clock* clock);
};

/// Wait without a time limit (B_INFINITE_TIMEOUT): the one constant of
/// Messenger, Locker, the remote client and every other wait. Durations of the
/// toolkit are Clock::Time. What a negative duration does, the parameter that
/// takes it says (ADR-138): a programming error where it says "not negative"
/// (asserted, then ignored or taken as 0), clamped or refused where it says
/// so. The waits for a lock, a reply or the end of a looper
/// (Locker::lock_with_timeout(), Messenger::send_message() with a reply,
/// Messenger::wait_for_looper_quit()) count a negative timeout as 0 and do not
/// assert it, because a caller may hand on what is left of a deadline that has
/// run out meanwhile. A timeout of 0 does not wait: the call succeeds only if
/// it can at once.
inline constexpr Clock::Time infinite_timeout = (Clock::Time::max)();

/// The real time (steady, not affected by changes of the system time); actions
/// run on a thread of the clock.
class LIBNGUI_EXPORT SystemClock final : public Clock {
 public:
  /// A clock without a thread: the first schedule() starts it.
  SystemClock();
  /// Drops pending actions and joins the thread, if there is one.
  ~SystemClock() override;
  SystemClock(const SystemClock&) = delete;
  SystemClock& operator=(const SystemClock&) = delete;
  SystemClock(SystemClock&&) = delete;
  SystemClock& operator=(SystemClock&&) = delete;

  /// The clock of the process.
  /// \return The system clock of the process, made at the first call and
  /// destroyed with the static objects of the process, after main() returned.
  /// Its timer thread lives as long: Application::run() does not end it.
  [[nodiscard]] static SystemClock& instance();

  /// Microseconds since the steady clock's epoch.
  /// \return The current time, in microseconds since the steady clock's epoch.
  [[nodiscard]] Time now() const override;
  /// See Clock. The first call starts the clock's thread. If the system refuses
  /// one, the diagnostic handler hears of it (set_diagnostic_handler()), and
  /// the action waits until a later call gets the thread.
  /// \param when When to run it, in microseconds since the clock's epoch.
  /// \param action What to run; it runs once, without a lock of the clock held.
  /// \return The id of the scheduled action, for cancel(); never 0.
  TimerId schedule(Time when, std::function<void()> action) override;
  /// See Clock.
  /// \param timer The id schedule() returned.
  /// \return true if the action was still pending and is now canceled, false if
  /// it ran or is unknown.
  bool cancel(TimerId timer) override;
  /// See Clock.
  /// \return The due time of the earliest scheduled action; std::nullopt if
  /// none is scheduled.
  [[nodiscard]] std::optional<Time> next_timer() const override;

 private:
  void run();

  mutable std::mutex lock_;
  std::condition_variable changed_;
  std::multimap<Time, std::pair<TimerId, std::function<void()>>> timers_;
  TimerId next_id_ = 1;
  bool stopping_ = false;
  // started by the first schedule(), under lock_
  std::thread thread_;
};

/// A clock that stands still until the test advances it (specification 20.3,
/// T1): `clock.advance(500ms)` runs every action due until then, in order of
/// time, on the calling thread.
class LIBNGUI_EXPORT ManualClock final : public Clock {
 public:
  /// A clock at \a start.
  /// \param start The clock's first time, in microseconds since its epoch.
  explicit ManualClock(Time start = Time::zero());
  /// Drops the pending actions: each ends while the clock has no timers and
  /// holds no lock, so that what it owns may still cancel timers of this
  /// clock.
  ~ManualClock() override;
  ManualClock(const ManualClock&) = delete;
  ManualClock& operator=(const ManualClock&) = delete;
  ManualClock(ManualClock&&) = delete;
  ManualClock& operator=(ManualClock&&) = delete;

  /// The time the clock was advanced to.
  /// \return The time the clock was advanced to, in microseconds since its
  /// epoch.
  [[nodiscard]] Time now() const override;
  /// See Clock; nothing runs until advance().
  /// \param when When to run it, in microseconds since the clock's epoch.
  /// \param action What to run; it runs on the thread that calls advance().
  /// \return The id of the scheduled action, for cancel(); never 0.
  TimerId schedule(Time when, std::function<void()> action) override;
  /// See Clock.
  /// \param timer The id schedule() returned.
  /// \return true if the action was still pending and is now canceled, false if
  /// it ran or is unknown.
  bool cancel(TimerId timer) override;
  /// See Clock.
  /// \return The due time of the earliest scheduled action; std::nullopt if
  /// none is scheduled.
  [[nodiscard]] std::optional<Time> next_timer() const override;

  /// Moves time forward by \a duration. Each due action runs with now() at its
  /// own time, so that actions it schedules in turn are due when they should
  /// be. The clock stops at the largest Time: an advance beyond it ends
  /// there.
  /// \param duration How far to advance; not negative, which is a programming
  /// error: asserted, then taken as 0 (API consistency analysis
  /// 2026-12-16T15-02-14, finding 61).
  void advance(Time duration);

 private:
  mutable std::mutex lock_;
  Time now_;
  std::multimap<Time, std::pair<TimerId, std::function<void()>>> timers_;
  TimerId next_id_ = 1;
};

}  // namespace ngui
