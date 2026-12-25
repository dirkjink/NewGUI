// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/platform/sdl3/private/main_thread_queue.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <cstdlib>
#include <exception>
#include <functional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

using ngui::platform::details::MainThreadQueue;

TEST(MainThreadQueueTest, OneWakeEventIsPendingAtATime) {
  // What is tested: MainThreadQueue::queue() and wake() before and after
  // wake_event_taken().
  // Success criteria: Three calls push one wake event; after the main thread
  // took it, the next call pushes a second one.
  // Why it matters: The main thread sleeps until an event comes. Too many
  // events fill SDL's queue, and one too few leaves the work of a window
  // waiting for ever.
  //
  // Given
  int pushed = 0;
  MainThreadQueue queue([&pushed] { pushed++; });

  // When
  queue.queue([] {});
  queue.queue([] {});
  queue.wake();
  const int first = pushed;
  queue.wake_event_taken();
  queue.wake();

  // Then
  EXPECT_EQ(first, 1);
  EXPECT_EQ(pushed, 2);
}

TEST(MainThreadQueueTest, WorkRunsInOrderAlsoFromWithinWork) {
  // What is tested: MainThreadQueue::run_work() with three tasks, of which the
  // first queues a fourth and runs the work itself, as a task does that waits
  // for a window.
  // Success criteria: The nested call runs the second, third and fourth task
  // in their order, the outer one finds nothing left, and no task runs twice.
  // Why it matters: Work of a window must reach SDL in the order in which the
  // window asked for it, also while the main thread waits inside a task.
  //
  // Given
  MainThreadQueue queue([] {});
  std::vector<std::string> ran;
  queue.queue([&] {
    ran.emplace_back("first");
    queue.queue([&ran] { ran.emplace_back("fourth"); });
    queue.run_work();
    ran.emplace_back("first ends");
  });
  queue.queue([&ran] { ran.emplace_back("second"); });
  queue.queue([&ran] { ran.emplace_back("third"); });

  // When
  queue.run_work();

  // Then
  EXPECT_EQ(ran, (std::vector<std::string>{"first", "second", "third", "fourth",
                                           "first ends"}));
}

TEST(MainThreadQueueTest, OnMainGivesTheResultToTheCaller) {
  // What is tested: MainThreadQueue::on_main() from the main thread and from
  // another thread.
  // Success criteria: On the main thread the task runs at once, without a wake
  // event. The other thread gets the value that the main thread computed.
  // Why it matters: A window's thread asks the platform for screens or the
  // clipboard this way and waits for the answer.
  //
  // Given
  std::atomic<int> pushed = 0;
  MainThreadQueue queue([&pushed] { pushed++; });
  const std::thread::id main_thread = std::this_thread::get_id();

  // When
  const int direct = queue.on_main([] { return 1; });
  const int pushed_directly = pushed;
  bool on_main_thread = false;
  int answer = 0;
  std::atomic<bool> done = false;
  std::thread caller([&] {
    answer = queue.on_main([&] {
      on_main_thread = std::this_thread::get_id() == main_thread;
      return 42;
    });
    done = true;
  });
  while (!done) {
    queue.wake_event_taken();
    queue.run_work();
    std::this_thread::yield();
  }
  caller.join();

  // Then
  EXPECT_EQ(direct, 1);
  EXPECT_EQ(pushed_directly, 0);
  EXPECT_TRUE(on_main_thread);
  EXPECT_EQ(answer, 42);
}

// The thread that made the queue, for the terminate handler below.
std::atomic<std::thread::id>& queue_thread() {
  static std::atomic<std::thread::id> value;
  return value;
}

// Ends the death test's child: 0 if a std::runtime_error ends the program on
// the thread of the queue.
[[noreturn]] void check_the_end() {
  int result = 1;
  try {
    if (const std::exception_ptr thrown = std::current_exception()) {
      std::rethrow_exception(thrown);
    }
  } catch (const std::runtime_error&) {
    result = std::this_thread::get_id() == queue_thread().load() ? 0 : 2;
  } catch (...) {
    result = 3;
  }
  std::_Exit(result);
}

// Has the main thread of a queue run a task that throws, for another thread.
void throw_on_the_main_thread() {
  std::thread main_thread([] {
    std::set_terminate(check_the_end);
    queue_thread() = std::this_thread::get_id();
    MainThreadQueue queue([] {});
    const std::thread caller([&queue] {
      // under a condition: MSVC finds the code behind a task that always
      // throws unreachable (C4702)
      queue.on_main([&queue] {
        if (queue.on_main_thread()) {
          throw std::runtime_error("no");
        }
      });
    });
    while (true) {
      queue.run_work();
      std::this_thread::yield();
    }
  });
  main_thread.join();
}

TEST(MainThreadQueueTest, AnExceptionEndsTheProgramWhereItWasThrown) {
  // What is tested: MainThreadQueue::on_main() from another thread with a
  // task that throws, in a death test's child with a terminate handler.
  // Success criteria: The handler runs on the main thread, where the task
  // threw, with its std::runtime_error as the current exception.
  // Why it matters: The exception was caught and thrown again on the waiting
  // thread, so a backtrace showed the wait and not what went wrong.
  //
  // Given
  GTEST_FLAG_SET(death_test_style, "threadsafe");

  // When / Then
  EXPECT_EXIT(throw_on_the_main_thread(), ::testing::ExitedWithCode(0), "");
}

}  // namespace
