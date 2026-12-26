// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// The shared parts of a looper: its message queue, which
// messengers reach through a weak reference, and what a delivered message
// carries: its target handler and whom to reply to.
//
// Invariant: who owns the queue (LooperPort): its looper (Looper::port_), the
// thread of a looper that runs on one of its own, for the last statements of
// that thread, and a call in progress for its length (the lock() of a
// messenger's weak reference). A messenger never keeps it alive. The port
// therefore goes with its looper: the looper's thread destroys the looper,
// then calls finish(), then lets the port go. What a messenger needs after
// that it has to copy, as it does the serial().

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <expected>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace ngui {
class Looper;
}  // namespace ngui

namespace ngui::details {

// Quits a looper without asking quit_requested() (Haiku's _QUIT_).
inline constexpr std::uint32_t quit_now = four_char_code("_QIT");

// Runs the work of run_on_looper() on the looper's thread and replies. The
// message carries only the work's number ("work", int64), which the looper
// looks up, so that a request that times out can take its work back.
inline constexpr std::uint32_t msg_run_on_looper = four_char_code("_RUN");

// The queue of a looper. push() from any thread, pop() only on the looper
// thread. Closed when the loop ends: further messages are refused, queued
// ones are destroyed, which answers waiting senders with msg_no_reply.
class LooperPort {
 public:
  // What a looper is doing, for the test kit's wait_for_idle().
  struct State {
    std::string name;
    std::size_t queued = 0;
    bool dispatching = false;
    std::uint32_t handling = 0;          // the what in hand while dispatching
    std::vector<std::uint32_t> waiting;  // the what of each queued message
    bool ending = false;  // its loop ended, the looper is not destroyed yet
  };

  // A new port, known to states() while it lives.
  [[nodiscard]] static std::shared_ptr<LooperPort> create();
  // The ports of loopers that were started (Looper::run(), Application::run())
  // and are not destroyed yet: their windows are still there. A looper that
  // never runs is left out, nothing ever handles its messages.
  [[nodiscard]] LIBNGUI_EXPORT static std::vector<State> states();
  // Grows with every message pushed and every one dispatched: unchanged
  // over a look at all states(), nothing happened in between.
  [[nodiscard]] LIBNGUI_EXPORT static std::uint64_t activity();

  // A number no other port of the process has; it stays when the port
  // closes (Messenger::hash_value()).
  [[nodiscard]] std::uint64_t serial() const { return serial_; }

  void set_name(std::string name);
  // Whether a message waits in the queue.
  [[nodiscard]] bool has_queued() const;
  // Whether the next message is a mouse move that may be dropped, and so
  // newer than one just taken (PlatformEventMark::may_drop()).
  [[nodiscard]] bool next_may_drop() const;
  [[nodiscard]] std::expected<void, Error> push(
      std::unique_ptr<Message> message);
  [[nodiscard]] std::unique_ptr<Message> pop();
  // The next message, or nullptr at once if there is none.
  [[nodiscard]] std::unique_ptr<Message> try_pop();
  // Called after each push(), outside the lock, e.g. to wake a platform
  // event loop that waits for its own events (Application). Invariant:
  // returns only when no call of the previous waker is running any more, so
  // that what it refers to may go away afterwards.
  void set_waker(std::function<void()> waker);
  void close();
  [[nodiscard]] bool is_open() const;

  void set_thread(std::thread::id thread);
  [[nodiscard]] std::thread::id thread() const;
  // Whether the looper was handed to a thread (Looper::run(), or its
  // caller's, the application's); before that it answers no message and
  // cannot end on one, its owner destroys it.
  void set_started(bool started);
  [[nodiscard]] bool has_started() const;

  void finish();
  [[nodiscard]] bool wait_finished(std::chrono::microseconds timeout);

 private:
  // Ends the dispatching of the last message popped; the caller holds
  // lock_.
  void dispatched();

