/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The work other threads hand to the main thread, where SDL runs. Without
// SDL here, so that a test needs no platform: the owner says how to wake the
// main thread.

#include <atomic>
#include <cstddef>
#include <deque>
#include <exception>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <thread>
#include <type_traits>
#include <utility>

namespace ngui::platform::details {

class MainThreadQueue {
 public:
  // Made on the main thread. \a push_wake_event makes the main thread's wait
  // for events return; called from any thread.
  explicit MainThreadQueue(std::function<void()> push_wake_event)
      : push_wake_event_(std::move(push_wake_event)) {}

  [[nodiscard]] bool on_main_thread() const {
    return std::this_thread::get_id() == main_thread_;
  }

  // Wakes the main thread; from any thread.
  void wake() {
    // One pending wake event is enough.
    if (wake_pending_.exchange(true)) {
      return;
    }
    push_wake_event_();
  }

  // The main thread took the wake event: the next wake() pushes one again.
  // Before it looks at the work (SdlPlatform::process_events()).
  void wake_event_taken() { wake_pending_ = false; }

  // From any thread.
  void queue(std::function<void()> task) {
    {
      const std::scoped_lock guard(lock_);
      work_.push_back(std::move(task));
    }
    wake();
  }

  // Runs the work queued so far, one task at a time, on the main thread: a
  // task that waits for a window runs the tasks after it meanwhile
  // (run_queued_work()), in their order.
  void run_work() {
    std::size_t count = 0;
    {
      const std::scoped_lock guard(lock_);
      count = work_.size();
    }
    for (; count > 0; count--) {
      std::function<void()> task;
      {
        const std::scoped_lock guard(lock_);
        if (work_.empty()) {
          return;
        }
        task = std::move(work_.front());
        work_.pop_front();
      }
      task();
    }
  }

  // Runs \a task on the main thread and returns its result; from the
  // main thread directly. An exception of \a task reaches the caller.
  // A queued task is never dropped unrun, so the caller sees no
  // std::future_error: the queue lives in the platform's state, which the
  // caller holds, and ~SdlPlatform runs what is queued before it shuts SDL
  // down. A call that came after that would wait for ever, since no main thread
  // takes the queue any more. NewGUI's own callers hold the platform for
  // the length of their call (ADR-003), and the windows are gone by then.
  //
  // Workaround (GCC 13, -Wfree-nonheap-object): a promise, not
  // std::packaged_task: the packaged task moves the result out of a
  // temporary and destroys that, and GCC 13 at -O3 misreads the
  // destruction of a moved-from std::vector in it as operator delete on an
  // object not on the heap (-Wfree-nonheap-object, for
  // read_shown_frame()'s ShownFrame). It can go once every GCC of the
  // matrix builds std::packaged_task here with warnings as errors; GCC
  // 14.2.0 still warned on 2026-12-22.
  template <typename Task>
  auto on_main(Task task) -> decltype(task()) {
    using Result = decltype(task());
    if (on_main_thread()) {
      return task();
    }
    struct Call {
      Task task;
      std::promise<Result> promise;
    };
    auto call = std::make_shared<Call>(std::move(task), std::promise<Result>{});
    auto result = call->promise.get_future();
    queue([call] {
      try {
        if constexpr (std::is_void_v<Result>) {
          call->task();
          call->promise.set_value();
        } else {
          call->promise.set_value(call->task());
        }
      } catch (...) {
        call->promise.set_exception(std::current_exception());
      }
    });
    return result.get();
  }

 private:
  const std::thread::id main_thread_ = std::this_thread::get_id();
  const std::function<void()> push_wake_event_;
  std::atomic<bool> wake_pending_ = false;
  // Invariant: guards work_. A leaf: nothing is locked while it is held.
  std::mutex lock_;
  std::deque<std::function<void()>> work_;
};

}  // namespace ngui::platform::details
