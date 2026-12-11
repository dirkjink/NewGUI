/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The shared parts of a looper (module G3): its message queue, which
// messengers reach through a weak reference and which outlives the looper
// object until the last messenger lets go, and what a delivered message
// carries: its target handler and whom to reply to.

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

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>

namespace ngui {

class BLooper;

// Quits a looper without asking QuitRequested() (Haiku's _QUIT_); the
// application sends it to the windows left when it ends.
inline constexpr std::uint32_t kQuitNow = FourCharCode("_QIT");

// Runs a function on the looper's thread (its "work" pointer, a
// std::function<void()>) and replies; for RunOnLooper().
inline constexpr std::uint32_t kRunOnLooper = FourCharCode("_RUN");

// The queue of a looper. Push() from any thread, Pop() only on the looper
// thread. Closed when the loop ends: further messages are refused, queued
// ones are destroyed, which answers waiting senders with kNoReply.
class LooperPort {
 public:
  // What a looper is doing, for the test kit's wait_for_idle().
  struct State {
    std::string name;
    std::size_t queued = 0;
    bool dispatching = false;
    std::uint32_t handling = 0;          // the what in hand while dispatching
    std::vector<std::uint32_t> waiting;  // the what of each queued message
  };

  // A new port, known to States() while it lives.
  static std::shared_ptr<LooperPort> Create();
  // The open ports, of loopers running or about to.
  NGUI_EXPORT static std::vector<State> States();
  // Grows with every message pushed and every one dispatched: unchanged
  // over a look at all States(), nothing happened in between.
  NGUI_EXPORT static std::uint64_t Activity();

  // A number no other port of the process has; it stays when the port
  // closes (BMessenger::HashValue()).
  std::uint64_t Serial() const { return fSerial; }

  void SetName(std::string name);
  // Whether a message waits in the queue.
  bool HasQueued() const;
  std::expected<void, Error> Push(std::unique_ptr<BMessage> message);
  std::unique_ptr<BMessage> Pop();
  // The next message, or nullptr at once if there is none.
  std::unique_ptr<BMessage> TryPop();
  // Called after each Push(), outside the lock, e.g. to wake a platform
  // event loop that waits for its own events (BApplication). Returns only
  // when no call of the previous waker is running any more, so that what
  // it refers to may go away afterwards.
  void SetWaker(std::function<void()> waker);
  void Close();
  bool IsOpen() const;

  void SetThread(std::thread::id thread);
  std::thread::id Thread() const;
  // Whether the looper was handed to a thread (BLooper::Run(), or its
  // caller's, the application's); before that it answers no message and
  // cannot end on one, its owner destroys it.
  void SetStarted(bool started);
  bool HasStarted() const;

  void Finish();
  bool WaitFinished(std::chrono::microseconds timeout);

 private:
  // Ends the dispatching of the last message popped; under fLock.
  void _Dispatched();

  static inline std::atomic<std::uint64_t> sActivity{0};
  static inline std::atomic<std::uint64_t> sNextSerial{1};

  const std::uint64_t fSerial = sNextSerial++;

  mutable std::mutex fLock;
  std::condition_variable fAvailable;
  std::condition_variable fFinished;
  std::deque<std::unique_ptr<BMessage>> fQueue;
  std::thread::id fThread;
  std::string fName;
  bool fDispatching = false;
  std::uint32_t fHandling = 0;
  std::function<void()> fWaker;
  std::condition_variable fWakersDone;
  int fWakersRunning = 0;
  bool fClosed = false;
  bool fDone = false;
  bool fStarted = false;
};

// The threads of the loopers that run on threads of their own
// (BLooper::Run()), each counted from before it starts until it has ended,
// its thread_local objects destroyed. BApplication::Run() quits them and
// waits for them at its end: a thread that went on past main() would run
// its thread_local destructors while the process ends (static
// destruction, look plugins unloaded).
class LooperThreads {
 public:
  // The thread of the looper \a looper (a messenger to the looper
  // itself), with the port serial \a serial and \a name, is about to
  // start; counted before it does, so that a wait cannot miss it.
  static void Starting(std::uint64_t serial, BMessenger looper,
                       std::string name);
  // The thread of \a serial could not be started.
  static void NotStarted(std::uint64_t serial);
  // The first thing on the new thread of \a serial: the thread counts
  // until its thread_local objects are destroyed. Made first, the object
  // that ends the count is destroyed last.
  static void Entered(std::uint64_t serial);
  // Quits all of them without asking (kQuitNow), those that start
  // meanwhile too, and waits until their threads have ended, at most
  // \a timeout, running the WaitingWork of the calling thread. The
  // names of those still running then; empty if all ended.
  static std::vector<std::string> QuitAll(std::chrono::microseconds timeout);
};

// Where a synchronous sender waits for its reply.
class ReplyWaiter {
 public:
  void Deliver(BMessage reply);
  std::optional<BMessage> Wait(std::chrono::microseconds timeout);

