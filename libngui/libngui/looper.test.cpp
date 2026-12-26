// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/looper.hpp>

#include "support/address_space_limit.hpp"
#include "support/recording_looper.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/handler.hpp>
#include <libngui/locker.hpp>
#include <libngui/message.hpp>
#include <libngui/message_filter.hpp>
#include <libngui/messenger.hpp>
#include <libngui/private/application_private.hpp>
#include <libngui/private/looper_port.hpp>
#include <libngui/private/platform_event.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t marker = four_char_code("MARK");

// Quits the looper behind \a messenger and waits until it is destroyed.
void quit_and_wait(const Messenger& messenger) {
  ASSERT_TRUE(messenger.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(messenger.wait_for_looper_quit(5s).has_value());
}

TEST(LooperTest, MessagesRunInOrderOnTheLoopersThread) {
  // What is tested: 100 messages sent from the test thread to a running
  // looper, then msg_quit_requested.
  // Success criteria: They arrive in order, all on one thread that is not
  // the sender's; after the quit the looper object is destroyed on that
  // same thread, the messenger is invalid and sending fails with not_found.
  // Why it matters: A looper is a thread with a queue; it owns
  // itself and dies on its own thread, so nobody else can hold a dangling
  // pointer to it (CONVENTION.md, section N2.3; ADR-019).
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  const Messenger looper =
      *Looper::run(std::make_unique<RecordingLooper>(record));

  // When
  for (std::uint32_t i = 0; i < 100; i++) {
    ASSERT_TRUE(looper.send_message(i).has_value());
  }
  ASSERT_TRUE(record->wait_for(100));
  quit_and_wait(looper);

  // Then
  const std::vector<std::string> received = record->all_received();
  for (std::uint32_t i = 0; i < 100; i++) {
    EXPECT_EQ(received[i], "looper:" + std::to_string(i));
  }
  EXPECT_NE(record->threads.front(), std::this_thread::get_id());
  for (const std::thread::id thread : record->threads) {
    EXPECT_EQ(thread, record->threads.front());
  }
  EXPECT_TRUE(record->destroyed);
  EXPECT_EQ(record->destroyed_on, record->threads.front());
  EXPECT_FALSE(looper.is_valid());
  EXPECT_EQ(looper.send_message(1).error().code, ErrorCode::not_found);
}

TEST(LooperTest, HandlersReceiveTheirMessagesAndPassOnTheRest) {
  // What is tested: A looper with two handlers: messengers to each, to the
  // preferred handler, a handler that passes a message on, post_message()
  // from within, and a message to a handler removed meanwhile.
  // Success criteria: Each message reaches its target; the preferred
  // handler gets what is sent to the looper's messenger; a passed-on
  // message reaches the looper as next handler; the message to the
  // removed handler is dropped; the handler list counts the looper.
  // Why it matters: The chain of handlers is how views and windows share
  // one thread: a view handles what it knows and passes on the
  // rest.
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<RecordingLooper>(record);
  RecordingLooper* looper = owned.get();
  RecordingHandler first("first", record);
  RecordingHandler second("second", record);
  second.pass_on = true;
  looper->add_handler(&first);
  looper->add_handler(&second);
  looper->set_preferred_handler(&first);
  EXPECT_EQ(looper->count_handlers(), 3);
  EXPECT_EQ(looper->index_of(&second), 2);
  EXPECT_EQ(looper->handler_at(0), looper);
  EXPECT_EQ(second.next_handler(), looper);
  const Messenger to_first(&first);
  const Messenger to_second(&second);
  const Messenger to_preferred(nullptr, looper);
  first.action = [&](Message& message) {
    if (message.what == 1) {
      (void)looper->post_message(Message(2), &second);
    }
    if (message.what == 3) {
      (void)looper->remove_handler(&second);
    }
  };

  // When
  const Messenger to_looper = *Looper::run(std::move(owned));
  ASSERT_TRUE(to_preferred.send_message(1).has_value());
  ASSERT_TRUE(record->wait_for(3));
  ASSERT_TRUE(to_looper.send_message(5).has_value());
  ASSERT_TRUE(record->wait_for(4));
  ASSERT_TRUE(to_first.send_message(3).has_value());
  ASSERT_TRUE(to_second.send_message(4).has_value());
  ASSERT_TRUE(to_first.send_message(6).has_value());
  ASSERT_TRUE(record->wait_for(6));
  quit_and_wait(to_looper);

  // Then
  EXPECT_EQ(record->all_received(),
            (std::vector<std::string>{"first:1", "second:2", "looper:2",
                                      "looper:5", "first:3", "first:6"}));
}

TEST(LooperTest, QuitRequestedMayRefuse) {
  // What is tested: msg_quit_requested sent synchronously to a looper whose
  // quit_requested() says no the first time and yes the second.
  // Success criteria: The first reply is msg_reply with "result" false and
  // the looper keeps running; the second reply says true and the looper
  // ends.
  // Why it matters: A window asks the user before it closes; the sender
  // (e.g. Application when quitting) learns the answer.
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<RecordingLooper>(record);
  int asked = 0;
  owned->on_quit_requested = [&asked] { return ++asked > 1; };
  const Messenger looper = *Looper::run(std::move(owned));
  Message first;
  Message second;

  // When
  ASSERT_TRUE(
      looper.send_message(Message(msg_quit_requested), &first).has_value());
  const bool still_running = looper.is_valid();
  ASSERT_TRUE(
      looper.send_message(Message(msg_quit_requested), &second).has_value());
  ASSERT_TRUE(looper.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(first.what, msg_reply);
  EXPECT_FALSE(first.get_bool("result", true));
  EXPECT_TRUE(first.is_reply());
  EXPECT_TRUE(still_running);
  EXPECT_TRUE(second.get_bool("result", false));
  EXPECT_FALSE(looper.is_valid());
}

TEST(LooperTest, QuitRequestedMayTakeTheMessage) {
  // What is tested: msg_quit_requested sent synchronously to a looper whose
  // quit_requested() detaches the current message, destroys it and says
  // no the first time; then a marker.
  // Success criteria: The sender gets msg_no_reply, the answer of a message
  // that went unanswered; the looper keeps running and receives the marker.
  // Why it matters: detach_current_message() hands the message to its
  // caller, for instance to answer once the user was asked. The looper
  // went on to read the message it no longer had (a heap use after free);
  // who takes the message answers it.
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<RecordingLooper>(record);
  RecordingLooper* const running = owned.get();
  owned->on_quit_requested = [running, asked = 0]() mutable {
    if (++asked > 1) {
      return true;
    }
    const std::unique_ptr<Message> taken = running->detach_current_message();
    return false;
  };
  const Messenger looper = *Looper::run(std::move(owned));
  Message reply;

  // When
  ASSERT_TRUE(
      looper.send_message(Message(msg_quit_requested), &reply).has_value());
  ASSERT_TRUE(looper.send_message(marker).has_value());
  const bool arrived =
      record->wait_for_entry("looper:" + std::to_string(marker), 1);
  quit_and_wait(looper);

  // Then
  EXPECT_EQ(reply.what, msg_no_reply);
  EXPECT_TRUE(arrived);
}

TEST(LooperTest, ManyThreadsCanSendAtOnce) {
  // What is tested: Four threads send 1,000 messages each to one looper.
  // Success criteria: All 4,000 arrive, those of each sender in its order.
  // Why it matters: The queue is the only meeting point of threads; it
  // must stay consistent under load. A data race need not disturb the
  // count or the order: only a race detector shows one (ThreadSanitizer or
  // valgrind --tool=helgrind), which no preset runs.
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  const Messenger looper =
      *Looper::run(std::make_unique<RecordingLooper>(record));

  // When
  std::vector<std::thread> senders;
  senders.reserve(4);
  for (std::uint32_t sender = 0; sender < 4; sender++) {
    senders.emplace_back([&, sender] {
      for (std::uint32_t i = 0; i < 1000; i++) {
        (void)looper.send_message((sender * 10000) + i);
      }
    });
  }
  for (std::thread& thread : senders) {
    thread.join();
  }
  ASSERT_TRUE(record->wait_for(4000));
  quit_and_wait(looper);

  // Then
  std::vector<std::uint32_t> last(4, 0);
  std::vector<std::uint32_t> count(4, 0);
  for (const std::string& entry : record->all_received()) {
    if (entry == "looper:" + std::to_string(msg_quit_requested)) {
      continue;
    }
    const auto what = static_cast<std::uint32_t>(std::stoul(entry.substr(7)));
    const std::uint32_t sender = what / 10000;
    ASSERT_LT(sender, 4U);
    if (count[sender] > 0) {
      EXPECT_GT(what % 10000, last[sender]);
    }
    last[sender] = what % 10000;
    count[sender]++;
  }
  EXPECT_EQ(count, (std::vector<std::uint32_t>{1000, 1000, 1000, 1000}));
}

// Runs a RecordingLooper with the address space limited so that no thread
// stack fits; 0 if run() failed with out_of_memory, destroyed the looper on
// this thread and let a messenger made before see it gone.
int run_without_room_for_a_thread() {
  const auto record = std::make_shared<LooperRecord>();
  auto looper = std::make_unique<RecordingLooper>(record);
  const Messenger before(looper.get());
  if (!limit_address_space(static_cast<std::size_t>(1024 * 1024))) {
    return 2;
  }
  const std::expected<Messenger, Error> messenger =
      Looper::run(std::move(looper));
  if (messenger.has_value() ||
      messenger.error().code != ErrorCode::out_of_memory) {
    return 3;
  }
  if (!record->destroyed ||
      record->destroyed_on != std::this_thread::get_id()) {
    return 4;
  }
  if (!before.wait_for_looper_quit(1s).has_value()) {
    return 5;
  }
  return 0;
}

TEST(LooperTest, RunWithoutAThreadFailsAndDestroysTheLooper) {
  // What is tested: Looper::run() in a death test's child whose address
  // space leaves no room for the stack of a new thread.
  // Success criteria: run() returns out_of_memory instead of throwing; the
  // looper is destroyed on the calling thread; a messenger made before
  // run() finds it gone (wait_for_looper_quit() returns at once).
  // Why it matters: No exception crosses the API (CONVENTION.md, section N2.2),
  // but std::thread throws std::system_error when the system starts no
  // thread; a looper left marked as running would make
  // wait_for_looper_quit() wait for ever.
  //
  // Given
  if (!can_limit_address_space()) {
    GTEST_SKIP() << "the address space cannot be limited here";
  }
  GTEST_FLAG_SET(death_test_style, "threadsafe");

  // When / Then
  EXPECT_EXIT(std::_Exit(run_without_room_for_a_thread()),
              ::testing::ExitedWithCode(0), "");
}

TEST(LooperTest, QuittingAllLoopersMayWaitWithoutLimit) {
  // What is tested: LooperThreads::quit_all() (internal: the end of
  // Application::run()) with an infinite timeout, while a looper is busy
  // with a message for 300 ms.
  // Success criteria: It returns only once the looper's thread has
  // ended: no looper is left over, the looper is destroyed.
  // Why it matters: Its deadline was now + timeout, which overflows for
  // infinite_timeout (undefined behavior); in practice a
  // deadline in the past, so it gave up at once.
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  auto looper = std::make_unique<RecordingLooper>(record);
  looper->action = [](Message&) { std::this_thread::sleep_for(300ms); };
  const Messenger messenger = *Looper::run(std::move(looper));
  ASSERT_TRUE(messenger.send_message(marker).has_value());
  ASSERT_TRUE(record->wait_for_entry("looper:" + std::to_string(marker), 1));

  // When
  const std::vector<std::string> left =
      details::LooperThreads::quit_all(infinite_timeout);

  // Then
  EXPECT_TRUE(left.empty());
  EXPECT_FALSE(messenger.is_valid());
  const std::scoped_lock guard(record->lock);
  EXPECT_TRUE(record->destroyed);
}

TEST(LooperTest, TheQuitOfTheApplicationsEndPassesNoFilter) {
  // What is tested: A running looper with a common filter and a filter of
  // its own that both skip every message they see: a marker sent, then
  // details::quit_now (internal: what the end of Application::run() sends
  // to every looper that still runs).
  // Success criteria: The marker reaches no handler; the common filter saw
  // it (and, skipping it, ended its dispatch before the looper's own
  // filter), neither filter saw the quit, and the looper ends.
  // Why it matters: At its end the application quits the loopers without
  // asking them (ADR-004). A filter that swallows what it does not know,
  // as one that blocks a window's input does, kept the looper running: the
  // application waited ten seconds and returned with the thread alive.
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  const auto seen = std::make_shared<std::vector<std::uint32_t>>();
  const auto skip_all = [seen](Message* message, Handler**, MessageFilter*) {
    seen->push_back(message->what);
    return FilterResult::skip;
  };
  auto owned = std::make_unique<RecordingLooper>(record);
  (void)owned->add_common_filter(
      std::make_unique<MessageFilter>(std::nullopt, skip_all));
  (void)owned->add_filter(
      std::make_unique<MessageFilter>(std::nullopt, skip_all));
  const Messenger looper = *Looper::run(std::move(owned));

  // When
  ASSERT_TRUE(looper.send_message(marker).has_value());
  ASSERT_TRUE(looper.send_message(details::quit_now).has_value());
  const bool ended = looper.wait_for_looper_quit(5s).has_value();

  // Then
  EXPECT_TRUE(ended);
  EXPECT_EQ(*seen, std::vector<std::uint32_t>{marker});
  EXPECT_TRUE(record->all_received().empty());
}

// An application that quits on the marker, without asking its windows.
class QuittingApp : public Application {
 public:
  QuittingApp() : Application("application/x-vnd.ngui-looper-test") {}

  void ready_to_run() override { ready.set_value(); }

  void message_received(Message* message) override {
    if (message->what == marker) {
      quit();
      return;
    }
    Application::message_received(message);
  }

  std::promise<void> ready;
};

// A window whose message_received() does not return from the marker until
// the test lets it.
class BlockedWindow : public Window {
 public:
  BlockedWindow(std::promise<void> entered, std::shared_future<void> released)
      : Window(gfx::Rect{0, 0, 10, 10}, "blocked window"),
        entered_(std::move(entered)),
        released_(std::move(released)) {}

  void message_received(Message* message) override {
    if (message->what == marker) {
      entered_.set_value();
      released_.wait();
      return;
    }
    Window::message_received(message);
  }

 private:
  std::promise<void> entered_;
  std::shared_future<void> released_;
};

// Sets the patience of the end of Application::run() for a scope.
class ScopedEndingPatience {
 public:
  explicit ScopedEndingPatience(std::chrono::microseconds patience) {
    details::set_ending_patience(patience);
  }
  ~ScopedEndingPatience() {
    details::set_ending_patience(details::default_ending_patience);
  }
  ScopedEndingPatience(const ScopedEndingPatience&) = delete;
  ScopedEndingPatience& operator=(const ScopedEndingPatience&) = delete;
  ScopedEndingPatience(ScopedEndingPatience&&) = delete;
  ScopedEndingPatience& operator=(ScopedEndingPatience&&) = delete;
};

TEST(LooperTest, TheEndOfTheApplicationNamesAWindowThatDoesNotEnd) {
  // What is tested: The end of Application::run() (internal: with its
  // patience shortened from 10 s to 100 ms) while a window that ran is
  // blocked in message_received().
  // Success criteria: run() returns although the window's thread still
  // runs, and stderr names the window as a looper thread left; once the
  // test releases the hook, the window ends on the quit it was sent.
  // Why it matters: The wait for a window had no limit, so a window
  // blocked in a hook held the end of the process for ever without a
  // word, although ADR-004 bounds the wait for every looper thread and
  // names the ones left.
  //
  // Given
  const ScopedEndingPatience patience(100ms);
  std::promise<void> entered;
  const std::future<void> window_entered = entered.get_future();
  std::promise<void> release;
  auto owned = std::make_unique<BlockedWindow>(std::move(entered),
                                               release.get_future().share());
  QuittingApp app;
  const std::future<void> ready = app.ready.get_future();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(window.send_message(marker).has_value());
  ASSERT_EQ(window_entered.wait_for(5s), std::future_status::ready);
  std::promise<void> ended;
  const std::future<void> run_ended = ended.get_future();
  testing::internal::CaptureStderr();
  std::thread runner([&] {
    (void)app.run();
    ended.set_value();
  });
  ASSERT_EQ(ready.wait_for(5s), std::future_status::ready);

  // When
  ASSERT_TRUE(app_messenger().send_message(marker).has_value());
  const bool returned = run_ended.wait_for(5s) == std::future_status::ready;
  const bool window_still_runs = window.is_valid();
  release.set_value();
  runner.join();
  const std::string said = testing::internal::GetCapturedStderr();
  const bool window_ended = window.wait_for_looper_quit(5s).has_value();

  // Then
  EXPECT_TRUE(returned) << "run() waited for the blocked window";
  EXPECT_TRUE(window_still_runs);
  EXPECT_NE(said.find("looper threads still run"), std::string::npos) << said;
  EXPECT_NE(said.find("\"blocked window\""), std::string::npos) << said;
  EXPECT_TRUE(window_ended);
}

TEST(LooperTest, AnUnrunLooperManagesHandlersAndFilters) {
  // What is tested: On a looper that does not run (its methods are its
  // owner's then): run() of nullptr;
  // add_handler() of two handlers, the second passing on to the first;
  // set_preferred_handler() and preferred_handler(); remove_handler() of
  // the preferred one, of the looper itself, of nullptr and of a handler
  // that left; add_common_filter() of a filter (of nullptr in
  // AFilterOfNullptrIsAProgrammingError),
  // common_filter_list(), remove_common_filter() of one it does not have
  // and of its own; get_supported_suites() with and without a message;
  // post_message() to a handler of another looper.
  // Success criteria: run() refuses nullptr; removing the preferred handler
  // clears the preference and makes the handlers that passed on to it pass on
  // to the looper; the looper and nullptr are invalid_argument, a handler that
  // left not_found (ADR-138); filters come back as added and removed, without
  // owner afterwards; the suites are the looper's, then the handler's; a
  // handler of another looper is invalid_argument.
  // Why it matters: Haiku's BLooper keeps these rules; ported code adds
  // and removes handlers and filters while setting up its loopers.
  //
  // Given
  Looper looper("plain");
  Looper other("other");
  Handler first("first");
  Handler second("second");
  Handler elsewhere("elsewhere");
  other.add_handler(&elsewhere);
  Message suites;

  // When
  const auto no_looper = Looper::run(nullptr);
  looper.add_handler(&first);
  looper.add_handler(&second);
  second.set_next_handler(&first);
  looper.set_preferred_handler(&first);
  Handler* const preferred = looper.preferred_handler();
  const auto removed = looper.remove_handler(&first);
  Handler* const passes_on_to = second.next_handler();
  const auto removed_again = looper.remove_handler(&first);
  const auto removed_self = looper.remove_handler(&looper);
  const auto removed_null = looper.remove_handler(nullptr);
  MessageFilter* const filter =
      looper.add_common_filter(std::make_unique<MessageFilter>(marker));
  const std::size_t filters = looper.common_filter_list().size();
  MessageFilter stranger(marker);
  const std::unique_ptr<MessageFilter> not_ours =
      looper.remove_common_filter(&stranger);
  const std::unique_ptr<MessageFilter> ours =
      looper.remove_common_filter(filter);
  const auto without_message = looper.get_supported_suites(nullptr);
  const auto with_message = looper.get_supported_suites(&suites);
  const auto posted = looper.post_message(Message(marker), &elsewhere);
  (void)looper.remove_handler(&second);
  (void)other.remove_handler(&elsewhere);

  // Then
  EXPECT_EQ(no_looper.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(preferred, &first);
  EXPECT_TRUE(removed.has_value());
  EXPECT_EQ(looper.preferred_handler(), nullptr);
  EXPECT_EQ(passes_on_to, &looper);
  EXPECT_EQ(removed_again.error().code, ErrorCode::not_found);
  EXPECT_EQ(removed_self.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(removed_null.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(filters, 1U);
  EXPECT_EQ(not_ours, nullptr);
  ASSERT_NE(ours, nullptr);
  EXPECT_EQ(ours->looper(), nullptr);
  EXPECT_TRUE(looper.common_filter_list().empty());
  EXPECT_EQ(without_message.error().code, ErrorCode::invalid_argument);
  EXPECT_TRUE(with_message.has_value());
  EXPECT_EQ(suites.get_string("suites", ""), "suite/vnd.Be-looper");
  EXPECT_EQ(suites.find_string("suites", 1).value_or(""),
            "suite/vnd.Be-handler");
  EXPECT_EQ(posted.error().code, ErrorCode::invalid_argument);
}

TEST(LooperTest, AddHandlerMakesTheLooperTheNextHandler) {
  // What is tested: Two handlers in no looper, the first passing on to the
  // second; the second destroyed, then the first added to a looper that
  // runs afterwards; a marker sent to the first, which handles nothing.
  // Success criteria: After add_handler() the next handler of the first is
  // the looper, and the marker arrives there after the first.
  // Why it matters: Outside a looper nothing takes a destroyed handler out
  // of the chain. add_handler() kept such a link, and the looper passed
  // the unhandled message on to the destroyed handler (a heap use after
  // free); the documentation says that the looper becomes the next handler.
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<RecordingLooper>(record);
  RecordingLooper* const running = owned.get();
  RecordingHandler first("first", record);
  first.pass_on = true;
  auto second = std::make_unique<Handler>("second");
  first.set_next_handler(second.get());
  second.reset();

  // When
  running->add_handler(&first);
  const Handler* const next = first.next_handler();
  ASSERT_EQ(next, running);
  const Messenger to_first(&first);
  const Messenger looper = *Looper::run(std::move(owned));
  ASSERT_TRUE(to_first.send_message(marker).has_value());
  const bool arrived =
      record->wait_for_entry("looper:" + std::to_string(marker), 1);
  quit_and_wait(looper);

  // Then
  EXPECT_TRUE(arrived);
  EXPECT_EQ(record->all_received(),
            (std::vector<std::string>{"first:" + std::to_string(marker),
                                      "looper:" + std::to_string(marker)}));
}

TEST(LooperTest, ALooperWhoseNextHandlerLeavesIsTheEndOfTheChain) {
  // What is tested: A looper that does not run, with a handler that passes
  // on to nobody and is made the looper's next handler; the handler is
  // removed, then the looper gets a message that nothing handles.
  // Success criteria: After remove_handler() the looper has no next handler,
  // and the message returns from the looper's message_received().
  // Why it matters: remove_handler() makes the handlers that passed on to
  // the one that leaves pass on to the looper. The looper is a handler of
  // itself, so it became its own next handler: the first unhandled message
  // went round without end (a stack overflow, or a looper that never
  // returns from the message).
  //
  // Given
  Looper looper("plain");
  Handler handler("handler");
  looper.add_handler(&handler);
  handler.set_next_handler(nullptr);
  looper.set_next_handler(&handler);
  Message unhandled(marker);

  // When
  const auto removed = looper.remove_handler(&handler);
  Handler* const next = looper.next_handler();
  ASSERT_EQ(next, nullptr);
  looper.message_received(&unhandled);

  // Then
  EXPECT_TRUE(removed.has_value());
  EXPECT_EQ(looper.next_handler(), nullptr);
}

TEST(LooperTest, ANextHandlerThatClosesACircleIsAProgrammingError) {
  // What is tested: On a looper that does not run, with the handlers
  // "first" and "second" (second passes on to first, first to the looper):
  // set_next_handler() of the looper with "second", and of "first" with
  // itself.
  // Success criteria: With assertions each stops the program; without,
  // both are ignored: the looper keeps no next handler and "first" keeps
  // the looper (ADR-138).
  // Why it matters: A message that nothing handles goes along the next
  // handlers until one has none. A link back into the chain makes that a
  // walk without end; add_handler() lets every handler pass on to the
  // looper, so the looper's own link closes a circle with any of them.
  //
  // Given
  Looper looper("plain");
  Handler first("first");
  Handler second("second");
  looper.add_handler(&first);
  looper.add_handler(&second);
  second.set_next_handler(&first);

  // When / Then
#ifdef NDEBUG
  looper.set_next_handler(&second);
  first.set_next_handler(&first);
  EXPECT_EQ(looper.next_handler(), nullptr);
  EXPECT_EQ(first.next_handler(), &looper);
  EXPECT_EQ(second.next_handler(), &first);
#else
  EXPECT_DEATH(looper.set_next_handler(&second), "closes a circle");
  EXPECT_DEATH(first.set_next_handler(&first), "closes a circle");
#endif
}

TEST(LooperTest, AFilterOfNullptrIsAProgrammingError) {
  // What is tested: add_common_filter(nullptr).
  // Success criteria: With assertions it stops the program; without, it
  //   adds nothing and gives nullptr (ADR-138).
  // Why it matters: A missing filter is a programming error as a missing
  //   handler is for add_handler(); both are treated alike.
  //
  // Given
  Looper looper("plain");

  // When / Then
#ifdef NDEBUG
  EXPECT_EQ(looper.add_common_filter(nullptr), nullptr);
  EXPECT_TRUE(looper.common_filter_list().empty());
#else
  EXPECT_DEATH((void)looper.add_common_filter(nullptr),
               "add_common_filter\\(nullptr\\)");
#endif
}

TEST(LooperTest, FiltersThatLoseTheTargetAndBadSpecifiersDropTheMessage) {
  // What is tested: A running looper with three common filters: one that
  // sends 'AWAY' to a handler of another looper, one that sets the target
  // of 'NULL' to nullptr, one for every message without a hook; then a
  // message whose "specifiers" field holds a string, sent with a reply
  // awaited; then a marker.
  // Success criteria: 'AWAY' and 'NULL' reach no handler; the message
  // with the broken specifiers is answered with an error and not handled;
  // the marker arrives.
  // Why it matters: A filter may choose any target (Haiku's
  // _TopLevelFilter()); a target that is gone or belongs to another
  // thread must not be called on this one, and a scripting message that
  // cannot be resolved must still answer its waiting sender.
  //
  // Given
  constexpr std::uint32_t away = four_char_code("AWAY");
  constexpr std::uint32_t lost = four_char_code("NULL");
  const auto record = std::make_shared<LooperRecord>();
  Looper other("other");
  Handler elsewhere("elsewhere");
  other.add_handler(&elsewhere);
  auto owned = std::make_unique<RecordingLooper>(record);
  (void)owned->add_common_filter(std::make_unique<MessageFilter>(
      away, [&elsewhere](Message*, Handler** target, MessageFilter*) {
        *target = &elsewhere;
        return FilterResult::dispatch;
      }));
  (void)owned->add_common_filter(std::make_unique<MessageFilter>(
      lost, [](Message*, Handler** target, MessageFilter*) {
        *target = nullptr;
        return FilterResult::dispatch;
      }));
  (void)owned->add_common_filter(std::make_unique<MessageFilter>());
  const Messenger looper = *Looper::run(std::move(owned));
  Message broken(msg_get_property);
  (void)broken.add_string("specifiers", "not a specifier");
  Message reply;

  // When
  ASSERT_TRUE(looper.send_message(away).has_value());
  ASSERT_TRUE(looper.send_message(lost).has_value());
  ASSERT_TRUE(looper.send_message(broken, &reply, 5s).has_value());
  ASSERT_TRUE(looper.send_message(marker).has_value());
  ASSERT_TRUE(record->wait_for_entry("looper:" + std::to_string(marker), 1));
  quit_and_wait(looper);
  (void)other.remove_handler(&elsewhere);

  // Then
  EXPECT_EQ(record->all_received(),
            std::vector<std::string>{"looper:" + std::to_string(marker)});
  EXPECT_NE(reply.get_int32("error", 0), 0);
}

TEST(LooperTest, AMessageThatFiltersHandRoundInACircleIsDropped) {
  // What is tested: A running looper with two handlers whose filters hand
  // 'RING' to each other and let every other message through; 'RING' is sent
  // to the first one with a reply awaited, then the marker is sent to it.
  // Success criteria: The filters see 'RING' 64 times in all and no handler
  // gets it; the waiting sender is told so with msg_no_reply; the marker
  // arrives.
  // Why it matters: After the last round the message went to the handler
  // chosen last without that handler's filters. A filter that guards a
  // handler, as one that lets no message of another process through, must not
  // be got round by a circle.
  //
  // Given
  constexpr std::uint32_t ring = four_char_code("RING");
  const auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<RecordingLooper>(record);
  RecordingHandler first("first", record);
  RecordingHandler second("second", record);
  owned->add_handler(&first);
  owned->add_handler(&second);
  int seen = 0;
  const auto hand_to = [&seen](Handler* other) {
    return [&seen, other](Message*, Handler** target, MessageFilter*) {
      seen++;
      *target = other;
      return FilterResult::dispatch;
    };
  };
  (void)first.add_filter(
      std::make_unique<MessageFilter>(ring, hand_to(&second)));
  (void)second.add_filter(
      std::make_unique<MessageFilter>(ring, hand_to(&first)));
  const Messenger to_first(&first);
  const Messenger looper = *Looper::run(std::move(owned));
  Message reply;

  // When
  ASSERT_TRUE(to_first.send_message(Message(ring), &reply, 5s).has_value());
  ASSERT_TRUE(to_first.send_message(marker).has_value());
  ASSERT_TRUE(record->wait_for_entry("first:" + std::to_string(marker), 1));
  quit_and_wait(looper);

  // Then
  EXPECT_EQ(seen, 64);
  EXPECT_EQ(reply.what, msg_no_reply);
  EXPECT_EQ(record->all_received(),
            std::vector<std::string>{"first:" + std::to_string(marker)});
}

TEST(LooperTest, AFilterThatRemovesItsHandlerDropsTheMessage) {
  // What is tested: A running looper with a handler whose own filter for
  // 'GONE' removes that handler from the looper and lets the message go
  // on; 'GONE' sent to the handler, then a marker to the looper.
  // Success criteria: The handler, which left the looper, does not receive
  // 'GONE'; the marker arrives.
  // Why it matters: A message for a handler that left the looper is
  // dropped. That was checked before the handler's filters ran and after
  // they chose another target, but not when they kept the target: the
  // handler was called outside its looper.
  //
  // Given
  constexpr std::uint32_t gone = four_char_code("GONE");
  const auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<RecordingLooper>(record);
  RecordingLooper* const running = owned.get();
  RecordingHandler handler("handler", record);
  running->add_handler(&handler);
  handler.add_filter(std::make_unique<MessageFilter>(
      gone, [running, &handler](Message*, Handler**, MessageFilter*) {
        (void)running->remove_handler(&handler);
        return FilterResult::dispatch;
      }));
  const Messenger to_handler(&handler);
  const Messenger looper = *Looper::run(std::move(owned));

  // When
  ASSERT_TRUE(to_handler.send_message(gone).has_value());
  ASSERT_TRUE(looper.send_message(marker).has_value());
  ASSERT_TRUE(record->wait_for_entry("looper:" + std::to_string(marker), 1));
  quit_and_wait(looper);

  // Then
  EXPECT_EQ(record->all_received(),
            std::vector<std::string>{"looper:" + std::to_string(marker)});
  EXPECT_EQ(handler.looper(), nullptr);
}

TEST(LooperTest, AFilterThatDestroysItsHandlerDropsTheMessage) {
  // What is tested: A running looper with a handler whose own filter for
  // 'GONE' destroys that handler, and with it the filter itself, and lets
  // the message go on; a second filter of the handler behind it; 'GONE'
  // sent to the handler, then a marker to the looper.
  // Success criteria: Nothing receives 'GONE', the second filter does not
  // run, and the marker arrives.
  // Why it matters: A handler that is destroyed leaves its looper, and a
  // filter may be the one that destroys it, as a view's filter that closes
  // its view. The looper went on with the destroyed handler's filter list
  // and then called the handler (a heap use after free).
  //
  // Given
  constexpr std::uint32_t gone = four_char_code("GONE");
  const auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<RecordingLooper>(record);
  auto handler = std::make_unique<RecordingHandler>("handler", record);
  owned->add_handler(handler.get());
  handler->add_filter(std::make_unique<MessageFilter>(
      gone, [slot = &handler](Message*, Handler**, MessageFilter*) {
        // the filter and this function go with the handler: nothing of
        // theirs is touched afterwards
        slot->reset();
        return FilterResult::dispatch;
      }));
  handler->add_filter(std::make_unique<MessageFilter>(
      gone, [record](Message*, Handler**, MessageFilter*) {
        record->add("second filter");
        return FilterResult::dispatch;
      }));
  const Messenger to_handler(handler.get());
  const Messenger looper = *Looper::run(std::move(owned));

  // When
  ASSERT_TRUE(to_handler.send_message(gone).has_value());
  ASSERT_TRUE(looper.send_message(marker).has_value());
  ASSERT_TRUE(record->wait_for_entry("looper:" + std::to_string(marker), 1));
  quit_and_wait(looper);

  // Then
  EXPECT_EQ(record->all_received(),
            std::vector<std::string>{"looper:" + std::to_string(marker)});
  EXPECT_EQ(handler, nullptr);
}

TEST(LooperTest, RepliesFindTheirHandler) {
  // What is tested: A running looper with two handlers; post_message() of
  // 'ASK' from within to the second handler with the first as reply_to,
  // given as a handler and as a messenger, which the second answers with
  // 'ANSR'; then Messenger::send_message() of 'ASK' to the second with a
  // messenger of the first as reply_to (API consistency analysis
  // 2026-12-16T15-02-14, finding 62).
  // Success criteria: Each answer to 'ASK' reaches the first handler.
  // Why it matters: Haiku's PostMessage(message, handler, replyTo) sends
  // replies to a handler of the same looper.
  //
  // Given
  constexpr std::uint32_t ask = four_char_code("ASK ");
  static constexpr std::uint32_t answer = four_char_code("ANSR");
  constexpr std::uint32_t start = four_char_code("STRT");
  const auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<RecordingLooper>(record);
  RecordingLooper* looper = owned.get();
  RecordingHandler first("first", record);
  RecordingHandler second("second", record);
  looper->add_handler(&first);
  looper->add_handler(&second);
  first.action = [&](const Message& message) {
    if (message.what == start) {
      (void)looper->post_message(Message(ask), &second, &first);
      (void)looper->post_message(Message(ask), &second, Messenger(&first));
    }
  };
  second.action = [](Message& message) {
    if (message.what == ask) {
      (void)message.send_reply(Message(answer));
    }
  };
  const Messenger to_first(&first);
  const Messenger to_second(&second);

  // When
  const Messenger to_looper = *Looper::run(std::move(owned));
  ASSERT_TRUE(to_first.send_message(start).has_value());
  ASSERT_TRUE(record->wait_for(5));
  ASSERT_TRUE(to_second.send_message(ask, to_first).has_value());
  ASSERT_TRUE(record->wait_for(7));
  quit_and_wait(to_looper);

  // Then
  const std::string asked = "second:" + std::to_string(ask);
  const std::string answered = "first:" + std::to_string(answer);
  EXPECT_EQ(
      record->all_received(),
      (std::vector<std::string>{"first:" + std::to_string(start), asked, asked,
                                answered, answered, asked, answered}));
}

// Notes the int32 "n" of the mouse messages it gets, in order.
class MoveLooper : public Looper {
 public:
  explicit MoveLooper(std::vector<std::int32_t>* got)
      : Looper("moves"), got_(got) {}

  void message_received(Message* message) override {
    if (message->what == msg_mouse_moved || message->what == msg_mouse_down) {
      got_->push_back(message->get_int32("n", -1));
      return;
    }
    Looper::message_received(message);
  }

 private:
  std::vector<std::int32_t>* got_;
};

TEST(LooperTest, ALateMouseMoveGivesWayToANewerOne) {
  // What is tested: Mouse messages that wait in the queue of a looper before
  //   it runs: move 1, late, before move 2; move 2, late, before a press (3);
  //   move 4, late but not marked as droppable, before move 5; move 5, not
  //   late, before move 6; move 6, late, the last one.
  // Success criteria: The looper gets all of them but move 1.
  // Why it matters: A view whose mouse_moved() takes longer than the moves
  //   take to come fell behind without a limit: at 1000 moves a second and
  //   5 ms for each, the window lagged by 12 s after 3 s. What a press comes
  //   after, and the moves of the test kit and of a replay, must arrive.
  //
  // Given
  std::vector<std::int32_t> got;
  auto looper = std::make_unique<MoveLooper>(&got);
  const Clock::Time now = Clock::get_default().now();
  const auto post = [&](std::uint32_t what, std::int32_t n, Clock::Time when,
                        bool may_drop) {
    Message message(what);
    (void)message.add_int32("n", n);
    (void)message.add_int64("when", when.count());
    if (may_drop) {
      ngui::details::PlatformEventMark::set_may_drop(message);
    }
    ASSERT_TRUE(looper->post_message(message).has_value());
  };
  const Clock::Time late = now - 1s;
  post(msg_mouse_moved, 1, late, true);
  post(msg_mouse_moved, 2, late, true);
  post(msg_mouse_down, 3, late, false);
  post(msg_mouse_moved, 4, late, false);
  post(msg_mouse_moved, 5, now + 1h, true);
  post(msg_mouse_moved, 6, late, true);

  // When
  const Messenger messenger = *Looper::run(std::move(looper));
  quit_and_wait(messenger);

  // Then
  EXPECT_EQ(got, (std::vector<std::int32_t>{2, 3, 4, 5, 6}));
}

TEST(LooperTest, CallsFromAnotherThreadAreIgnored) {
  // What is tested: On a running looper, from the test thread (not the
  //   looper's): post_message(), add_common_filter(), add_handler(),
  //   set_preferred_handler(), the looper's own add_filter(),
  //   set_next_handler() and set_name() as a handler, a Messenger made from a
  //   handler of the looper and Messenger::set_to() with it, a Messenger to the
  //   looper itself, and quit(); in a debug build post_message() alone.
  // Success criteria: In a release build none of them changes anything:
  //   post_message() returns invalid_argument, the
  //   filters and the handler are not added, the preferred and the next
  //   handler, both set to a handler of the looper before it ran, stay, so
  //   does the name, the messenger to the handler is invalid and set_to()
  //   returns invalid_argument, and the looper still answers a message after
  //   quit(). The messenger to the looper itself is valid: a looper is its own
  //   handler all its life. In a debug build post_message() from another thread
  //   fails its assertion.
  // Why it matters: These belong to the looper's thread (ADR-019). In a
  //   release build some of them asserted and carried on, a data race with
  //   the looper's dispatch; a programming error is now ignored the same way
  //   everywhere (ADR-138).
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<RecordingLooper>(record);
  Looper* const looper = owned.get();
  Handler added("added");
  owned->add_handler(&added);
  // set before it runs, so that the calls with nullptr below would change
  // them; "added" first leads nowhere, as its link back to the looper would
  // close a circle
  owned->set_preferred_handler(&added);
  added.set_next_handler(nullptr);
  owned->set_next_handler(&added);
  const Messenger messenger = *Looper::run(std::move(owned));
  const Handler* const next = looper->next_handler();

#ifdef NDEBUG
  Handler handler("handler");

  // When
  const auto posted = looper->post_message(marker);
  MessageFilter* const filter =
      looper->add_common_filter(std::make_unique<MessageFilter>(marker));
  looper->add_handler(&handler);
  looper->set_preferred_handler(nullptr);
  MessageFilter* const own_filter =
      looper->add_filter(std::make_unique<MessageFilter>(marker));
  looper->set_next_handler(nullptr);
  const std::string name = looper->name();
  looper->set_name("renamed");
  const Messenger to_handler(&added);
  const Messenger to_looper(looper);
  Messenger set;
  const auto set_to = set.set_to(&added);
  looper->quit();

  // Then
  EXPECT_FALSE(to_handler.is_valid());
  EXPECT_EQ(to_handler, Messenger());
  EXPECT_EQ(to_looper, messenger);
  ASSERT_FALSE(set_to.has_value());
  EXPECT_EQ(set_to.error().code, ErrorCode::invalid_argument);
  EXPECT_FALSE(set.is_valid());
  ASSERT_FALSE(posted.has_value());
  EXPECT_EQ(posted.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(filter, nullptr);
  EXPECT_TRUE(looper->common_filter_list().empty());
  EXPECT_EQ(handler.looper(), nullptr);
  EXPECT_EQ(own_filter, nullptr);
  EXPECT_TRUE(looper->filter_list().empty());
  EXPECT_EQ(looper->name(), name);
  EXPECT_EQ(next, &added);
  EXPECT_EQ(looper->next_handler(), &added);
  EXPECT_EQ(looper->preferred_handler(), &added);
  ASSERT_TRUE(messenger.send_message(marker).has_value());
  EXPECT_TRUE(record->wait_for(1));
#else
  // When / Then
  EXPECT_DEATH((void)looper->post_message(marker), "from another thread");
#endif
  (void)next;
  quit_and_wait(messenger);
}

// A RecordingLooper whose dispatch_nested() a test can call.
class NestingLooper : public RecordingLooper {
 public:
  using Looper::dispatch_nested;
  using RecordingLooper::RecordingLooper;
};

TEST(LooperTest, ANestedDispatchAndADetachFromAnotherThreadAreIgnored) {
  // What is tested: While a running looper is inside message_received()
  //   for a message, from the test thread (not the looper's):
  //   dispatch_nested() of another message to the looper, and
  //   detach_current_message().
  // Success criteria: In a release build the nested message reaches no
  //   handler, detach_current_message() returns nullptr and the looper
  //   still has its current message when its handler goes on. In a debug
  //   build each call fails its assertion.
  // Why it matters: Both belong to the looper's thread (ADR-019).
  //   dispatch_nested() asserted and then carried on, which called the
  //   handlers on the caller's thread while the looper dispatched;
  //   detach_current_message() was not checked and took the message from
  //   under the looper. A programming error is ignored (ADR-138).
  //
  // Given
  constexpr std::uint32_t nested = four_char_code("NEST");
  const auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<NestingLooper>(record);
  NestingLooper* const looper = owned.get();
  std::promise<void> entered;
  const std::future<void> inside = entered.get_future();
  std::promise<void> release;
  std::shared_future<void> released = release.get_future().share();
  bool kept_current = false;
  owned->action = [&](const Message& message) {
    if (message.what == marker) {
      entered.set_value();
      released.wait();
      // on the looper's thread
      kept_current = looper->current_message() == &message;
    }
  };
  const Messenger messenger = *Looper::run(std::move(owned));
  ASSERT_TRUE(messenger.send_message(marker).has_value());
  ASSERT_EQ(inside.wait_for(5s), std::future_status::ready);

#ifdef NDEBUG
  // When
  looper->dispatch_nested(std::make_unique<Message>(nested), looper);
  const std::unique_ptr<Message> detached = looper->detach_current_message();
  release.set_value();
  quit_and_wait(messenger);

  // Then
  EXPECT_EQ(detached, nullptr);
  EXPECT_TRUE(kept_current);
  EXPECT_EQ(record->all_received(),
            std::vector<std::string>{"looper:" + std::to_string(marker)});
#else
  // When / Then
  EXPECT_DEATH(
      looper->dispatch_nested(std::make_unique<Message>(nested), looper),
      "dispatch_nested\\(\\) from another thread");
  EXPECT_DEATH((void)looper->detach_current_message(),
               "detach_current_message\\(\\) from another thread");
  release.set_value();
  quit_and_wait(messenger);
  (void)kept_current;
#endif
}

TEST(LooperTest, AZeroTimeoutOnAHeldLockRunsNoWaitingWork) {
  // What is tested: On a thread with a WaitingWork (internal: what the
  //   main thread of a running application has), while another thread
  //   holds a Locker: try_lock(), lock_with_timeout() with 0 and with a
  //   negative timeout, then lock_with_timeout() with 20 ms.
  // Success criteria: The first three fail at once without running the
  //   work; the wait of 20 ms times out too and has run the work at least
  //   once.
  // Why it matters: A zero timeout is no wait ("fails at once"), and
  //   try_lock() is what std::scoped_lock calls with other locks held; it
  //   ran the platform's queued work, of any length, before it failed. A
  //   real wait must still serve that work, or the main thread deadlocks
  //   with a window that waits for it (ADR-002).
  //
  // Given
  Locker locker("held");
  std::promise<void> held;
  const std::future<void> is_held = held.get_future();
  std::promise<void> release;
  std::thread holder([&] {
    (void)locker.lock();
    held.set_value();
    release.get_future().wait();
    locker.unlock();
  });
  ASSERT_EQ(is_held.wait_for(5s), std::future_status::ready);
  int served = 0;
  const details::WaitingWork work([&served] { served++; });

  // When
  const bool tried = locker.try_lock();
  const auto zero = locker.lock_with_timeout(0us);
  const auto negative = locker.lock_with_timeout(-5ms);
  const int served_without_a_wait = served;
  const auto waited = locker.lock_with_timeout(20ms);
  const int served_by_the_wait = served;
  release.set_value();
  holder.join();

  // Then
  EXPECT_FALSE(tried);
  ASSERT_FALSE(zero.has_value());
  EXPECT_EQ(zero.error().code, ErrorCode::timed_out);
  ASSERT_FALSE(negative.has_value());
  EXPECT_EQ(negative.error().code, ErrorCode::timed_out);
  EXPECT_EQ(served_without_a_wait, 0);
  ASSERT_FALSE(waited.has_value());
  EXPECT_EQ(waited.error().code, ErrorCode::timed_out);
  EXPECT_GT(served_by_the_wait, 0);
}

}  // namespace