  static inline std::atomic<std::uint64_t> activity_count{0};
  static inline std::atomic<std::uint64_t> next_serial{1};

  const std::uint64_t serial_ = next_serial++;

  mutable std::mutex lock_;
  std::condition_variable available_;
  std::condition_variable finished_;
  std::deque<std::unique_ptr<Message>> queue_;
  std::thread::id thread_;
  std::string name_;
  bool dispatching_ = false;
  std::uint32_t handling_ = 0;
  std::function<void()> waker_;
  std::condition_variable wakers_done_;
  int wakers_running_ = 0;
  bool closed_ = false;
  bool done_ = false;
  bool started_ = false;
};

// The threads of the loopers that run on threads of their own
// (Looper::run()). Invariant: each is counted from before it starts until it
// has ended, its thread_local objects destroyed. Application::run() quits them
// and waits for them at its end: a thread that went on past main() would run
// its thread_local destructors while the process ends (static
// destruction, look plugins unloaded).
class LooperThreads {
 public:
  // The thread of the looper \a looper (a messenger to the looper
  // itself), with the port serial \a serial and \a name, is about to
  // start; counted before it does, so that a wait cannot miss it.
  static void starting(std::uint64_t serial, Messenger looper,
                       std::string name);
  // The thread of \a serial could not be started.
  static void not_started(std::uint64_t serial);
  // The first thing on the new thread of \a serial: the thread counts
  // until its thread_local objects are destroyed. Made first, the object
  // that ends the count is destroyed last (how far "last" reaches across
  // modules: ADR-004).
  static void entered(std::uint64_t serial);
  // Quits all of them without asking (quit_now), those that start
  // meanwhile too, and waits until their threads have ended, at most
  // \a timeout, running the WaitingWork of the calling thread. The
  // names of those still running then; empty if all ended.
  [[nodiscard]] static std::vector<std::string> quit_all(
      std::chrono::microseconds timeout);
};

// Where a synchronous sender waits for its reply.
class ReplyWaiter {
 public:
  void deliver(Message reply);
  [[nodiscard]] LIBNGUI_EXPORT std::optional<Message> wait(
      std::chrono::microseconds timeout);

 private:
  std::mutex lock_;
  std::condition_variable arrived_;
  std::optional<Message> reply_;
};

// The obligation to reply, shared by nobody but the delivered message (a
// copy of a message does not carry it). If it ends unanswered, a waiting
// sender gets msg_no_reply.
class ReplyToken {
 public:
  LIBNGUI_EXPORT
  ReplyToken(std::weak_ptr<ReplyWaiter> waiter, Messenger reply_address);
  LIBNGUI_EXPORT
  ~ReplyToken();

  ReplyToken(const ReplyToken&) = delete;
  ReplyToken& operator=(const ReplyToken&) = delete;
  ReplyToken(ReplyToken&&) = delete;
  ReplyToken& operator=(ReplyToken&&) = delete;

  [[nodiscard]] bool is_waiting() const;
  [[nodiscard]] bool is_answered() const;
  // Marks the token answered; false if it was already.
  bool answer();

  std::weak_ptr<ReplyWaiter> waiter;
  Messenger reply_to;

 private:
  bool answered_ = false;
};

// What a message carries on its way: Message::delivery_.
struct MessageDelivery {
  std::int64_t handler_token = 0;  // 0: the preferred handler
  std::unique_ptr<ReplyToken> reply;
  bool is_reply = false;
  bool delivered = false;
  // sent because of the user's input (sound::details::is_message_of_user())
  bool of_user = false;
  // a reply: the message it answers (Message::previous())
  std::shared_ptr<const Message> previous;
};

// The work a thread goes on doing while it waits for another thread
// (ADR-002): set for its lifetime on the thread that makes it.
// Application::run() sets the platform's run_queued_work() on the main
// thread, since the thread it waits for may itself be waiting for work
// queued for the main thread (e.g. an Alert made in a window's
// quit_requested(), whose platform window the main thread creates). Every
// wait that goes through wait_serving_work() runs it every slice: the
// waits for a reply and for a looper's end, the waits at the end of
// Application::run(), and the waits for a Locker, e.g. Clipboard's or one
// an application shares between its threads.
//
// What this asks of the work: it runs nested inside whatever its thread
// was doing when it began to wait, with the locks that thread holds, so it
// must not assume that it runs at the top of the event loop.
class WaitingWork {
 public:
  static constexpr std::chrono::milliseconds slice{5};