 private:
  std::mutex fLock;
  std::condition_variable fArrived;
  std::optional<BMessage> fReply;
};

// The obligation to reply, shared by nobody but the delivered message (a
// copy of a message does not carry it). If it ends unanswered, a waiting
// sender gets kNoReply.
class ReplyToken {
 public:
  ReplyToken(std::weak_ptr<ReplyWaiter> waiter, BMessenger replyTo);
  ~ReplyToken();

  ReplyToken(const ReplyToken&) = delete;
  ReplyToken& operator=(const ReplyToken&) = delete;

  bool IsWaiting() const;
  // Marks the token answered; false if it was already.
  bool Answer();

  std::weak_ptr<ReplyWaiter> waiter;
  BMessenger replyTo;

 private:
  bool fAnswered = false;
};

// What a message carries on its way: BMessage::fDelivery.
struct MessageDelivery {
  std::int32_t handlerToken = 0;  // 0: the preferred handler
  std::unique_ptr<ReplyToken> reply;
  bool isReply = false;
  bool delivered = false;
  // a reply: the message it answers (BMessage::Previous())
  std::shared_ptr<const BMessage> previous;
};

// The work a thread goes on doing while it waits for another thread: set
// for its lifetime on the thread that makes it. BApplication::Run() sets
// the platform's run_queued_work() on the main thread, since the window it
// waits for may itself be waiting for work queued for the main thread
// (e.g. a BAlert made in the window's QuitRequested(), whose platform
// window the main thread creates). The waits for a reply and for a
// looper's end run it every kSlice (WaitServingWork()), and so do the
// waits for a BLocker, e.g. BClipboard's or one an application shares
// between its threads.
class WaitingWork {
 public:
  static constexpr std::chrono::milliseconds kSlice{5};

  explicit WaitingWork(std::function<void()> work);
  ~WaitingWork();

  WaitingWork(const WaitingWork&) = delete;
  WaitingWork& operator=(const WaitingWork&) = delete;

  // The work of the calling thread, nullptr if it has none.
  static const std::function<void()>* Current();

 private:
  std::function<void()> fWork;
  const std::function<void()>* fPrevious;
};

// A wait of \a timeout from now on \a condition, under \a lock, until
// \a predicate holds; beyond the clock's range it is infinite. With
// WaitingWork on this thread, the wait runs it every kSlice, outside
// \a lock (the work may need what the lock guards, e.g. send to the
// looper whose lock it is). False if the time ran out.
template <typename Lock, typename Predicate>
bool WaitServingWork(std::condition_variable& condition, Lock& lock,
                     std::chrono::microseconds timeout, Predicate predicate) {
  const auto now = std::chrono::steady_clock::now();
  const auto longest = std::chrono::duration_cast<std::chrono::microseconds>(
      std::chrono::steady_clock::time_point::max() - now);
  const std::chrono::microseconds wait =
      std::max(timeout, std::chrono::microseconds::zero());
  const std::function<void()>* work = WaitingWork::Current();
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
    const auto slice = std::chrono::steady_clock::now() + WaitingWork::kSlice;
    if (!infinite && deadline <= slice) {
      return condition.wait_until(lock, deadline, predicate);
    }
    (void)condition.wait_until(lock, slice, predicate);
  }
  return true;
}

// Runs \a work on the thread of \a looper, with the looper, locked, and
// waits for it, at most
// \a timeout; NotFound if the looper is gone (or goes first), TimedOut if
// it is busy for longer. For the test kit, whose queries read views on
// their window's thread.
NGUI_EXPORT
std::expected<void, Error> RunOnLooper(const BMessenger& looper,
                                       std::function<void(BLooper&)> work,
                                       std::chrono::microseconds timeout);

// Runs the work of a kRunOnLooper message and replies; false for other
// messages. BLooper calls it before dispatching.
bool RunRequestedWork(BLooper& looper, BMessage& message);

// The looper whose loop runs on the calling thread, nullptr if none; also
// while its filters run, before its DispatchMessage().
BLooper* LooperOfThisThread();

}  // namespace ngui
