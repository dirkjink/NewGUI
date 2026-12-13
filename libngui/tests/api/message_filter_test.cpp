/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/message_filter.hpp>
#include <libngui/messenger.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/looper.hpp>

#include "support/recording_looper.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_marker = 99;
constexpr std::uint32_t msg_tick = 7;

TEST(MessageFilterTest, FiltersSkipAndRedirect) {
  // What is tested: A looper with a common filter that skips command 1,
  // a filter on handler "a" that redirects command 2 to handler "b", a
  // filter on "b" that skips command 3, and a subclass filter on the
  // looper counting what passes.
  // Success criteria: 1 reaches nobody; 2 sent to "a" arrives at "b"; 3
  // sent to "b" is skipped, sent to "a" arrives at "a"; the common filter
  // sees every message first; looper() of a filter is its owner's looper.
  // Why it matters: Filters are how windows implement shortcuts and how
  // controls intercept keys (G9, W2); their order and redirection follow
  // Haiku's _TopLevelFilter().
  //
  // Given
  auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<RecordingLooper>(record);
  RecordingLooper* looper = owned.get();
  RecordingHandler a("a", record);
  RecordingHandler b("b", record);
  looper->add_handler(&a);
  looper->add_handler(&b);
  std::vector<std::uint32_t> seen_by_common;
  MessageFilter* common =
      looper->add_common_filter(std::make_unique<MessageFilter>(
          std::nullopt, [&](Message* message, Handler**, MessageFilter*) {
            seen_by_common.push_back(message->what);
            return message->what == 1 ? FilterResult::skip
                                      : FilterResult::dispatch;
          }));
  a.add_filter(std::make_unique<MessageFilter>(
      2U, [&](Message*, Handler** target, MessageFilter*) {
        *target = &b;
        return FilterResult::dispatch;
      }));
  MessageFilter* skip_on_b = b.add_filter(std::make_unique<MessageFilter>(
      3U,
      [](Message*, Handler**, MessageFilter*) { return FilterResult::skip; }));
  const Messenger to_a(&a);
  const Messenger to_b(&b);
  EXPECT_EQ(common->looper(), looper);
  EXPECT_EQ(skip_on_b->looper(), looper);
  EXPECT_EQ(b.filter_list(), (std::vector<MessageFilter*>{skip_on_b}));

  // When
  const Messenger messenger = *Looper::run(std::move(owned));
  for (const auto& [target, command] :
       std::vector<std::pair<Messenger, std::uint32_t>>{
           {to_a, 1},
           {to_a, 2},
           {to_b, 3},
           {to_a, 3},
           {messenger, msg_marker}}) {
    ASSERT_TRUE(target.send_message(command).has_value());
  }
  ASSERT_TRUE(record->wait_for(3));
  ASSERT_TRUE(messenger.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(messenger.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(record->all_received(),
            (std::vector<std::string>{"b:2", "a:3",
                                      "looper:" + std::to_string(msg_marker)}));
  EXPECT_EQ(seen_by_common, (std::vector<std::uint32_t>{1, 2, 3, 3, msg_marker,
                                                        msg_quit_requested}));
}

TEST(MessageFilterTest, FiltersMayChangeTheirListWhileTheyRun) {
  // What is tested: A looper with two common filters: the first, on the
  // first message, adds 100 counting filters behind the others (the list
  // grows past its capacity) and removes itself; the second counts. Two
  // messages, then a marker.
  // Success criteria: Dispatching survives the changes. As in Haiku's
  // filter loop by index, the filters added during the first message see
  // it and the second one; the second filter, which moved into the place
  // of the removed one, misses the first message and sees the second;
  // the removed filter runs once.
  // Why it matters: One-shot filters that remove themselves, and filters
  // that install others, are common in Haiku's programs; changing the
  // list under a running iteration was undefined behavior.
  //
  // Given
  constexpr int added = 100;
  auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<RecordingLooper>(record);
  RecordingLooper* looper = owned.get();
  int one_shot_calls = 0;
  int second_calls = 0;
  std::vector<int> added_calls(added, 0);
  std::unique_ptr<MessageFilter> removed;
  const auto counter = [](int& calls) {
    return [&calls](Message* message, Handler**, MessageFilter*) {
      if (message->what == msg_tick) {
        calls++;
      }
      return FilterResult::dispatch;
    };
  };
  looper->add_common_filter(std::make_unique<MessageFilter>(
      msg_tick, [&](Message*, Handler**, MessageFilter* filter) {
        one_shot_calls++;
        Looper* own = filter->looper();
        for (int& calls : added_calls) {
          own->add_common_filter(
              std::make_unique<MessageFilter>(std::nullopt, counter(calls)));
        }
        // kept, so that the running filter is not destroyed
        removed = own->remove_common_filter(filter);
        return FilterResult::dispatch;
      }));
  looper->add_common_filter(
      std::make_unique<MessageFilter>(std::nullopt, counter(second_calls)));

  // When
  const Messenger messenger = *Looper::run(std::move(owned));
  ASSERT_TRUE(messenger.send_message(msg_tick).has_value());
  ASSERT_TRUE(messenger.send_message(msg_tick).has_value());
  ASSERT_TRUE(messenger.send_message(msg_marker).has_value());
  ASSERT_TRUE(
      record->wait_for_entry("looper:" + std::to_string(msg_marker), 1));
  ASSERT_TRUE(messenger.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(messenger.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(record->all_received(),
            (std::vector<std::string>{"looper:" + std::to_string(msg_tick),
                                      "looper:" + std::to_string(msg_tick),
                                      "looper:" + std::to_string(msg_marker)}));
  EXPECT_EQ(one_shot_calls, 1);
  EXPECT_NE(removed, nullptr);
  EXPECT_EQ(second_calls, 1);
  EXPECT_EQ(added_calls, std::vector<int>(added, 2));
}

TEST(MessageFilterTest, FiltersAreOwnedAndMatched) {
  // What is tested: remove_filter() and remove_common_filter(), a filter
  // subclass, and applies() for command, delivery and source.
  // Success criteria: Removing gives the filter back as std::unique_ptr
  // and nullptr for one that is not there; the subclass's filter() is
  // called; a filter for another command, for dropped messages or for
  // remote sources does not apply to a local message.
  // Why it matters: Handlers own their filters (CONVENTION.md, section N2.3);
  // filters for drag and drop must not see ordinary messages.
  //
  // Given
  class Counting : public MessageFilter {
   public:
    FilterResult filter(Message* /*message*/, Handler** /*target*/) override {
      calls++;
      return FilterResult::dispatch;
    }

    int calls = 0;
  };
  Handler handler("h");
  Looper looper("l");
  auto* counting =
      dynamic_cast<Counting*>(handler.add_filter(std::make_unique<Counting>()));
  MessageFilter* common =
      looper.add_common_filter(std::make_unique<MessageFilter>(5U));
  const Message five(5);

  // When / Then
  Handler* target = &handler;
  EXPECT_EQ(counting->filter(nullptr, &target), FilterResult::dispatch);
  EXPECT_EQ(counting->calls, 1);
  EXPECT_TRUE(common->applies(five));
  EXPECT_FALSE(common->applies(Message(6)));
  EXPECT_EQ(common->command(), 5U);
  EXPECT_FALSE(common->filters_any_command());
  EXPECT_FALSE(MessageFilter(MessageDelivery::dropped, MessageSource::any)
                   .applies(five));
  EXPECT_FALSE(
      MessageFilter(MessageDelivery::any, MessageSource::remote).applies(five));
  EXPECT_TRUE(MessageFilter(MessageDelivery::programmed, MessageSource::local)
                  .applies(five));

  const std::unique_ptr<MessageFilter> back = handler.remove_filter(counting);
  EXPECT_EQ(back.get(), counting);
  EXPECT_EQ(handler.remove_filter(counting), nullptr);
  EXPECT_TRUE(handler.filter_list().empty());
  EXPECT_EQ(looper.remove_common_filter(common).get(), common);
  EXPECT_TRUE(looper.common_filter_list().empty());
}

}  // namespace
