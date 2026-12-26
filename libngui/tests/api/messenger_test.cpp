// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include "support/recording_looper.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_ask = four_char_code("ASK_");
constexpr std::uint32_t msg_answer = four_char_code("ANSR");

// A running looper whose message_received() runs \a action.
Messenger run_looper(const std::shared_ptr<LooperRecord>& record,
                     std::function<void(Message&)> action) {
  auto looper = std::make_unique<RecordingLooper>(record);
  looper->action = std::move(action);
  return *Looper::run(std::move(looper));
}

void quit_and_wait(const Messenger& messenger) {
  ASSERT_TRUE(messenger.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(messenger.wait_for_looper_quit(5s).has_value());
}

TEST(MessengerTest, SynchronousSendWaitsForTheReply) {
  // What is tested: send_message() with a reply message, answered by the
  // looper with send_reply() twice, and not answered at all.
  // Success criteria: The answer arrives with its field and is_reply();
  // inside the handler the message was delivered and its source waiting;
  // the second answer fails with invalid_argument (B_DUPLICATE_REPLY); an
  // unanswered message gives msg_no_reply when it is destroyed.
  // Why it matters: Haiku's synchronous messaging; B_NO_REPLY keeps a
  // sender from waiting for ever on a handler that ignores the message.
  // Finding 13 of the defect analysis 2026-12-19T12-40-14: the second answer to
  // a waiting sender was not_found, as if the sender had gone.
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  bool delivered = false;
  bool waiting = false;
  std::expected<void, Error> second = {};
  const Messenger looper = run_looper(record, [&](Message& message) {
    if (message.what != msg_ask) {
      return;
    }
    delivered = message.was_delivered();
    waiting = message.is_source_waiting();
    Message answer(msg_answer);
    (void)answer.add_int32("value", 42);
    (void)message.send_reply(answer);
    second = message.send_reply(answer);
  });
  Message reply;
  Message ignored;

  // When
  ASSERT_TRUE(looper.send_message(Message(msg_ask), &reply).has_value());
  ASSERT_TRUE(looper.send_message(Message(four_char_code("IGNR")), &ignored)
                  .has_value());
  quit_and_wait(looper);

  // Then
  EXPECT_EQ(reply.what, msg_answer);
  EXPECT_EQ(reply.get_int32("value", 0), 42);
  EXPECT_TRUE(reply.is_reply());
  EXPECT_TRUE(delivered);
  EXPECT_TRUE(waiting);
  ASSERT_FALSE(second.has_value());
  EXPECT_EQ(second.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(ignored.what, msg_no_reply);
}

TEST(MessengerTest, RepliesCanGoToAnotherLooper) {
  // What is tested: Looper A sends to looper B with A as reply address; B
  // answers with send_reply(); a second answer to the same message.
  // Success criteria: A receives the answer as a reply; B saw A as the
  // return address and its source not waiting; the second answer fails
  // with invalid_argument (B_DUPLICATE_REPLY).
  // Why it matters: Asynchronous replies are how windows talk to each
  // other without blocking (CONVENTION.md, section N2.4).
  //
  // Given
  const auto record_a = std::make_shared<LooperRecord>();
  const auto record_b = std::make_shared<LooperRecord>();
  std::promise<bool> replied;
  const Messenger a = run_looper(record_a, [&](Message& message) {
    if (message.what == msg_answer) {
      replied.set_value(message.is_reply());
    }
  });
  bool waiting = true;
  bool right_address = false;
  ErrorCode second{};
  const Messenger b = run_looper(record_b, [&](Message& message) {
    if (message.what != msg_ask) {
      return;
    }
    waiting = message.is_source_waiting();
    right_address = message.return_address() == a;
    (void)message.send_reply(msg_answer);
    second = message.send_reply(msg_answer).error().code;
  });

  // When
  ASSERT_TRUE(b.send_message(Message(msg_ask), a).has_value());
  auto future = replied.get_future();
  ASSERT_EQ(future.wait_for(5s), std::future_status::ready);
  // b first: it answers while a still runs
  quit_and_wait(b);
  quit_and_wait(a);

  // Then
  EXPECT_TRUE(future.get());
  EXPECT_FALSE(waiting);
  EXPECT_TRUE(right_address);
  EXPECT_EQ(second, ErrorCode::invalid_argument);
}

TEST(MessengerTest, WaitingEndsOnTimeoutAndDeadlock) {
  // What is tested: A synchronous send to a busy looper with a timeout of
  // 20 ms and with a negative one, a synchronous send from a looper to
  // itself, and wait_for_looper_quit() with a timeout of 10 ms and with a
  // negative one.
  // Success criteria: timed_out after the timeout, and for the negative
  // timeouts, which count as 0; invalid_argument instead of a deadlock;
  // timed_out while the looper still runs.
  // Why it matters: A UI thread must never hang for ever on another
  // thread, nor on itself; and a caller may hand on what is left of a
  // deadline that has run out, which is no programming error (ADR-138).
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  std::promise<void> release;
  std::shared_future<void> released = release.get_future().share();
  ErrorCode self{};
  Messenger looper;
  looper = run_looper(record, [&](Message& message) {
    if (message.what == 1) {
      released.wait();
    }
    if (message.what == 2) {
      Message reply;
      self = looper.send_message(Message(3), &reply).error().code;
    }
  });

  // When
  Message late;
  ASSERT_TRUE(looper.send_message(1).has_value());
  const ErrorCode timed_out =
      looper.send_message(Message(5), &late, 20ms).error().code;
  const ErrorCode negative_send =
      looper.send_message(Message(5), &late, -5ms).error().code;
  const ErrorCode still_running =
      looper.wait_for_looper_quit(10ms).error().code;
  const ErrorCode negative_wait =
      looper.wait_for_looper_quit(-5ms).error().code;
  ASSERT_TRUE(looper.send_message(2).has_value());
  release.set_value();
  quit_and_wait(looper);

  // Then
  EXPECT_EQ(timed_out, ErrorCode::timed_out);
  EXPECT_EQ(negative_send, ErrorCode::timed_out);
  EXPECT_EQ(still_running, ErrorCode::timed_out);
  EXPECT_EQ(negative_wait, ErrorCode::timed_out);
  EXPECT_EQ(self, ErrorCode::invalid_argument);
}

TEST(MessengerTest, AMessageStillQueuedWhenItsLooperQuitsGetsNoReply) {
  // What is tested: A synchronous send to a looper that quits while the
  // message waits in its queue: the looper's handler holds a first message
  // until the test's message is queued behind it (is_message_waiting()),
  // then calls quit().
  // Success criteria: The send succeeds and its reply is msg_no_reply.
  // Why it matters: quit() drops the queue; the sender of a dropped
  // message would otherwise wait for a reply that never comes.
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<RecordingLooper>(record);
  // used on the looper's thread only
  RecordingLooper* const self = owned.get();
  std::promise<void> holding;
  const std::future<void> held = holding.get_future();
  owned->action = [&holding, self](const Message& message) {
    if (message.what == 1) {
      holding.set_value();
      while (!self->is_message_waiting()) {
        std::this_thread::yield();
      }
      self->quit();
    }
  };
  const Messenger looper = *Looper::run(std::move(owned));
  ASSERT_TRUE(looper.send_message(1).has_value());
  ASSERT_EQ(held.wait_for(5s), std::future_status::ready);

  // When
  Message dropped;
  const auto sent = looper.send_message(Message(6), &dropped, 5s);
  ASSERT_TRUE(looper.wait_for_looper_quit(5s).has_value());

  // Then
  ASSERT_TRUE(sent.has_value());
  EXPECT_EQ(dropped.what, msg_no_reply);
}

// A looper whose destructor says that it began and then waits until the
// test lets it go: its loop has ended, its object still exists.
class LingeringLooper : public Looper {
 public:
  LingeringLooper(std::promise<void> ending, std::shared_future<void> released)
      : Looper("lingering"),
        ending_(std::move(ending)),
        released_(std::move(released)) {}

  ~LingeringLooper() override {
    ending_.set_value();
    released_.wait();
  }

  LingeringLooper(const LingeringLooper&) = delete;
  LingeringLooper& operator=(const LingeringLooper&) = delete;
  LingeringLooper(LingeringLooper&&) = delete;
  LingeringLooper& operator=(LingeringLooper&&) = delete;

 private:
  std::promise<void> ending_;
  std::shared_future<void> released_;
};

TEST(MessengerTest, ASendToALooperThatHasQuitIsRefusedAtOnce) {
  // What is tested: A synchronous and an asynchronous send to a looper
  // whose loop has ended while its object still exists (its destructor is
  // held), and the same sends after it is destroyed.
  // Success criteria: All four fail with not_found, the synchronous ones
  // without waiting for their timeout; the messenger is invalid from the
  // end of the loop on.
  // Why it matters: Between the end of its loop and its destruction a
  // looper takes no message any more; a sender that waited for an answer
  // from it would wait until its timeout, or for ever without one.
  //
  // Given
  std::promise<void> ending;
  const std::future<void> loop_ended = ending.get_future();
  std::promise<void> release;
  const Messenger looper = *Looper::run(std::make_unique<LingeringLooper>(
      std::move(ending), release.get_future().share()));
  ASSERT_TRUE(looper.send_message(msg_quit_requested).has_value());
  ASSERT_EQ(loop_ended.wait_for(5s), std::future_status::ready);

  // When
  Message reply;
  const auto waited_for = looper.send_message(Message(6), &reply, 5s);
  const auto sent = looper.send_message(6);
  const bool valid_while_ending = looper.is_valid();
  release.set_value();
  ASSERT_TRUE(looper.wait_for_looper_quit(5s).has_value());
  const auto waited_for_afterwards =
      looper.send_message(Message(6), &reply, 5s);
  const auto sent_afterwards = looper.send_message(6);

  // Then
  ASSERT_FALSE(waited_for.has_value());
  EXPECT_EQ(waited_for.error().code, ErrorCode::not_found);
  ASSERT_FALSE(sent.has_value());
  EXPECT_EQ(sent.error().code, ErrorCode::not_found);
  EXPECT_FALSE(valid_while_ending);
  ASSERT_FALSE(waited_for_afterwards.has_value());
  EXPECT_EQ(waited_for_afterwards.error().code, ErrorCode::not_found);
  ASSERT_FALSE(sent_afterwards.has_value());
  EXPECT_EQ(sent_afterwards.error().code, ErrorCode::not_found);
}

TEST(MessengerTest, CopiesCarryNoDelivery) {
  // What is tested: A delivered message, a copy of it and a message that
  // was never sent: was_delivered(), send_reply(); the reply comes from a
  // detached message after the handler returned.
  // Success criteria: The copy is not delivered and owes no reply
  // (not_found); an unsent message has nobody to reply to (not_found); the
  // detached message can still answer the waiting sender.
  // Why it matters: The obligation to reply belongs to one message only,
  // as Haiku's; keeping it for later goes through detach_current_message().
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  std::unique_ptr<Message> kept;
  bool copy_delivered = true;
  ErrorCode copy_reply{};
  auto owned = std::make_unique<RecordingLooper>(record);
  RecordingLooper* looper_object = owned.get();
  owned->action = [&](Message& message) {
    if (message.what == msg_ask) {
      // The copy is under test.
      // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
      const Message copy = message;
      copy_delivered = copy.was_delivered();
      Message writable = copy;
      copy_reply = writable.send_reply(msg_answer).error().code;
      kept = looper_object->detach_current_message();
    } else if (message.what == 2 && kept != nullptr) {
      (void)kept->send_reply(msg_answer);
    }
  };
  const Messenger looper = *Looper::run(std::move(owned));
  Message reply;

  // When
  std::thread asker(
      [&] { (void)looper.send_message(Message(msg_ask), &reply); });
  ASSERT_TRUE(record->wait_for(1));
  ASSERT_TRUE(looper.send_message(2).has_value());
  asker.join();
  quit_and_wait(looper);
  Message unsent(msg_ask);

  // Then
  EXPECT_FALSE(copy_delivered);
  EXPECT_EQ(copy_reply, ErrorCode::not_found);
  EXPECT_EQ(reply.what, msg_answer);
  EXPECT_EQ(unsent.send_reply(msg_answer).error().code, ErrorCode::not_found);
  EXPECT_FALSE(unsent.was_delivered());
}

TEST(MessengerTest, MessengersAreValues) {
  // What is tested: A default messenger, messengers to the same and to
  // different targets, and a messenger to a handler outside any looper.
  // Success criteria: The default one and the one to a free handler are
  // invalid and sending fails with not_found; messengers to the same target
  // compare equal, to different handlers not.
  // Why it matters: Messengers are copied freely between threads and kept
  // in messages and fields; they must be safe without a target.
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<RecordingLooper>(record);
  RecordingHandler handler("handler", record);
  owned->add_handler(&handler);
  const Messenger to_handler(&handler);
  const Messenger to_preferred(nullptr, owned.get());
  const Messenger looper = *Looper::run(std::move(owned));
  const Handler free_handler("free");

  // When / Then
  EXPECT_FALSE(Messenger().is_valid());
  EXPECT_EQ(Messenger().send_message(1).error().code, ErrorCode::not_found);
  EXPECT_FALSE(Messenger(&free_handler).is_valid());
  EXPECT_TRUE(to_handler.is_valid());
  EXPECT_TRUE(to_handler.is_target_local());
  EXPECT_EQ(to_handler, Messenger(to_handler));
  EXPECT_FALSE(to_handler == looper);
  EXPECT_FALSE(to_preferred == looper);
  quit_and_wait(looper);
  EXPECT_FALSE(to_handler.is_valid());
}

TEST(MessengerTest, SetToRetargetsOrRefuses) {
  // What is tested: set_to() of a valid messenger to a handler in one
  // looper, to a looper's preferred handler, to that handler with the
  // other looper named, to a handler outside any looper, and to nothing.
  // Success criteria: The first two succeed and equal the constructor's
  // messengers; the mismatched looper, the free handler and nothing are
  // invalid_argument and leave the messenger invalid (Haiku:
  // B_MISMATCHED_VALUES, B_BAD_VALUE, B_BAD_HANDLER).
  // Why it matters: Ported code reuses one messenger object for several
  // targets; a failed set_to() must not leave it at the old target.
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  auto first = std::make_unique<RecordingLooper>(record);
  auto second = std::make_unique<RecordingLooper>(record);
  RecordingHandler handler("handler", record);
  first->add_handler(&handler);
  const Handler free_handler("free");
  Messenger messenger(nullptr, second.get());

  // When
  const auto to_handler = messenger.set_to(&handler);
  const bool handler_targeted = messenger == Messenger(&handler);
  const auto to_preferred = messenger.set_to(nullptr, second.get());
  const bool preferred_targeted = messenger == Messenger(nullptr, second.get());
  const auto mismatched = messenger.set_to(&handler, second.get());
  const bool valid_after_mismatch = messenger.is_valid();
  (void)messenger.set_to(&handler);
  const auto free = messenger.set_to(&free_handler);
  const bool valid_after_free = messenger.is_valid();
  (void)messenger.set_to(&handler);
  const auto nothing = messenger.set_to(nullptr);
  const Messenger first_looper = *Looper::run(std::move(first));
  const Messenger second_looper = *Looper::run(std::move(second));

  // Then
  EXPECT_TRUE(to_handler.has_value());
  EXPECT_TRUE(handler_targeted);
  EXPECT_TRUE(to_preferred.has_value());
  EXPECT_TRUE(preferred_targeted);
  ASSERT_FALSE(mismatched.has_value());
  EXPECT_EQ(mismatched.error().code, ErrorCode::invalid_argument);
  EXPECT_FALSE(valid_after_mismatch);
  ASSERT_FALSE(free.has_value());
  EXPECT_EQ(free.error().code, ErrorCode::invalid_argument);
  EXPECT_FALSE(valid_after_free);
  ASSERT_FALSE(nothing.has_value());
  EXPECT_EQ(nothing.error().code, ErrorCode::invalid_argument);
  EXPECT_FALSE(messenger.is_valid());
  quit_and_wait(first_looper);
  quit_and_wait(second_looper);
}

TEST(MessengerTest, RepliesKnowWhatTheyAnswer) {
  // What is tested: A synchronous request with a field "question",
  // answered with send_reply(); a message that is no reply.
  // Success criteria: The reply's previous() is a copy of the request
  // with its what and field; a message that is no reply has none. The
  // reply itself has only its own fields.
  // Why it matters: Haiku's BMessage::Previous() lets a handler of
  // replies see what was asked; the copy must not leak into the reply's
  // fields (which may be flattened for remote control).
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  const Messenger looper = run_looper(record, [&](Message& message) {
    if (message.what == msg_ask) {
      (void)message.send_reply(Message(msg_answer));
    }
  });
  Message request(msg_ask);
  (void)request.add_string("question", "why");
  Message reply;

  // When
  ASSERT_TRUE(looper.send_message(request, &reply).has_value());
  quit_and_wait(looper);

  // Then
  ASSERT_NE(reply.previous(), nullptr);
  EXPECT_EQ(reply.previous()->what, msg_ask);
  EXPECT_EQ(reply.previous()->get_string("question", ""), "why");
  EXPECT_EQ(reply.count_names(TypeCode::any), 0);
  EXPECT_EQ(request.previous(), nullptr);

  // the reply holds the only copy of the request
  reply = *reply.previous();
  EXPECT_EQ(reply.what, msg_ask);
  EXPECT_EQ(reply.get_string("question", ""), "why");
  EXPECT_EQ(reply.previous(), nullptr);
}

TEST(MessengerTest, MessengersHashAsTheyCompare) {
  // What is tested: Messengers to a looper, to a handler in it and a
  // default one in an unordered set; their hashes before and after the
  // looper quit.
  // Success criteria: Equal messengers have the same hash and are one
  // element; the three are three elements; a hash stays the same after
  // the looper is gone.
  // Why it matters: Haiku's code keys tables by messengers (HashValue());
  // a hash that changed when a target goes away would lose the entry.
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<RecordingLooper>(record);
  RecordingHandler handler("handler", record);
  owned->add_handler(&handler);
  const Messenger to_handler(&handler);
  const Messenger looper = *Looper::run(std::move(owned));

  // When
  const std::unordered_set<Messenger> set = {looper, Messenger(looper),
                                             to_handler, Messenger()};
  const std::size_t before = looper.hash_value();
  quit_and_wait(looper);
  const std::size_t after = looper.hash_value();

  // Then
  EXPECT_EQ(set.size(), 3U);
  EXPECT_EQ(looper.hash_value(), Messenger(looper).hash_value());
  EXPECT_EQ(before, after);
  EXPECT_EQ(set.count(looper), 1U);
}

TEST(MessengerTest, AMessengerMovedFromIsAnInvalidOne) {
  // What is tested: A messenger to a looper that is moved from, by
  // construction and by assignment, compared with a default messenger.
  // Success criteria: The source is invalid, equal to a default messenger
  // and has its hash; the destination targets the looper.
  // Why it matters: Finding 12 of the defect analysis 2026-12-19T12-40-14: a
  // move took the port and left its serial number, so that the source equaled a
  // default messenger but hashed differently: equal keys in different buckets
  // of an unordered container.
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  const RecordingLooper looper(record);
  const Messenger original(nullptr, &looper);
  Messenger constructed_from(original);
  Messenger assigned_from(original);

  // When
  const Messenger constructed(std::move(constructed_from));
  Messenger assigned;
  assigned = std::move(assigned_from);

  // Then
  EXPECT_EQ(constructed, original);
  EXPECT_EQ(assigned, original);
  // What a move leaves behind is what is tested.
  // NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
  EXPECT_FALSE(constructed_from.is_valid());
  EXPECT_EQ(constructed_from, Messenger());
  EXPECT_EQ(constructed_from.hash_value(), Messenger().hash_value());
  EXPECT_EQ(assigned_from, Messenger());
  EXPECT_EQ(assigned_from.hash_value(), Messenger().hash_value());
  // NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
}

TEST(MessengerTest, ALooperKnowsWhetherMessagesWait) {
  // What is tested: is_message_waiting() of a looper while it handles a
  // message that waits for the test, with and without a second message
  // queued, and once both are handled.
  // Success criteria: False with only the message in hand, true with the
  // second queued, false again when both are done.
  // Why it matters: Haiku's code skips work (e.g. a redraw) when more
  // messages wait (is_message_waiting()).
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  std::promise<void> entered;
  std::promise<void> release;
  std::shared_future<void> released = release.get_future().share();
  auto owned = std::make_unique<RecordingLooper>(record);
  const Looper* raw = owned.get();
  owned->action = [&](Message& message) {
    if (message.what == msg_ask) {
      entered.set_value();
      released.wait();
    }
  };
  const Messenger looper = *Looper::run(std::move(owned));

  // When
  ASSERT_TRUE(looper.send_message(msg_ask).has_value());
  entered.get_future().wait();
  const bool alone = raw->is_message_waiting();
  ASSERT_TRUE(looper.send_message(msg_answer).has_value());
  const bool second = raw->is_message_waiting();
  release.set_value();
  Message done;
  ASSERT_TRUE(
      looper.send_message(Message(four_char_code("DONE")), &done).has_value());
  const bool afterwards = raw->is_message_waiting();
  quit_and_wait(looper);

  // Then
  EXPECT_FALSE(alone);
  EXPECT_TRUE(second);
  EXPECT_FALSE(afterwards);
}

TEST(MessengerTest, ForwardingAndWaitingRefuseWhatTheyCannotDo) {
  // What is tested: forward_message() of nullptr and of two new
  // messages; send_message() with a reply message of nullptr;
  // wait_for_looper_quit() with a timeout of 0 while the looper runs;
  // forward_message() after the looper quit.
  // Success criteria: nullptr is invalid_argument; the new messages
  // arrive in order; a reply message of nullptr is invalid_argument;
  // waiting without time is timed_out while the looper runs; forwarding
  // to a looper that quit is not_found.
  // Why it matters: forward_message() also takes messages that were never
  // delivered; a waiting sender must be told why it got nothing.
  //
  // Given
  constexpr std::uint32_t msg_forwarded = four_char_code("FWRD");
  constexpr std::uint32_t msg_sent = four_char_code("SENT");
  const auto record = std::make_shared<LooperRecord>();
  const Messenger looper = run_looper(record, {});

  // When
  const auto forward_nothing = looper.forward_message(nullptr);
  const auto forwarded =
      looper.forward_message(std::make_unique<Message>(msg_forwarded));
  const auto sent = looper.forward_message(std::make_unique<Message>(msg_sent));
  const auto without_reply = looper.send_message(Message(msg_ask), nullptr);
  const auto no_time = looper.wait_for_looper_quit(0us);
  ASSERT_TRUE(record->wait_for_entry("looper:" + std::to_string(msg_sent), 1));
  quit_and_wait(looper);
  const auto after_quit =
      looper.forward_message(std::make_unique<Message>(msg_sent));

  // Then
  EXPECT_EQ(forward_nothing.error().code, ErrorCode::invalid_argument);
  EXPECT_TRUE(forwarded.has_value());
  EXPECT_TRUE(sent.has_value());
  EXPECT_EQ(without_reply.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(no_time.error().code, ErrorCode::timed_out);
  EXPECT_EQ(after_quit.error().code, ErrorCode::not_found);
  EXPECT_EQ(record->all_received().front(),
            "looper:" + std::to_string(msg_forwarded));
}

TEST(MessengerTest, ALooperThatWasNotStartedAnswersNothing) {
  // What is tested: Synchronous sends, without and with a time limit, to
  //   a looper that was made on this thread and not started; then the
  //   looper run and the same send.
  // Success criteria: Both sends return not_found at once. Once it runs,
  //   the looper answers (msg_no_reply, it has no handler for the
  //   message).
  // Why it matters: The send without a time limit waited until the
  //   looper was destroyed, for ever on the thread that was to start it
  //   (API consistency analysis 2026-12-16T15-02-14, finding 6).
  //
  // Given
  auto idle = std::make_unique<Looper>("idle");
  const Messenger target(idle.get());

  // When
  Message unanswered;
  const auto without_limit = target.send_message(Message(msg_ask), &unanswered);
  const auto with_limit =
      target.send_message(Message(msg_ask), &unanswered, 5s);
  ASSERT_TRUE(Looper::run(std::move(idle)).has_value());
  Message answered;
  const auto running = target.send_message(Message(msg_ask), &answered, 5s);
  quit_and_wait(target);

  // Then
  ASSERT_FALSE(without_limit.has_value());
  EXPECT_EQ(without_limit.error().code, ErrorCode::not_found);
  ASSERT_FALSE(with_limit.has_value());
  EXPECT_EQ(with_limit.error().code, ErrorCode::not_found);
  EXPECT_TRUE(running.has_value());
  EXPECT_EQ(answered.what, msg_no_reply);
}

TEST(MessengerTest, AReplyAfterTheSenderGaveUpIsRefused) {
  // What is tested: A looper that holds msg_ask until the test lets it
  // go; the test sends msg_ask waiting 1 ms for the reply, then lets the
  // looper reply.
  // Success criteria: The sender gets timed_out; the looper's
  // send_reply() afterwards fails with not_found.
  // Why it matters: A handler cannot know that its sender stopped waiting;
  // the reply must fail visibly instead of landing in a waiter that is
  // gone.
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  std::promise<void> release;
  std::shared_future<void> released = release.get_future().share();
  std::promise<std::optional<ErrorCode>> replied;
  const Messenger looper = run_looper(record, [&](Message& message) {
    if (message.what != msg_ask) {
      return;
    }
    released.wait();
    const auto sent = message.send_reply(Message(msg_answer));
    replied.set_value(sent.has_value() ? std::nullopt
                                       : std::optional(sent.error().code));
  });

  // When
  Message reply;
  const auto waited = looper.send_message(Message(msg_ask), &reply, 1ms);
  release.set_value();
  const std::optional<ErrorCode> late = replied.get_future().get();
  quit_and_wait(looper);

  // Then
  ASSERT_FALSE(waited.has_value());
  EXPECT_EQ(waited.error().code, ErrorCode::timed_out);
  EXPECT_EQ(late, ErrorCode::not_found);
}

TEST(MessengerTest, AReplyThatCouldNotBeSentMayBeSentAgain) {
  // What is tested: A looper gets msg_ask with the reply to go to a second
  // looper that has quit by then; it calls send_reply() twice. Another msg_ask
  // with a second looper that runs is answered twice as well.
  // Success criteria: Both calls fail with not_found, as nobody is there to
  // answer; of the other two the first succeeds and the second is refused
  // with invalid_argument, as answered already.
  // Why it matters: A reply that failed is no answer, and a handler may try
  // again. A looper that quits between the check and the sending counted as
  // answered; that moment cannot be made here, what the caller sees can.
  //
  // Given
  const auto record = std::make_shared<LooperRecord>();
  const auto answered = std::make_shared<LooperRecord>();
  std::promise<void> release;
  std::shared_future<void> released = release.get_future().share();
  std::promise<std::vector<std::optional<ErrorCode>>> replied;
  std::vector<std::optional<ErrorCode>> results;
  const Messenger looper = run_looper(record, [&](Message& message) {
    if (message.what != msg_ask) {
      return;
    }
    released.wait();
    for (int i = 0; i < 2; i++) {
      const auto sent = message.send_reply(Message(msg_answer));
      results.push_back(sent.has_value() ? std::nullopt
                                         : std::optional(sent.error().code));
    }
    if (results.size() == 4) {
      replied.set_value(results);
    }
  });
  const Messenger gone = run_looper(answered, [](Message&) {});
  const Messenger there = run_looper(answered, [](Message&) {});

  // When
  EXPECT_TRUE(looper.send_message(Message(msg_ask), gone).has_value());
  EXPECT_TRUE(looper.send_message(Message(msg_ask), there).has_value());
  quit_and_wait(gone);
  release.set_value();
  const std::vector<std::optional<ErrorCode>> codes =
      replied.get_future().get();
  quit_and_wait(looper);
  quit_and_wait(there);

  // Then
  EXPECT_EQ(codes, (std::vector<std::optional<ErrorCode>>{
                       ErrorCode::not_found, ErrorCode::not_found, std::nullopt,
                       ErrorCode::invalid_argument}));
}

}  // namespace
