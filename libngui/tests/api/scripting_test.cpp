/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/handler.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/property_info.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <expected>
#include <limits>
#include <memory>
#include <vector>

namespace {

using namespace ngui;
using namespace std::chrono_literals;

// A handler with a property of its own, "Value", an int32 to get and set
// (as an application adds properties, specification 20.7).
class Counter : public Handler {
 public:
  Counter() : Handler("counter") {}

  Handler* resolve_specifier(Message* message, std::int32_t index,
                             const Message& specifier, std::uint32_t form,
                             std::string_view property) override {
    if (PropertyInfo(properties).find_match(*message, index, form, property) >=
        0) {
      return this;
    }
    return Handler::resolve_specifier(message, index, specifier, form,
                                      property);
  }

  std::expected<void, Error> get_supported_suites(Message* data) override {
    (void)data->add_string("suites", "suite/x-vnd.test-counter");
    (void)data->add_message("messages", PropertyInfo(properties).to_message());
    return Handler::get_supported_suites(data);
  }

  void message_received(Message* message) override {
    const auto specifier = message->get_current_specifier();
    if (specifier.has_value() && specifier->property == "Value") {
      Message reply(msg_reply);
      if (message->what == msg_set_property) {
        value_ = message->get_int32("data", value_);
      } else {
        (void)reply.add_int32("result", value_);
      }
      (void)reply.add_int32("error", 0);
      (void)message->send_reply(reply);
      return;
    }
    Handler::message_received(message);
  }

 private:
  static inline const std::vector<PropertyInfoEntry> properties = {
      {.name = "Value",
       .commands = {msg_get_property, msg_set_property},
       .specifiers = {direct_specifier},
       .usage = "The count.",
       .extra_data = 0,
       .types = {TypeCode::int32}},
  };

  std::int32_t value_ = 0;
};

// A looper with the counter as its second handler (index 1).
class CounterLooper : public Looper {
 public:
  CounterLooper() : Looper("counters") { add_handler(&counter_); }

  ~CounterLooper() override { (void)remove_handler(&counter_); }
  CounterLooper(const CounterLooper&) = delete;
  CounterLooper& operator=(const CounterLooper&) = delete;
  CounterLooper(CounterLooper&&) = delete;
  CounterLooper& operator=(CounterLooper&&) = delete;