  explicit WaitingWork(std::function<void()> work);
  ~WaitingWork();

  WaitingWork(const WaitingWork&) = delete;
  WaitingWork& operator=(const WaitingWork&) = delete;
  WaitingWork(WaitingWork&&) = delete;
  WaitingWork& operator=(WaitingWork&&) = delete;

  // The work of the calling thread, nullptr if it has none.
  [[nodiscard]] static const std::function<void()>* current();

 private:
  std::function<void()> work_;
  const std::function<void()>* previous_;
};

// A wait of \a timeout from now on \a condition, under \a lock, until
// \a predicate holds, against a steady deadline, so that changes of the
// system time neither shorten nor lengthen it; beyond the clock's range it
// is infinite, and a negative one counts as 0. With WaitingWork on this
// thread, the wait runs it every slice, outside \a lock (the work may need
// what the lock guards, e.g. send to the looper whose lock it is). A
// timeout of 0 is no wait: it asks \a predicate once and runs no work, so
// that Locker::try_lock(), which std::scoped_lock calls with other locks
// held, stays free of side effects. False if the time ran out.
template <typename Lock, typename Predicate>
bool wait_serving_work(std::condition_variable& condition, Lock& lock,
                       std::chrono::microseconds timeout, Predicate predicate) {
  const std::chrono::microseconds wait =
      std::max(timeout, std::chrono::microseconds::zero());
  if (wait == std::chrono::microseconds::zero()) {
    return predicate();
  }
  const auto now = std::chrono::steady_clock::now();
  const auto longest = std::chrono::duration_cast<std::chrono::microseconds>(
      std::chrono::steady_clock::time_point::max() - now);
  const std::function<void()>* work = WaitingWork::current();
  if (work == nullptr) {
    if (wait >= longest) {
      condition.wait(lock, predicate);
      return true;
    }
    return condition.wait_until(lock, now + wait, predicate);
  }

  const bool infinite = wait >= longest;
  const auto deadline =
      infinite ? std::chrono::steady_clock::time_point::max() : now + wait;
  while (!predicate()) {
    lock.unlock();
    (*work)();
    lock.lock();
    const auto slice = std::chrono::steady_clock::now() + WaitingWork::slice;
    if (!infinite && deadline <= slice) {
      return condition.wait_until(lock, deadline, predicate);
    }
    (void)condition.wait_until(lock, slice, predicate);
  }
  return true;
}

// Runs \a work on the thread of \a looper, with the looper, and waits for
// it. \a timeout bounds only the time until the work starts:
// work that has started is waited for until it ends, without a limit.
// not_found if the looper is gone (or goes first), timed_out if it is busy
// for longer. timed_out does not say that the work did not run: work that
// started just as the time ran out has run to its end when the call
// returns, so a caller that simply tries again may run it twice. For the
// test kit, whose queries read views on their window's thread.
[[nodiscard]] LIBNGUI_EXPORT std::expected<void, Error> run_on_looper(
    const Messenger& looper, std::function<void(Looper&)> work,
    std::chrono::microseconds timeout);

// Runs the work of a msg_run_on_looper message and replies; false for other
// messages. Looper calls it before dispatching.
[[nodiscard]] bool run_requested_work(Looper& looper, Message& message);

// The looper whose loop runs on the calling thread, nullptr if none; also
// while its filters run, before its dispatch_message().
[[nodiscard]] Looper* looper_of_this_thread();

}  // namespace ngui::details
