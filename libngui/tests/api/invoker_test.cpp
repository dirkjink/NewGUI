/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/recording_looper.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/invoker.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

TEST(InvokerTest, InvokeSendsItsMessageToItsTarget) {
  // What is tested: An invoker with message 10 aimed at a handler, a
  // reply handler (set as a handler, then as a messenger, API consistency
  // analysis 2026-12-16T15-02-14, finding 62), invoke() without and with an
  // explicit message, and an invoker without a message.
  // Success criteria: invoke() sends a copy of its own message, or the
  // given one; the reply of the target reaches the reply handler; without
  // a message invoke() fails with invalid_argument; command() is what of
  // the message, 0 without one.
  // Why it matters: Every control and menu item is an invoker;
  // the message must stay with the invoker so that it can be sent again.
  //
  // Given
  auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<RecordingLooper>(record);
  RecordingHandler target("target", record);
  RecordingHandler replies("replies", record);
  target.action = [](Message& message) {
    if (message.what == 10) {
      (void)message.send_reply(11);
    }
  };
  owned->add_handler(&target);
  owned->add_handler(&replies);
  Invoker invoker(std::make_unique<Message>(10), Messenger());
  ASSERT_TRUE(invoker.set_target(&target).has_value());
  invoker.set_handler_for_reply(&replies);
  const bool reply_target = invoker.handler_for_reply() == Messenger(&replies);
  invoker.set_handler_for_reply(Messenger());
  const bool no_reply_target = !invoker.handler_for_reply().is_valid();
  invoker.set_handler_for_reply(Messenger(&replies));
  const Messenger looper = *Looper::run(std::move(owned));
  Invoker empty;

  // When
  ASSERT_TRUE(invoker.invoke().has_value());
  ASSERT_TRUE(invoker.invoke().has_value());
  const Message other(12);
  ASSERT_TRUE(invoker.invoke(&other).has_value());
  ASSERT_TRUE(record->wait_for(5));
  ASSERT_TRUE(looper.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(looper.wait_for_looper_quit(5s).has_value());

  // Then
  const std::vector<std::string> received = record->all_received();
  EXPECT_EQ(std::count(received.begin(), received.end(), "target:10"), 2);
  EXPECT_EQ(std::count(received.begin(), received.end(), "replies:11"), 2);
  EXPECT_EQ(std::count(received.begin(), received.end(), "target:12"), 1);
  EXPECT_EQ(invoker.command(), 10U);
  ASSERT_NE(invoker.message(), nullptr);
  EXPECT_TRUE(invoker.is_target_local());
  EXPECT_TRUE(reply_target);
  EXPECT_TRUE(no_reply_target);
  EXPECT_EQ(empty.invoke().error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(empty.command(), 0U);
}

TEST(InvokerTest, ATargetInAnotherLooperIsRefused) {
  // What is tested: set_target() and the Messenger constructor with a
  //   handler and a looper the handler is not in, and with a handler in no
  //   looper; set_target() with the handler alone.
  // Success criteria: With another looper, set_target() returns
  //   invalid_argument and leaves the target invalid, and the constructor
  //   makes an invalid messenger; a handler in no looper is invalid_argument
  //   too; the handler alone in its looper is a valid target.
  // Why it matters: The constructor targeted the handler's own looper and
  //   ignored the one given, and set_target() returned nothing, while
  //   Messenger::set_to() refused the same pair (ADR-138).
  //
  // Given
  Looper first("first");
  const Looper second("second");
  Handler handler("handler");
  const Handler loose("loose");
  first.add_handler(&handler);
  Invoker invoker;

  // When
  const Messenger mismatched(&handler, &second);
  const auto refused = invoker.set_target(&handler, &second);
  const bool invalid_after_refusal = !invoker.messenger().is_valid();
  const auto unattached = invoker.set_target(&loose);
  const auto accepted = invoker.set_target(&handler);

  // Then
  EXPECT_FALSE(mismatched.is_valid());
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::invalid_argument);
  EXPECT_TRUE(invalid_after_refusal);
  ASSERT_FALSE(unattached.has_value());
  EXPECT_EQ(unattached.error().code, ErrorCode::invalid_argument);
  EXPECT_TRUE(accepted.has_value());
  EXPECT_TRUE(invoker.messenger().is_valid());
  EXPECT_EQ(invoker.messenger(), Messenger(&handler));
  (void)first.remove_handler(&handler);
}

}  // namespace