 private:
  Counter counter_;
};

// \a message sent to \a target, the reply.
Message ask(const Messenger& target, const Message& message) {
  Message reply;
  EXPECT_TRUE(target.send_message(message, &reply, 5s).has_value());
  return reply;
}

TEST(ScriptingTest, SpecifiersAreAddedAndPopped) {
  // What is tested: add_specifier() of each kind, a specifier of the
  // application's, set_current_specifier(), and the message flattened and
  // read back; get_current_specifier() and pop_specifier() before delivery.
  // Success criteria: Each specifier is a message in "specifiers" with
  // its form as what, "property", and "index", "range" or "name"; the
  // last one added is current. Undelivered, get_current_specifier() is
  // bad_script_syntax and pop_specifier() too (Haiku: B_BAD_VALUE; ADR-138). An
  // empty property and a negative range are refused. Read back from flatten()
  // the message has its specifiers with the last current.
  // Why it matters: A scripting message names its property with a chain
  // of specifiers ("Value of View volume of Window Settings"), resolved
  // from the last added to the first (specification 20.7).
  //
  // Given
  Message message(msg_get_property);
  Message custom(specifiers_end + 1);
  (void)custom.add_string("property", "Mine");

  // When
  const auto direct = message.add_specifier("Value");
  const auto indexed = message.add_specifier("View", 2);
  const auto range = message.add_specifier("Item", 1, 3);
  const auto named = message.add_specifier("Window", "Settings");
  const auto own = message.add_specifier(custom);
  const auto empty = message.add_specifier("");
  const auto negative = message.add_specifier("Item", 0, -1);
  const auto flattened = message.flatten();
  const auto read_back = Message::from_flattened(*flattened);

  // Then
  EXPECT_TRUE(direct && indexed && range && named && own);
  EXPECT_EQ(empty.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(negative.error().code, ErrorCode::invalid_argument);
  EXPECT_TRUE(message.has_specifiers());
  EXPECT_EQ(message.current_specifier_index(), 4);
  const auto window = message.find_message("specifiers", 3);
  ASSERT_TRUE(window.has_value());
  EXPECT_EQ(window->what, name_specifier);
  EXPECT_EQ(window->get_string("property", ""), "Window");
  EXPECT_EQ(window->get_string("name", ""), "Settings");
  const auto items = message.find_message("specifiers", 2);
  EXPECT_EQ(items->what, range_specifier);
  EXPECT_EQ(items->get_int32("range", 0), 3);
  EXPECT_EQ(message.get_current_specifier().error().code,
            ErrorCode::bad_script_syntax);
  EXPECT_EQ(message.pop_specifier().error().code, ErrorCode::bad_script_syntax);
  EXPECT_TRUE(message.set_current_specifier(1).has_value());
  EXPECT_EQ(message.current_specifier_index(), 1);
  EXPECT_EQ(message.set_current_specifier(5).error().code,
            ErrorCode::out_of_range);
  ASSERT_TRUE(read_back.has_value());
  EXPECT_EQ(read_back->current_specifier_index(), 4);
  EXPECT_EQ(*read_back, message);
  EXPECT_FALSE(Message(msg_get_property).has_specifiers());
}

TEST(ScriptingTest, PropertyTablesMatchLikeHaikus) {
  // What is tested: PropertyInfo::find_match() over a table with a
  // property that leads on (no commands), one with commands and forms,
  // the table as a message and its number of entries.
  // Success criteria: An entry without commands matches any command but
  // only for a specifier that is not the last one (index 1), an entry
  // with commands only the last one (index 0) and only its commands; the
  // forms must fit; the first match wins and gives its extra data. The
  // message has one "property" per entry with its name, commands, forms
  // and usage; count_properties() is 2.
  // Why it matters: These are Haiku's FindCommand() and FindSpecifier();
  // ported handlers rely on exactly them to tell "View 2 (of …)" from
  // "Value (of View 2)".
  //
  // Given
  const std::vector<PropertyInfoEntry> table = {
      {.name = "View",
       .commands = {},
       .specifiers = {index_specifier, name_specifier},
       .usage = "A child view.",
       .extra_data = 10,
       .types = {}},
      {.name = "Value",
       .commands = {msg_get_property, msg_set_property},
       .specifiers = {direct_specifier},
       .usage = "The value.",
       .extra_data = 20,
       .types = {TypeCode::int32}},
  };
  const PropertyInfo properties(table);
  const Message get(msg_get_property);
  const Message execute(msg_execute_property);
  std::uint32_t data = 0;

  // When / Then
  EXPECT_EQ(properties.find_match(get, 1, index_specifier, "View", &data), 0);
  EXPECT_EQ(data, 10U);
  EXPECT_EQ(properties.find_match(get, 0, index_specifier, "View"), 0);
  EXPECT_EQ(properties.find_match(get, 1, direct_specifier, "View"), -1);
  EXPECT_EQ(properties.find_match(get, 0, direct_specifier, "Value", &data), 1);
  EXPECT_EQ(data, 20U);
  EXPECT_EQ(properties.find_match(get, 1, direct_specifier, "Value"), -1);
  EXPECT_EQ(properties.find_match(execute, 0, direct_specifier, "Value"), -1);
  EXPECT_EQ(properties.find_match(get, 0, direct_specifier, "Missing"), -1);
  const Message described = properties.to_message();
  const auto second = described.find_message("property", 1);
  ASSERT_TRUE(second.has_value());
  EXPECT_EQ(second->get_string("name", ""), "Value");
  EXPECT_EQ(second->get_uint32("commands", 0), msg_get_property);
  EXPECT_EQ(second->get_string("usage", ""), "The value.");
  EXPECT_EQ(properties.count_properties(), 2);
}

TEST(ScriptingTest, LoopersAndHandlersAnswerScripting) {
  // What is tested: Scripting messages to a running looper with a
  // handler "counter" of its own property "Value": get and set "Value of
  // Handler 1"; get "InternalName" of the same handler; count "Handler";
  // "Suites" and msg_get_supported_suites; a property nobody has; a handler
  // index out of range; msg_get_property without specifiers.
  // Success criteria: The looper resolves "Handler 1" to the counter,
  // which sets and returns its value (error 0); its name is "counter";
  // the looper has 2 handlers and reports the suites of looper and
  // handler, the counter its own too. A missing property is
  // msg_message_not_understood with bad_script_syntax, a bad index out_of_range
  // (scripting_result()); msg_get_property without specifiers is not
  // understood either (Haiku answers it with the handler's messenger,
  // which NewGUI leaves out).
  // Why it matters: This is Haiku's scripting protocol (specification
  // 20.7): what the remote control and the hey tool speak, and how
  // applications add properties of their own.
  //
  // Given
  const Messenger looper = *Looper::run(std::make_unique<CounterLooper>());
  Message set(msg_set_property);
  (void)set.add_int32("data", 42);
  (void)set.add_specifier("Value");
  (void)set.add_specifier("Handler", 1);
  Message get(msg_get_property);
  (void)get.add_specifier("Value");
  (void)get.add_specifier("Handler", 1);
  Message name(msg_get_property);
  (void)name.add_specifier("InternalName");
  (void)name.add_specifier("Handler", 1);
  Message count(msg_count_properties);
  (void)count.add_specifier("Handler");
  Message suites(msg_get_property);
  (void)suites.add_specifier("Suites");
  Message counter_suites(msg_get_supported_suites);
  (void)counter_suites.add_specifier("Handler", 1);
  Message missing(msg_get_property);
  (void)missing.add_specifier("Colour");  // codespell:ignore colour
  Message out_of_range(msg_get_property);
  (void)out_of_range.add_specifier("Value");
  (void)out_of_range.add_specifier("Handler", 7);

  // When
  const Message set_reply = ask(looper, set);
  const Message get_reply = ask(looper, get);
  const Message name_reply = ask(looper, name);
  const Message count_reply = ask(looper, count);
  const Message suites_reply = ask(looper, suites);
  const Message counter_reply = ask(looper, counter_suites);
  const Message missing_reply = ask(looper, missing);
  const Message range_reply = ask(looper, out_of_range);
  const Message plain_reply = ask(looper, Message(msg_get_property));
  (void)looper.send_message(msg_quit_requested);
  EXPECT_TRUE(looper.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_TRUE(scripting_result(set_reply).has_value());
  EXPECT_EQ(get_reply.get_int32("result", 0), 42);
  EXPECT_EQ(name_reply.get_string("result", ""), "counter");
  EXPECT_EQ(count_reply.get_int32("result", 0), 2);
  EXPECT_EQ(suites_reply.get_string("suites", ""), "suite/vnd.Be-looper");
  EXPECT_EQ(suites_reply.find_string("suites", 1).value_or(""),
            "suite/vnd.Be-handler");
  EXPECT_EQ(counter_reply.get_string("suites", ""), "suite/x-vnd.test-counter");
  EXPECT_EQ(missing_reply.what, msg_message_not_understood);
  EXPECT_EQ(scripting_result(missing_reply).error().code,
            ErrorCode::bad_script_syntax);
  EXPECT_EQ(scripting_result(range_reply).error().code,
            ErrorCode::out_of_range);
  EXPECT_FALSE(scripting_result(plain_reply).has_value())
      << plain_reply.to_string();
}

TEST(ScriptingTest, AReverseIndexCountsHandlersFromTheEnd) {
  // What is tested: "InternalName" of "Handler" with a reverse index of 1,
  // and with the reverse indices -1 and INT32_MIN, on a looper with two
  // handlers.
  // Success criteria: Reverse index 1 names the counter, the last
  // handler; the negative ones are out_of_range.
  // Why it matters: hey and remote clients send any index; counting from
  // the end must not overflow (it is undefined behavior) for the most
  // negative one.
  //
  // Given
  const Messenger looper = *Looper::run(std::make_unique<CounterLooper>());
  const auto reverse = [](std::int32_t index) {
    Message specifier(reverse_index_specifier);
    (void)specifier.add_string("property", "Handler");
    (void)specifier.add_int32("index", index);
    Message name(msg_get_property);
    (void)name.add_specifier("InternalName");
    (void)name.add_specifier(specifier);
    return name;
  };

  // When
  const Message last_reply = ask(looper, reverse(1));
  const Message minus_one_reply = ask(looper, reverse(-1));
  const Message lowest_reply =
      ask(looper, reverse(std::numeric_limits<std::int32_t>::min()));
  (void)looper.send_message(msg_quit_requested);
  EXPECT_TRUE(looper.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(last_reply.get_string("result", ""), "counter");
  EXPECT_EQ(scripting_result(minus_one_reply).error().code,
            ErrorCode::out_of_range);
  EXPECT_EQ(scripting_result(lowest_reply).error().code,
            ErrorCode::out_of_range);
}

TEST(ScriptingTest, PropertyTablesNameTheirValues) {
  // What is tested: A PropertyInfo with a property and two named values,
  // a command and a type code; its values and the table as a message.
  // Success criteria: values() gives both in order and count_values() is 2;
  // the message has a "value" for each with name, value, kind (0 command,
  // 1 type code), usage and extra data; one without values has none.
  // Why it matters: Haiku's handlers describe the commands and types of
  // their suites with value_info; hey's help shows them.
  //
  // Given
  const std::vector<PropertyInfoEntry> table = {
      {.name = "Value",
       .commands = {msg_get_property},
       .specifiers = {direct_specifier},
       .usage = "The value.",
       .extra_data = 0,
       .types = {TypeCode::int32}},
  };
  const std::vector<PropertyValue> values = {
      {.name = "Invoke",
       .value = 0x494e564bU,
       .kind = PropertyValueKind::command,
       .usage = "Invokes it.",
       .extra_data = 7},
      {.name = "Int32",
       .value = static_cast<std::uint32_t>(TypeCode::int32),
       .kind = PropertyValueKind::type_code,
       .usage = "A number.",
       .extra_data = 0},
  };

  // When
  const PropertyInfo properties(table, values);
  const Message described = properties.to_message();
  const Message plain = PropertyInfo(table).to_message();

  // Then
  ASSERT_EQ(properties.count_values(), 2);
  EXPECT_EQ(properties.values()[0].name, "Invoke");
  EXPECT_EQ(properties.values()[1].kind, PropertyValueKind::type_code);
  const auto first = described.find_message("value", 0);
  const auto second = described.find_message("value", 1);
  ASSERT_TRUE(first.has_value());
  ASSERT_TRUE(second.has_value());
  EXPECT_EQ(first->get_string("name", ""), "Invoke");
  EXPECT_EQ(first->get_uint32("value", 0), 0x494e564bU);
  EXPECT_EQ(first->get_int32("kind", -1), 0);
  EXPECT_EQ(first->get_string("usage", ""), "Invokes it.");
  EXPECT_EQ(first->get_uint32("extra", 0), 7U);
  EXPECT_EQ(second->get_int32("kind", -1), 1);
  EXPECT_FALSE(plain.find_message("value", 0).has_value());
}

}  // namespace
