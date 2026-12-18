/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/handler.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/message_filter.hpp>
#include <libngui/messenger.hpp>
#include <libngui/property_info.hpp>

namespace {

using namespace ngui;
using namespace std::chrono_literals;

// A handler that takes every property as its own but handles none: what
// it resolves goes on to Handler::message_received().
class Accepting : public Handler {
 public:
  Accepting() : Handler("accepting") {}

  Handler* resolve_specifier(Message* /*message*/, std::int32_t /*index*/,
                             const Message& /*specifier*/,
                             std::uint32_t /*form*/,
                             std::string_view /*property*/) override {
    return this;
  }
};

// A looper with an Accepting handler at index 0, which it owns.
class AcceptingLooper : public Looper {
 public:
  AcceptingLooper() : Looper("accepting looper") { add_handler(&handler_); }
  ~AcceptingLooper() override { (void)remove_handler(&handler_); }
  AcceptingLooper(const AcceptingLooper&) = delete;
  AcceptingLooper& operator=(const AcceptingLooper&) = delete;
  AcceptingLooper(AcceptingLooper&&) = delete;
  AcceptingLooper& operator=(AcceptingLooper&&) = delete;

 private:
  Accepting handler_;
};

// The reply to \a message sent to \a looper, waited for.
Message ask(const Messenger& looper, const Message& message) {
  Message reply;
  EXPECT_TRUE(looper.send_message(message, &reply, 5s).has_value());
  return reply;
}

TEST(HandlerTest, ScriptingMessagesNobodyHandlesAreAnswered) {
  // What is tested: Sent to a running looper and waited for: the five
  // scripting commands other than msg_get_property without specifiers; a
  // msg_get_property for the property "Other" of the handler at index 1,
  // which takes the property but does not handle it; a msg_get_property
  // whose specifier names no property.
  // Success criteria: Each reply's scripting_result() is
  // bad_script_syntax; the first six are msg_message_not_understood, the
  // one for the specifier without a property is a msg_reply with "error",
  // as Haiku's BLooper answers a specifier it cannot read.
  // Why it matters: A scripting sender (ngui-hey, remote control) waits
  // for its reply; a message that reaches the end of the handler chain
  // must answer, not leave the sender waiting until its timeout.
  //
  // Given
  const Messenger looper = *Looper::run(std::make_unique<AcceptingLooper>());
  Message other(msg_get_property);
  (void)other.add_specifier("Other");
  (void)other.add_specifier("Handler", 1);
  Message nameless(msg_get_property);
  (void)nameless.add_specifier(Message(direct_specifier));

  // When
  std::vector<Message> replies;
  for (const std::uint32_t command :
       {msg_set_property, msg_create_property, msg_delete_property,
        msg_count_properties, msg_execute_property}) {
    replies.push_back(ask(looper, Message(command)));
  }
  replies.push_back(ask(looper, other));
  replies.push_back(ask(looper, nameless));
  ASSERT_TRUE(looper.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(looper.wait_for_looper_quit(5s).has_value());

  // Then
  ASSERT_EQ(replies.size(), 7U);
  for (const Message& reply : replies) {
    EXPECT_EQ(scripting_result(reply).error().code,
              ErrorCode::bad_script_syntax)
        << reply.to_string();
  }
  for (std::size_t i = 0; i < 6; i++) {
    EXPECT_EQ(replies[i].what, msg_message_not_understood);
  }
  EXPECT_EQ(replies[6].what, msg_reply);
}

TEST(HandlerTest, HandlersKeepTheirNameFiltersAndLooper) {
  // What is tested: set_name(); add_filter() of nullptr and of a filter,
  // filter_list(), remove_filter() of a filter it does not have and of its
  // own; a handler destroyed while it is in a looper;
  // get_supported_suites() of a handler and of a looper with nullptr and
  // with messages whose "suites" or "messages" field has another type.
  // Success criteria: The name changes; nullptr is not added; the filter
  // is listed, a stranger is not removed, its own comes back without a
  // looper; the destroyed handler has left the looper; the suites fail
  // with invalid_argument for nullptr and with the error of the field of
  // the wrong type otherwise.
  // Why it matters: Haiku code renames handlers and destroys them without
  // removing them first; a looper keeping a destroyed handler would
  // dispatch to freed memory.
  //
  // Given
  Handler handler("before");
  Looper looper("looper");
  MessageFilter stranger;
  Message suites_taken;
  (void)suites_taken.add_int32("suites", 1);
  Message messages_taken;
  (void)messages_taken.add_int32("messages", 1);
  Message looper_messages_taken;
  (void)looper_messages_taken.add_int32("messages", 1);

  // When
  handler.set_name("after");
  MessageFilter* const no_filter = handler.add_filter(nullptr);
  MessageFilter* const filter =
      handler.add_filter(std::make_unique<MessageFilter>());
  const std::vector<MessageFilter*> listed = handler.filter_list();
  const std::unique_ptr<MessageFilter> not_ours =
      handler.remove_filter(&stranger);
  const std::unique_ptr<MessageFilter> ours = handler.remove_filter(filter);
  {
    Handler passing("passing");
    looper.add_handler(&passing);
  }
  const auto handler_without = handler.get_supported_suites(nullptr);
  const auto handler_suites = handler.get_supported_suites(&suites_taken);
  const auto handler_messages = handler.get_supported_suites(&messages_taken);
  const auto looper_suites = looper.get_supported_suites(&suites_taken);
  const auto looper_messages =
      looper.get_supported_suites(&looper_messages_taken);

  // Then
  EXPECT_EQ(handler.name(), "after");
  EXPECT_EQ(no_filter, nullptr);
  EXPECT_EQ(listed, std::vector<MessageFilter*>{filter});
  EXPECT_EQ(not_ours, nullptr);
  ASSERT_NE(ours, nullptr);
  EXPECT_EQ(ours->looper(), nullptr);
  EXPECT_TRUE(handler.filter_list().empty());
  EXPECT_EQ(looper.count_handlers(), 1);
  EXPECT_EQ(handler_without.error().code, ErrorCode::invalid_argument);
  EXPECT_FALSE(handler_suites.has_value());
  EXPECT_FALSE(handler_messages.has_value());
  EXPECT_FALSE(looper_suites.has_value());
  EXPECT_FALSE(looper_messages.has_value());
}

}  // namespace
