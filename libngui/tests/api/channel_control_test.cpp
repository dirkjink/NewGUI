/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// ChannelControl and ChannelSlider beyond channel_slider_test: channels
// and limits out of range, the messages invoked, scripting the channels and
// limit labels, vertical and tiny sliders under the mouse, disabled
// drawing, assistive technology at the edges.

#include "look/stub_look.hpp"
#include "support/control_window.hpp"
#include "support/fixed_text_system.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/property_info.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/channel_control.hpp>
#include <libngui/widgets/channel_slider.hpp>
#include <libngui/widgets/range.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_changed = four_char_code("CHNG");
constexpr std::uint32_t msg_other = four_char_code("OTHR");
constexpr std::uint32_t msg_sync = four_char_code("SYNC");

TEST(ChannelControlTest, ChannelsAndLimitsOutOfRangeAreRefused) {
  // What is tested: Sliders of three channels: set_channel_count(-1);
  //   value_for(-1); get_value() from channel -1 and from 2; set_value()
  //   from 3 and -1; set_range_for() from 5, from 1 for three channels,
  //   for channel 1 below its value; range_for() of channel 1 and of
  //   channel 3, and from -1 and from 1 for three; set_range() 50 to 10, then
  //   20 to 60 for the values 5, 70, 70; set_value() 150 and again, on the
  //   current channel 2 at 55; one channel while the current is 2; no channels;
  //   limit labels for channels 1 and 2.
  // Success criteria: Counts and channels out of range are out_of_range,
  //   a minimum above the maximum invalid_argument; channel 1's range is
  //   0 to 12 (ADR-141); values beyond the channels are not read or written (no
  //   value for channel -1, ADR-139; 0 and 1 read). Limits move values into
  //   them, up and down. The control's value is clipped to the current
  //   channel's maximum; with one channel the current channel becomes 0 and the
  //   control's value that channel's (finding 11 of the defect analysis
  //   2026-12-19T12-40-14: it stayed that of the channel that went); without
  //   channels set_value() does nothing. Labels go to channels 1 and 2 only.
  // Why it matters: Haiku's BChannelControl is driven by mixer code with
  //   varying channel counts; out-of-range calls must neither crash nor
  //   touch other channels.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ChannelSlider slider({0, 0, 200, 70}, "mix", "Mix", nullptr, 3);
  std::array<std::int32_t, 3> read{-7, -7, -7};
  const std::array<std::int32_t, 1> one{5};
  const std::array<std::int32_t, 3> minima{10, 10, 10};
  const std::array<std::int32_t, 3> maxima{20, 20, 20};
  std::array<std::int32_t, 3> read_min{-7, -7, -7};
  std::array<std::int32_t, 3> read_max{-7, -7, -7};

  // When
  const auto negative = slider.set_channel_count(-1);
  const std::optional<std::int32_t> before_first = slider.value_for(-1);
  const std::int32_t from_negative = slider.get_value(read, -1);
  const std::int32_t from_last = slider.get_value(read, 2);
  const auto beyond = slider.set_value(3, one);
  const auto before = slider.set_value(-1, one);
  const auto limits_beyond = slider.set_range_for(5, minima, maxima);
  const auto limits_from_one = slider.set_range_for(1, minima, maxima);
  const std::optional<std::int32_t> raised = slider.value_for(2);
  (void)slider.set_value_for(1, 15);
  (void)slider.set_range_for(1, 0, 12);
  const std::optional<std::int32_t> lowered = slider.value_for(1);
  const auto channel_one = slider.range_for(1);
  const auto no_channel = slider.range_for(3);
  const auto read_negative = slider.range_for(-1, read_min, read_max);
  const auto read_from_one = slider.range_for(1, read_min, read_max);
  const auto inverted = slider.set_range(50, 10);
  (void)slider.set_range(0, 100);
  (void)slider.set_all_value(70);
  (void)slider.set_value_for(0, 5);
  (void)slider.set_range(20, 60);
  std::array<std::int32_t, 3> limited{};
  (void)slider.get_value(limited, 0);
  (void)slider.set_value_for(2, 55);
  (void)slider.set_current_channel(2);
  slider.set_value(150);
  const std::int32_t clipped = slider.value();
  slider.set_value(150);
  const std::int32_t again = slider.value();
  (void)slider.set_channel_count(1);
  const std::int32_t current = slider.current_channel();
  const std::int32_t value_of_the_one = slider.value();
  (void)slider.set_channel_count(0);
  slider.set_value(30);
  const std::int32_t channel_less = slider.value();
  slider.set_limit_labels_for(1, 2, "lo", "hi");
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(negative.error().code, ErrorCode::out_of_range);
  EXPECT_EQ(before_first, std::nullopt);
  EXPECT_EQ(from_negative, 0);
  EXPECT_EQ(from_last, 1);
  EXPECT_EQ(read[0], 0);
  EXPECT_EQ(read[1], -7);
  EXPECT_EQ(beyond.error().code, ErrorCode::out_of_range);
  EXPECT_EQ(before.error().code, ErrorCode::out_of_range);
  EXPECT_EQ(limits_beyond.error().code, ErrorCode::out_of_range);
  EXPECT_TRUE(limits_from_one.has_value());
  EXPECT_EQ(raised, 10);
  EXPECT_EQ(lowered, 12);
  EXPECT_EQ(channel_one, (widgets::Range<std::int32_t>{.min = 0, .max = 12}));
  ASSERT_FALSE(no_channel.has_value());
  EXPECT_EQ(no_channel.error().code, ErrorCode::out_of_range);
  EXPECT_EQ(read_negative.error().code, ErrorCode::out_of_range);
  EXPECT_TRUE(read_from_one.has_value());
  EXPECT_EQ(read_min, (std::array<std::int32_t, 3>{0, 10, -7}));
  EXPECT_EQ(read_max, (std::array<std::int32_t, 3>{12, 20, -7}));
  EXPECT_EQ(inverted.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(limited, (std::array<std::int32_t, 3>{20, 60, 60}));
  EXPECT_EQ(clipped, 60);
  EXPECT_EQ(again, 60);
  EXPECT_EQ(current, 0);
  EXPECT_EQ(value_of_the_one, 20);
  EXPECT_EQ(channel_less, 20);
  EXPECT_EQ(slider.min_limit_label_for(1), "lo");
  EXPECT_EQ(slider.max_limit_label_for(2), "hi");
  EXPECT_EQ(slider.max_limit_label_for(0), "");
}

// What the inbox below received; shared with the test thread.
TEST(ChannelControlTest, NewLimitsMoveTheControlsValue) {
  // What is tested: A slider of three channels at 50, current channel 1;
  //   set_range() 0 to 30; set_range_for() channel 1 to 40 to 60; then
  //   set_range_for() from channel 0 with the pairs 0 to 10 and 20 to 5.
  // Success criteria: value() follows the clamped current channel: 30,
  //   then 40. The pair with the inverted second limits is refused as a
  //   whole: channel 0 keeps its limits 0 to 30.
  // Why it matters: value() and the scripting property "be:value" lay
  //   outside the new limits, and a refused batch changed the channels
  //   before the inverted pair (API consistency analysis 2026-12-16T15-02-14,
  //   finding 22, ADR-138).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ChannelSlider slider({0, 0, 200, 70}, "mix", "Mix", nullptr, 3);
  (void)slider.set_all_value(50);
  (void)slider.set_current_channel(1);
  const std::array<std::int32_t, 2> minima{0, 20};
  const std::array<std::int32_t, 2> maxima{10, 5};

  // When
  (void)slider.set_range(0, 30);
  const std::int32_t lowered = slider.value();
  (void)slider.set_range_for(1, 40, 60);
  const std::int32_t raised = slider.value();
  const auto refused = slider.set_range_for(0, minima, maxima);
  const auto first = slider.range_for(0);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(lowered, 30);
  EXPECT_EQ(raised, 40);
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(first, (widgets::Range<std::int32_t>{.min = 0, .max = 30}));
}

TEST(ChannelControlTest, TheValueFollowsTheChannelsThroughNone) {
  // What is tested: Sliders of three channels, the current channel 2 at
  //   55: no channels, then two channels again; then set_value(30).
  // Success criteria: Without channels the control's value stays 55. With
  //   the two new channels the current channel is 0 and the control's
  //   value is that channel's, 0; set_value(30) then sets channel 0.
  // Why it matters: The control's value is the current channel's. It was
  //   brought in step only while channels remained, so after a count of 0
  //   it stayed 55 with every channel at 0, and set_value(0) did nothing.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ChannelSlider slider({0, 0, 200, 70}, "mix", "Mix", nullptr, 3);
  ASSERT_TRUE(slider.set_current_channel(2).has_value());
  slider.set_value(55);

  // When
  const auto none = slider.set_channel_count(0);
  const std::int32_t without_channels = slider.value();
  const auto two = slider.set_channel_count(2);
  const std::int32_t current = slider.current_channel();
  const std::int32_t regrown = slider.value();
  slider.set_value(30);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(none.has_value());
  EXPECT_EQ(without_channels, 55);
  EXPECT_TRUE(two.has_value());
  EXPECT_EQ(current, 0);
  EXPECT_EQ(regrown, 0);
  EXPECT_EQ(slider.value(), 30);
  EXPECT_EQ(slider.value_for(0), 30);
  EXPECT_EQ(slider.value_for(1), 0);
}

TEST(ChannelControlTest, LimitLabelsStayWithinTheChannelsItCanHave) {
  // What is tested: Sliders that can have 32 channels:
  //   set_limit_labels_for() from channel 30 for the largest int32 of
  //   channels, from channel -5 for ten channels, and for the single
  //   channels 32 and -1.
  // Success criteria: The calls return at once. Channels 30 and 31 and
  //   the channels 0 to 4 have the labels; channel 5, channel 32 and
  //   channel -1 have none.
  // Why it matters: The range was not limited to max_channel_count(): a
  //   large count looped two thousand million times on the window's thread
  //   and stored labels for channels that can never exist until the memory
  //   ran out (ADR-138: a count is clamped to its maximum).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ChannelSlider slider({0, 0, 200, 70}, "mix", "Mix", nullptr, 3);

  // When
  slider.set_limit_labels_for(30, std::numeric_limits<std::int32_t>::max(),
                              "lo", "hi");
  slider.set_limit_labels_for(-5, 10, "from", "to");
  slider.set_limit_labels_for(32, "beyond", "beyond");
  slider.set_limit_labels_for(-1, "before", "before");
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(slider.min_limit_label_for(30), "lo");
  EXPECT_EQ(slider.max_limit_label_for(31), "hi");
  EXPECT_EQ(slider.min_limit_label_for(0), "from");
  EXPECT_EQ(slider.max_limit_label_for(4), "to");
  EXPECT_EQ(slider.min_limit_label_for(5), "");
  EXPECT_EQ(slider.min_limit_label_for(32), "");
  EXPECT_EQ(slider.max_limit_label_for(-1), "");
}

TEST(ChannelControlTest, ItsOwnLimitLabelsCanBeSwapped) {
  // What is tested: Sliders with the limit labels "Low" and "High" and,
  //   for channel 1, "Soft" and "Loud", each pair given back the other way
  //   round: set_limit_labels(max_limit_label(), min_limit_label()) and
  //   set_limit_labels_for(1, max_limit_label_for(1),
  //   min_limit_label_for(1)).
  // Success criteria: Both pairs are swapped: "High" and "Low", "Loud"
  //   and "Soft".
  // Why it matters: The arguments are views; the second one pointed into
  //   the label the first assignment had just replaced, so both labels
  //   became the same (or freed storage was read for longer labels).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ChannelSlider slider({0, 0, 200, 70}, "mix", "Mix", nullptr, 3);
  slider.set_limit_labels("Low", "High");
  slider.set_limit_labels_for(1, "Soft", "Loud");

  // When
  slider.set_limit_labels(slider.max_limit_label(), slider.min_limit_label());
  slider.set_limit_labels_for(1, slider.max_limit_label_for(1),
                              slider.min_limit_label_for(1));
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(slider.min_limit_label(), "High");
  EXPECT_EQ(slider.max_limit_label(), "Low");
  EXPECT_EQ(slider.min_limit_label_for(1), "Loud");
  EXPECT_EQ(slider.max_limit_label_for(1), "Soft");
}

struct Received {
  std::mutex lock;
  std::vector<Message> messages;
};

// A looper keeping every message but msg_sync, which it answers.
class Inbox : public Looper {
 public:
  explicit Inbox(std::shared_ptr<Received> received)
      : Looper("inbox"), received_(std::move(received)) {}

  void message_received(Message* message) override {
    if (message->what == msg_sync) {
      (void)message->send_reply(Message(msg_sync));
      return;
    }
    const std::scoped_lock guard(received_->lock);
    received_->messages.push_back(*message);
  }

 private:
  std::shared_ptr<Received> received_;
};

TEST(ChannelControlTest, InvokedMessagesCarryTheChannels) {
  // What is tested: Sliders of three channels (values 10, 20, 30, channel 1
  //   current) sending msg_changed to a looper: invoke(); invoke() with
  //   msg_other; invoke_channel() without a message from channel 1 for the
  //   rest, from channel 0 for two with the mask {true}, from channel 5,
  //   from channel 1 for INT32_MAX channels; sliders without a message:
  //   invoke() and invoke_channel().
  // Success criteria: Every message has the current channel 1;
  //   invoke_channel() adds the values from its channel on and whether each
  //   changed: all without a mask, only those the mask names with one. A
  //   count beyond the channels, however large, means all to the end
  //   (finding 10 of the defect analysis 2026-12-19T12-40-14: the sum of
  //   channel and count overflowed). A channel beyond the sliders is
  //   out_of_range; without a message there is nothing to send
  //   (invalid_argument).
  // Why it matters: Haiku's mixer reads "be:channel_value" and
  //   "be:channel_changed" to apply a drag to the right channels.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  auto received = std::make_shared<Received>();
  const Messenger inbox = *Looper::run(std::make_unique<Inbox>(received));
  widgets::ChannelSlider slider({0, 0, 200, 70}, "mix", "Mix",
                                std::make_unique<Message>(msg_changed), 3);
  slider.set_target(inbox);
  const std::array<std::int32_t, 3> values{10, 20, 30};
  (void)slider.set_value(0, values);
  (void)slider.set_current_channel(1);
  widgets::ChannelSlider silent({0, 0, 200, 70}, "silent", "Silent", nullptr,
                                3);
  const std::array<bool, 1> first_only{true};
  const Message other(msg_other);

  // When
  const auto plain = slider.invoke();
  const auto explicit_message = slider.invoke(&other);
  const auto rest = slider.invoke_channel(nullptr, 1, -1, {});
  const auto masked = slider.invoke_channel(nullptr, 0, 2, first_only);
  const auto beyond = slider.invoke_channel(nullptr, 5, 1, {});
  const auto huge = slider.invoke_channel(
      nullptr, 1, std::numeric_limits<std::int32_t>::max(), {});
  const auto silent_invoke = silent.invoke();
  const auto silent_channel = silent.invoke_channel(nullptr, 0, 1, {});
  Message reply;
  EXPECT_TRUE(inbox.send_message(Message(msg_sync), &reply, 5s).has_value());
  std::vector<Message> messages;
  {
    const std::scoped_lock guard(received->lock);
    messages = received->messages;
  }
  (void)inbox.send_message(msg_quit_requested);
  EXPECT_TRUE(inbox.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(plain.has_value());
  EXPECT_TRUE(explicit_message.has_value());
  EXPECT_TRUE(rest.has_value());
  EXPECT_TRUE(masked.has_value());
  EXPECT_EQ(beyond.error().code, ErrorCode::out_of_range);
  EXPECT_TRUE(huge.has_value());
  EXPECT_EQ(silent_invoke.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(silent_channel.error().code, ErrorCode::invalid_argument);
  ASSERT_EQ(messages.size(), 5U);
  EXPECT_EQ(messages[4].find_int32("be:channel_value", 0).value_or(-1), 20);
  EXPECT_EQ(messages[4].find_int32("be:channel_value", 1).value_or(-1), 30);
  EXPECT_FALSE(messages[4].find_int32("be:channel_value", 2).has_value());
  EXPECT_EQ(messages[0].what, msg_changed);
  EXPECT_EQ(messages[1].what, msg_other);
  for (const Message& message : messages) {
    EXPECT_EQ(message.get_int32("be:current_channel", -1), 1);
  }
  EXPECT_EQ(messages[2].find_int32("be:channel_value", 0).value_or(-1), 20);
  EXPECT_EQ(messages[2].find_int32("be:channel_value", 1).value_or(-1), 30);
  EXPECT_FALSE(messages[2].find_int32("be:channel_value", 2).has_value());
  EXPECT_TRUE(messages[2].find_bool("be:channel_changed", 1).value_or(false));
  EXPECT_EQ(messages[3].find_int32("be:channel_value", 1).value_or(-1), 20);
  EXPECT_TRUE(messages[3].find_bool("be:channel_changed", 0).value_or(false));
  EXPECT_FALSE(messages[3].find_bool("be:channel_changed", 1).value_or(true));
}

// \a command for \a property of the sliders "mix".
Message script(std::uint32_t command, std::string_view property) {
  Message message(command);
  (void)message.add_specifier(property);
  (void)message.add_specifier("View", "mix");
  return message;
}

TEST(ChannelControlTest, ScriptingChecksItsData) {
  // What is tested: Scripting the window's sliders "mix" of three
  //   channels: "ChannelCount" set to 2 and read, set to a string;
  //   "MaxLimitLabel" set to "loud" and read; "MinLimitLabel" set to a
  //   number; "Orientation" set to 5; "Label" read (Control's); the
  //   suites; a message that is no scripting; get_supported_suites()
  //   without a message.
  // Success criteria: The count reads 2; a string count, a number label
  //   and an orientation other than 0 or 1 are bad_type and change
  //   nothing. The label "Mix" comes from Control. The suites list the
  //   channel slider, then the channel control. Other messages pass to
  //   Control; suites without a message are invalid_argument.
  // Why it matters: Haiku's BChannelControl and BChannelSlider publish
  //   these properties for scripting.
  //
  // Given
  ControlWindow window("Mixer", {100, 100, 400, 250}, [](Window& built) {
    (void)built.add_child(std::make_unique<widgets::ChannelSlider>(
        gfx::Rect{10, 10, 210, 80}, "mix", "Mix", nullptr, 3));
  });
  const Messenger target = window.messenger();
  const auto ask = [&target](const Message& message) {
    Message reply;
    EXPECT_TRUE(target.send_message(message, &reply, 5s).has_value());
    return reply;
  };
  const auto set = [&ask](std::string_view property, auto add) {
    Message message = script(msg_set_property, property);
    add(message);
    return ask(message);
  };

  // When
  (void)set("ChannelCount", [](Message& m) { (void)m.add_int32("data", 2); });
  const Message count = ask(script(msg_get_property, "ChannelCount"));
  const Message bad_count = set(
      "ChannelCount", [](Message& m) { (void)m.add_string("data", "two"); });
  (void)set("MaxLimitLabel",
            [](Message& m) { (void)m.add_string("data", "loud"); });
  const Message max_label = ask(script(msg_get_property, "MaxLimitLabel"));
  const Message bad_label =
      set("MinLimitLabel", [](Message& m) { (void)m.add_int32("data", 3); });
  const Message bad_orientation =
      set("Orientation", [](Message& m) { (void)m.add_int32("data", 5); });
  const Message label = ask(script(msg_get_property, "Label"));
  const Message suites = ask(script(msg_get_property, "Suites"));
  const auto state = window.with<widgets::ChannelSlider>(
      "mix", [](widgets::ChannelSlider& slider) {
        Message unrelated(msg_other);
        slider.message_received(&unrelated);
        const auto no_suites = slider.get_supported_suites(nullptr);
        const auto no_control_suites =
            slider.ChannelControl::get_supported_suites(nullptr);
        return std::make_tuple(slider.count_channels(),
                               std::string(slider.min_limit_label()),
                               slider.orientation(), no_suites.error().code,
                               no_control_suites.error().code);
      });

  // Then
  EXPECT_EQ(count.get_int32("result", -1), 2);
  EXPECT_EQ(scripting_result(bad_count).error().code, ErrorCode::bad_type);
  EXPECT_EQ(max_label.get_string("result", ""), "loud");
  EXPECT_EQ(scripting_result(bad_label).error().code, ErrorCode::bad_type);
  EXPECT_EQ(scripting_result(bad_orientation).error().code,
            ErrorCode::bad_type);
  EXPECT_EQ(label.get_string("result", ""), "Mix");
  EXPECT_EQ(suites.get_string("suites", ""), "suite/vnd.Be-channel-slider");
  EXPECT_EQ(suites.find_string("suites", 1).value_or(""),
            "suite/vnd.Be-channel-control");
  EXPECT_EQ(std::get<0>(state), 2);
  EXPECT_EQ(std::get<1>(state), "");
  EXPECT_EQ(std::get<2>(state), layout::Orientation::horizontal);
  EXPECT_EQ(std::get<3>(state), ErrorCode::invalid_argument);
  EXPECT_EQ(std::get<4>(state), ErrorCode::invalid_argument);
}

TEST(ChannelSliderTest, VerticalAndTinySlidersFollowTheMouse) {
  // What is tested: Vertical sliders of three channels 70 × 200 pressed
  //   halfway along channel 1 outside a window, dragged far above, released;
  //   pressed beside the channels; disabled and pressed; moved and released
  //   without a press; keys; a resize; focus. Horizontal sliders 10 × 10
  //   with no room to move, limited to 5 to 10, at 8, pressed on their
  //   thumb.
  // Success criteria: Outside a window no buttons are known, so the press
  //   moves all channels to 50 and the drag to 100. Beside the channels or
  //   disabled a press changes nothing; without a press moves and releases
  //   change nothing; keys pass to View (Space does not pick a channel).
  //   With no room the value goes to the minimum.
  // Why it matters: Haiku's BChannelSlider drags all channels unless the
  //   secondary button is held, also in its vertical form (the mixer).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ChannelSlider tall({0, 0, 70, 200}, "tall", "Mix", nullptr, 3);
  widgets::ChannelSlider tiny({0, 0, 10, 10}, "tiny", "", nullptr, 1);
  (void)tiny.set_range(5, 10);
  (void)tiny.set_value_for(0, 8);
  const gfx::Rect thumb = tall.thumb_frame_for(1);
  const float range = tall.thumb_range_for(1);
  const float x = thumb.x0 + (thumb.width() / 2);
  const float top = thumb.y0 + (thumb.height() / 2);

  // When
  tall.mouse_down({x, top + (range / 2)});
  std::array<std::int32_t, 3> pressed{};
  (void)tall.get_value(pressed, 0);
  tall.mouse_moved({x, -300}, MouseTransit::outside, nullptr);
  tall.mouse_up({x, -300});
  std::array<std::int32_t, 3> dragged{};
  (void)tall.get_value(dragged, 0);
  tall.mouse_down({-50, top});
  tall.set_enabled(false);
  tall.mouse_down({x, top + range});
  tall.set_enabled(true);
  tall.mouse_moved({x, top + range}, MouseTransit::inside, nullptr);
  tall.mouse_up({x, top + range});
  tall.key_down(" ");
  tall.frame_resized(70, 200);
  tall.make_focus(true);
  const std::optional<std::int32_t> after = tall.value_for(1);
  const std::int32_t current = tall.current_channel();
  const gfx::Rect tiny_thumb = tiny.thumb_frame_for(0);
  tiny.mouse_down(
      {tiny_thumb.x0 + 1, tiny_thumb.y0 + (tiny_thumb.height() / 2)});
  tiny.mouse_up({0, 0});
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(pressed, (std::array<std::int32_t, 3>{50, 50, 50}));
  EXPECT_EQ(dragged, (std::array<std::int32_t, 3>{100, 100, 100}));
  EXPECT_EQ(after, 100);
  EXPECT_EQ(current, 1);
  EXPECT_EQ(tiny.thumb_range_for(0), 0);
  EXPECT_EQ(tiny.value_for(0), 5);
}

// The disabled states a look was asked to draw the bar and thumb in.
struct ChannelSeen {
  std::vector<bool> disabled_bars;
  std::vector<bool> disabled_thumbs;
};
ChannelSeen& channel_seen() {
  static ChannelSeen value;
  return value;
}

// The stub look recording whether a channel slider's bars and thumbs are
// disabled.
class ChannelRecordingLook : public StubLook {
 public:
  using StubLook::draw_slider_bar;

  look::LookInfo info() const override {
    return {.id = "channel recording",
            .display_name = "Channel recording",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  void draw_slider_bar(look::DrawContext& /*unused*/, gfx::Rect /*unused*/,
                       const gfx::Color& /*unused*/, gfx::Color /*unused*/,
                       look::ControlStateFlags flags,
                       layout::Orientation /*unused*/) const override {
    channel_seen().disabled_bars.push_back(
        flags.has(look::ControlState::disabled));
  }

  void draw_slider_thumb(look::DrawContext& /*unused*/, gfx::Rect& /*unused*/,
                         const gfx::Color& /*unused*/,
                         look::ControlStateFlags flags,
                         layout::Orientation /*unused*/) const override {
    channel_seen().disabled_thumbs.push_back(
        flags.has(look::ControlState::disabled));
  }
};

TEST(ChannelSliderTest, ConstructorsOrientationsAndDisabledDrawing) {
  // What is tested: Sliders made wide but vertical, and for a layout
  //   horizontal and vertical; two channels drawn enabled and disabled
  //   with a look that records the states.
  // Success criteria: The orientation given wins over the frame's shape.
  //   The look draws one bar and one thumb per channel, disabled only when
  //   the sliders are.
  // Why it matters: Haiku's BChannelSlider has these constructors; a
  //   disabled mixer must look disabled.
  //
  // Given
  static const bool registered =
      look::LookRegistry::get_default()
          .add("channel recording",
               [] { return std::make_shared<const ChannelRecordingLook>(); })
          .has_value();
  (void)registered;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 300, 300}, "channels");
  ASSERT_TRUE(window.set_control_look("channel recording").has_value());
  auto* upright = dynamic_cast<widgets::ChannelSlider*>(
      window.add_child(std::make_unique<widgets::ChannelSlider>(
          gfx::Rect{0, 0, 200, 70}, "upright", "Mix", nullptr,
          layout::Orientation::vertical, 2)));
  const widgets::ChannelSlider flat("flat", "Flat", nullptr,
                                    layout::Orientation::horizontal, 4);
  const widgets::ChannelSlider standing("standing", "Standing", nullptr,
                                        layout::Orientation::vertical, 1);
  const FixedTextSystem recording_text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  const auto record = [&](View& view) {
    view.invalidate();
    channel_seen() = {};
    (void)view.record_tree(
        {.caps = caps, .palette = palette, .text = recording_text, .scale = 1});
    return channel_seen();
  };

  // When
  const ChannelSeen enabled = record(*upright);
  upright->set_enabled(false);
  const ChannelSeen disabled = record(*upright);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(upright->orientation(), layout::Orientation::vertical);
  EXPECT_EQ(flat.orientation(), layout::Orientation::horizontal);
  EXPECT_EQ(flat.count_channels(), 4);
  EXPECT_EQ(standing.orientation(), layout::Orientation::vertical);
  EXPECT_EQ(enabled.disabled_bars, (std::vector<bool>{false, false}));
  EXPECT_EQ(enabled.disabled_thumbs, (std::vector<bool>{false, false}));
  EXPECT_EQ(disabled.disabled_bars, (std::vector<bool>{true, true}));
  EXPECT_EQ(disabled.disabled_thumbs, (std::vector<bool>{true, true}));
}

TEST(ChannelSliderTest, AssistiveTechnologyAtTheEdges) {
  // What is tested: Vertical sliders of two channels: their accessible
  //   info, also into nothing; their items, also into nothing; focus on
  //   channel 0; set_value on channel 1 without a number.
  // Success criteria: The sliders are a group without value or click; the
  //   items are vertical lanes as wide as a thumb, a lane apart. Actions
  //   other than steps and set_value are View's (not_supported); set_value
  //   needs a "number" (invalid_argument).
  // Why it matters: Screen readers see the sliders as one slider per
  //   channel in a group.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ChannelSlider sliders({0, 0, 70, 200}, "tall", "Mix", nullptr, 2);

  // When
  accessibility::AccessibleInfo info;
  sliders.get_accessible_info(&info);
  sliders.get_accessible_info(nullptr);
  std::vector<accessibility::AccessibleItem> items;
  sliders.get_accessible_items(&items);
  sliders.get_accessible_items(nullptr);
  const auto focus = sliders.perform_accessible_item_action(
      0, accessibility::AccessibleAction::focus, Message());
  const auto no_number = sliders.perform_accessible_item_action(
      1, accessibility::AccessibleAction::set_value, Message());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(info.role, accessibility::AccessibleRole::group);
  EXPECT_TRUE(info.value.empty());
  EXPECT_FALSE(info.numeric_value.has_value());
  EXPECT_FALSE(info.actions.has(accessibility::AccessibleAction::click));
  ASSERT_EQ(items.size(), 2U);
  EXPECT_GT(items[0].frame.height(), items[0].frame.width());
  EXPECT_EQ(items[1].frame.x0 - items[0].frame.x0, 11);
  EXPECT_EQ(focus.error().code, ErrorCode::not_supported);
  EXPECT_EQ(no_number.error().code, ErrorCode::invalid_argument);
}

}  // namespace
