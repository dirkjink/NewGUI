/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/messenger.hpp>

#include <future>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>

#include "support/recording_looper.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t kAsk = four_char_code("ASK_");
constexpr std::uint32_t kAnswer = four_char_code("ANSR");

// A running looper whose message_received() runs \a action.
Messenger RunLooper(const std::shared_ptr<LooperRecord>& record,
                    std::function<void(Message&)> action) {
  auto looper = std::make_unique<RecordingLooper>(record);
  looper->action = std::move(action);
  return *Looper::run(std::move(looper));
}

void QuitAndWait(const Messenger& messenger) {
  ASSERT_TRUE(messenger.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(messenger.wait_for_looper_quit(5s).has_value());
}

TEST(MessengerTest, SynchronousSendWaitsForTheReply) {
  // What is tested: send_message() with a reply message, answered by the
  // looper with send_reply(), and not answered at all.
  // Success criteria: The answer arrives with its field and is_reply();
  // inside the handler the message was delivered and its source waiting;
  // an unanswered message gives msg_no_reply when it is destroyed.
  // Why it matters: Haiku's synchronous messaging; B_NO_REPLY keeps a
  // sender from waiting for ever on a handler that ignores the message.
  //
  // Given
  auto record = std::make_shared<LooperRecord>();
  bool delivered = false;
  bool waiting = false;
  const Messenger looper = RunLooper(record, [&](Message& message) {
    if (message.what != kAsk) {
      return;
    }
    delivered = message.was_delivered();
    waiting = message.is_source_waiting();
    Message answer(kAnswer);
    (void)answer.add_int32("value", 42);
    (void)message.send_reply(answer);
  });
  Message reply;
  Message ignored;

  // When
  ASSERT_TRUE(looper.send_message(Message(kAsk), &reply).has_value());
  ASSERT_TRUE(looper.send_message(Message(four_char_code("IGNR")), &ignored)
                  .has_value());
  QuitAndWait(looper);

  // Then
  EXPECT_EQ(reply.what, kAnswer);
  EXPECT_EQ(reply.get_int32("value", 0), 42);
  EXPECT_TRUE(reply.is_reply());
  EXPECT_TRUE(delivered);
  EXPECT_TRUE(waiting);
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
  auto recordA = std::make_shared<LooperRecord>();
  auto recordB = std::make_shared<LooperRecord>();
  std::promise<bool> replied;
  const Messenger a = RunLooper(recordA, [&](Message& message) {
    if (message.what == kAnswer) {
      replied.set_value(message.is_reply());
    }
  });
  bool waiting = true;
  bool rightAddress = false;
  ErrorCode second{};
  const Messenger b = RunLooper(recordB, [&](Message& message) {
    if (message.what != kAsk) {
      return;
    }
    waiting = message.is_source_waiting();
    rightAddress = message.return_address() == a;
    (void)message.send_reply(kAnswer);
    second = message.send_reply(kAnswer).error().code;
  });

  // When
  ASSERT_TRUE(b.send_message(Message(kAsk), a).has_value());
  auto future = replied.get_future();
  ASSERT_EQ(future.wait_for(5s), std::future_status::ready);
  // b first: its second answer must find a still running (else not_found)
  QuitAndWait(b);
  QuitAndWait(a);

  // Then
  EXPECT_TRUE(future.get());
  EXPECT_FALSE(waiting);
  EXPECT_TRUE(rightAddress);
  EXPECT_EQ(second, ErrorCode::invalid_argument);
}

TEST(MessengerTest, WaitingEndsOnTimeoutQuitAndDeadlock) {
  // What is tested: A synchronous send to a busy looper with a timeout, a
  // message still queued when its looper quits, a synchronous send from a
  // looper to itself, and wait_for_looper_quit() with a timeout.
  // Success criteria: timed_out after the timeout; the sender of the
  // message sent around the quit gets msg_no_reply if it was queued, or
  // not_found if the looper had closed already, and never waits for ever;
  // invalid_argument instead of a deadlock; timed_out while the looper
  // still runs.
  // Why it matters: A UI thread must never hang for ever on another
  // thread, nor on itself.
  //
  // Given
  auto record = std::make_shared<LooperRecord>();
  std::promise<void> release;
  std::shared_future<void> released = release.get_future().share();
  ErrorCode self{};
  Messenger looper;
  looper = RunLooper(record, [&](Message& message) {
    if (message.what == 1) {
      released.wait();
    }
    if (message.what == 2) {
      Message reply;
      self = looper.send_message(Message(3), &reply).error().code;
    }
    if (message.what == 4) {
      (void)looper.send_message(msg_quit_requested);
    }
  });

  // When
  Message late;
  ASSERT_TRUE(looper.send_message(1).has_value());
  const ErrorCode timedOut =
      looper.send_message(Message(5), &late, 20ms).error().code;
  const ErrorCode stillRunning = looper.wait_for_looper_quit(10ms).error().code;
  ASSERT_TRUE(looper.send_message(2).has_value());
  ASSERT_TRUE(looper.send_message(4).has_value());
  Message dropped;
  ErrorCode droppedResult{};
  std::thread waiter([&] {
    const auto sent = looper.send_message(Message(6), &dropped, 5s);
    droppedResult = sent.has_value() ? ErrorCode{} : sent.error().code;
  });
  // Mostly the message is queued before the looper goes on; whether it
  // is depends on the scheduler, so both outcomes are accepted below.
  std::this_thread::sleep_for(10ms);
  release.set_value();
  waiter.join();
  ASSERT_TRUE(looper.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(timedOut, ErrorCode::timed_out);
  EXPECT_EQ(stillRunning, ErrorCode::timed_out);
  EXPECT_EQ(self, ErrorCode::invalid_argument);
  if (droppedResult == ErrorCode{}) {
    EXPECT_EQ(dropped.what, msg_no_reply);
  } else {
    EXPECT_EQ(droppedResult, ErrorCode::not_found);
  }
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
  auto record = std::make_shared<LooperRecord>();
  std::unique_ptr<Message> kept;
  bool copyDelivered = true;
  ErrorCode copyReply{};
  auto owned = std::make_unique<RecordingLooper>(record);
  RecordingLooper* looperObject = owned.get();
  owned->action = [&](Message& message) {
    if (message.what == kAsk) {
      // The copy is under test.
      // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
      const Message copy = message;
      copyDelivered = copy.was_delivered();
      Message writable = copy;
      copyReply = writable.send_reply(kAnswer).error().code;
      kept = looperObject->detach_current_message();
    } else if (message.what == 2 && kept != nullptr) {
      (void)kept->send_reply(kAnswer);
    }
  };
  const Messenger looper = *Looper::run(std::move(owned));
  Message reply;

  // When
  std::thread asker([&] { (void)looper.send_message(Message(kAsk), &reply); });
  ASSERT_TRUE(record->WaitFor(1));
  ASSERT_TRUE(looper.send_message(2).has_value());
  asker.join();
  QuitAndWait(looper);
  Message unsent(kAsk);

  // Then
  EXPECT_FALSE(copyDelivered);
  EXPECT_EQ(copyReply, ErrorCode::not_found);
  EXPECT_EQ(reply.what, kAnswer);
  EXPECT_EQ(unsent.send_reply(kAnswer).error().code, ErrorCode::not_found);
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
  auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<RecordingLooper>(record);
  RecordingHandler handler("handler", record);
  owned->add_handler(&handler);
  const Messenger toHandler(&handler);
  const Messenger toPreferred(nullptr, owned.get());
  const Messenger looper = *Looper::run(std::move(owned));
  const Handler freeHandler("free");

  // When / Then
  EXPECT_FALSE(Messenger().is_valid());
  EXPECT_EQ(Messenger().send_message(1).error().code, ErrorCode::not_found);
  EXPECT_FALSE(Messenger(&freeHandler).is_valid());
  EXPECT_TRUE(toHandler.is_valid());
  EXPECT_TRUE(toHandler.is_target_local());
  EXPECT_TRUE(toHandler == Messenger(toHandler));
  EXPECT_FALSE(toHandler == looper);
  EXPECT_FALSE(toPreferred == looper);
  QuitAndWait(looper);
  EXPECT_FALSE(toHandler.is_valid());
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
  auto record = std::make_shared<LooperRecord>();
  auto first = std::make_unique<RecordingLooper>(record);
  auto second = std::make_unique<RecordingLooper>(record);
  RecordingHandler handler("handler", record);
  first->add_handler(&handler);
  const Handler freeHandler("free");
  Messenger messenger(nullptr, second.get());

  // When
  const auto toHandler = messenger.set_to(&handler);
  const bool handlerTargeted = messenger == Messenger(&handler);
  const auto toPreferred = messenger.set_to(nullptr, second.get());
  const bool preferredTargeted = messenger == Messenger(nullptr, second.get());
  const auto mismatched = messenger.set_to(&handler, second.get());
  const bool validAfterMismatch = messenger.is_valid();
  (void)messenger.set_to(&handler);
  const auto free = messenger.set_to(&freeHandler);
  const bool validAfterFree = messenger.is_valid();
  (void)messenger.set_to(&handler);
  const auto nothing = messenger.set_to(nullptr);
  const Messenger firstLooper = *Looper::run(std::move(first));
  const Messenger secondLooper = *Looper::run(std::move(second));

  // Then
  EXPECT_TRUE(toHandler.has_value());
  EXPECT_TRUE(handlerTargeted);
  EXPECT_TRUE(toPreferred.has_value());
  EXPECT_TRUE(preferredTargeted);
  ASSERT_FALSE(mismatched.has_value());
  EXPECT_EQ(mismatched.error().code, ErrorCode::invalid_argument);
  EXPECT_FALSE(validAfterMismatch);
  ASSERT_FALSE(free.has_value());
  EXPECT_EQ(free.error().code, ErrorCode::invalid_argument);
  EXPECT_FALSE(validAfterFree);
  ASSERT_FALSE(nothing.has_value());
  EXPECT_EQ(nothing.error().code, ErrorCode::invalid_argument);
  EXPECT_FALSE(messenger.is_valid());
  QuitAndWait(firstLooper);
  QuitAndWait(secondLooper);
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
  auto record = std::make_shared<LooperRecord>();
  const Messenger looper = RunLooper(record, [&](Message& message) {
    if (message.what == kAsk) {
      (void)message.send_reply(Message(kAnswer));
    }
  });
  Message request(kAsk);
  (void)request.add_string("question", "why");
  Message reply;

  // When
  ASSERT_TRUE(looper.send_message(request, &reply).has_value());
  QuitAndWait(looper);

  // Then
  ASSERT_NE(reply.previous(), nullptr);
  EXPECT_EQ(reply.previous()->what, kAsk);
  EXPECT_EQ(reply.previous()->get_string("question", ""), "why");
  EXPECT_EQ(reply.count_names(TypeCode::any), 0);
  EXPECT_EQ(request.previous(), nullptr);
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
  auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<RecordingLooper>(record);
  RecordingHandler handler("handler", record);
  owned->add_handler(&handler);
  const Messenger toHandler(&handler);
  const Messenger looper = *Looper::run(std::move(owned));

  // When
  std::unordered_set<Messenger> set = {looper, Messenger(looper), toHandler,
                                       Messenger()};
  const std::size_t before = looper.hash_value();
  QuitAndWait(looper);
  const std::size_t after = looper.hash_value();

  // Then
  EXPECT_EQ(set.size(), 3u);
  EXPECT_EQ(looper.hash_value(), Messenger(looper).hash_value());
  EXPECT_EQ(before, after);
  EXPECT_EQ(set.count(looper), 1u);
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
  auto record = std::make_shared<LooperRecord>();
  std::promise<void> entered;
  std::promise<void> release;
  std::shared_future<void> released = release.get_future().share();
  auto owned = std::make_unique<RecordingLooper>(record);
  Looper* raw = owned.get();
  owned->action = [&](Message& message) {
    if (message.what == kAsk) {
      entered.set_value();
      released.wait();
    }
  };
  const Messenger looper = *Looper::run(std::move(owned));

  // When
  ASSERT_TRUE(looper.send_message(kAsk).has_value());
  entered.get_future().wait();
  const bool alone = raw->is_message_waiting();
  ASSERT_TRUE(looper.send_message(kAnswer).has_value());
  const bool second = raw->is_message_waiting();
  release.set_value();
  Message done;
  ASSERT_TRUE(
      looper.send_message(Message(four_char_code("DONE")), &done).has_value());
  const bool afterwards = raw->is_message_waiting();
  QuitAndWait(looper);

  // Then
  EXPECT_FALSE(alone);
  EXPECT_TRUE(second);
  EXPECT_FALSE(afterwards);
}

}  // namespace
