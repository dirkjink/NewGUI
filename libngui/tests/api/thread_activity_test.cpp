// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// What a program can ask when an exception ends it (current_activity()), and
// that its own terminate handler gets to ask on the library's threads.

#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/thread_activity.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <expected>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace {

using namespace ngui;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_work = 0x776f726b;  // 'work'

// Calls a function with every message msg_work.
class WorkingLooper : public Looper {
 public:
  WorkingLooper(std::string_view name, std::function<void(Looper&)> work)
      : Looper(name), work_(std::move(work)) {}

  void message_received(Message* message) override {
    if (message->what == msg_work) {
      work_(*this);
      return;
    }
    Looper::message_received(message);
  }

 private:
  std::function<void(Looper&)> work_;
};

// An activity with a copy of the name, which outlives the looper.
struct Seen {
  bool in_looper = false;
  std::string looper{};
  std::optional<std::uint32_t> message = std::nullopt;

  bool operator==(const Seen&) const = default;
};

Seen seen_now() {
  const std::optional<ThreadActivity> activity = current_activity();
  if (!activity.has_value()) {
    return {};
  }
  return {.in_looper = true,
          .looper = std::string(activity->looper),
          .message = activity->message};
}

TEST(ThreadActivityTest, ALoopersThreadTellsItsNameAndMessage) {
  // What is tested: current_activity() while a looper "Import" handles a
  // message, after the handler took that message, and on the test's thread.
  // Success criteria: "Import" with the message's what, then "Import" without
  // a message; nothing on the thread without a looper.
  // Why it matters: A program that reports a fatal error has no other way to
  // learn which window it was and what it was doing.
  //
  // Given
  std::promise<std::pair<Seen, Seen>> result;
  const Messenger looper = *Looper::run(
      std::make_unique<WorkingLooper>("Import", [&result](Looper& self) {
        Seen handling = seen_now();
        const std::unique_ptr<Message> taken = self.detach_current_message();
        result.set_value({std::move(handling), seen_now()});
      }));

  // When
  ASSERT_TRUE(looper.send_message(msg_work).has_value());
  const auto [handling, after_taking] = result.get_future().get();
  const Seen outside = seen_now();
  ASSERT_TRUE(looper.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(looper.wait_for_looper_quit(10s).has_value());

  // Then
  EXPECT_EQ(handling, (Seen{true, "Import", msg_work}));
  EXPECT_EQ(after_taking, (Seen{true, "Import", std::nullopt}));
  EXPECT_FALSE(outside.in_looper);
}

// Whether a std::runtime_error is what ends the program.
bool ends_by_runtime_error() {
  try {
    if (const std::exception_ptr thrown = std::current_exception()) {
      std::rethrow_exception(thrown);
    }
  } catch (const std::runtime_error&) {
    return true;
  } catch (...) {
    return false;
  }
  return false;
}

// Throws; not always as far as a compiler sees (MSVC's C4702).
void fail(const std::string& why) {
  if (!why.empty()) {
    throw std::runtime_error(why);
  }
}

// A looper started by another looper fails while it handles a message.
void fail_in_a_looper() {
  std::set_terminate([] {
    const std::optional<ThreadActivity> activity = current_activity();
    std::_Exit(ends_by_runtime_error() && activity.has_value() &&
                       activity->looper == "Import" &&
                       activity->message == msg_work
                   ? 0
                   : 1);
  });
  const Messenger outer = *Looper::run(
      std::make_unique<WorkingLooper>("Outer", [](Looper& /*self*/) {
        const Messenger inner = *Looper::run(std::make_unique<WorkingLooper>(
            "Import", [](Looper& /*self*/) { fail("line 12"); }));
        (void)inner.send_message(msg_work);
      }));
  (void)outer.send_message(msg_work);
  std::this_thread::sleep_for(20s);  // the child ends long before
  std::_Exit(2);
}

// An action of the system's clock fails.
void fail_in_a_timer() {
  std::set_terminate([] {
    std::_Exit(ends_by_runtime_error() && !current_activity().has_value() ? 0
                                                                          : 1);
  });
  Clock& clock = SystemClock::instance();
  (void)clock.schedule(clock.now(), [] { fail("line 12"); });
  std::this_thread::sleep_for(20s);  // the child ends long before
  std::_Exit(2);
}

TEST(ThreadActivityTest, TheProgramsTerminateHandlerHearsOfEveryThread) {
  // What is tested: std::set_terminate() of a program, in a death test's
  // child, as a hook throws on the thread of a looper that another looper
  // started, and as an action throws on the clock's thread.
  // Success criteria: The program's handler runs both times with the
  // std::runtime_error as the current exception. On the looper's thread
  // current_activity() still names "Import" and the message; on the clock's
  // there is none.
  // Why it matters: The library promises not to stand between a program and
  // its report of a fatal error (ADR-161). With Microsoft's library a handler
  // holds only for the thread that set it, unless the library passes it on.
  //
  // Given
  GTEST_FLAG_SET(death_test_style, "threadsafe");

  // When / Then
  EXPECT_EXIT(fail_in_a_looper(), ::testing::ExitedWithCode(0), "");
  EXPECT_EXIT(fail_in_a_timer(), ::testing::ExitedWithCode(0), "");
}

}  // namespace
