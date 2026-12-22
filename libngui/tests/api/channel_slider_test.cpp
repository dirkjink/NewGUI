/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fixed_text_system.hpp"
#include "support/inbox.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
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
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_changed = four_char_code("CHNG");
constexpr std::uint32_t msg_modified = four_char_code("MODF");
constexpr std::uint32_t msg_ask = four_char_code("ASK ");

TEST(ChannelControlTest, EachChannelHasItsValueAndLimits) {
  // What is tested: Sliders of three channels outside a window: the
  // defaults; channel 1 set to 50, then to 150; channel 2 limited to 10
  // to 20, then 30 to 20; all set to 70; the current channel 1 and 3;
  // five channels, then 40; labels for channel 4; the values read in one
  // go.
  // Success criteria: Each channel starts at 0 between 0 and 100. 150 is
  // clamped to 100 (Haiku's StuffValues() left it out; ADR-138); limiting
  // channel 2 keeps its 15, 0 then becomes its minimum 10, a minimum above its
  // maximum is invalid_argument. All to 70 leaves channel 2 at 20. The
  // control's value is the current channel's (70 for channel 1); channel 3 is
  // out_of_range. Five channels add two at 0; 40 is beyond 32 (out_of_range).
  // Labels belong to their channel only. range() gives channel 0's.
  // Why it matters: Haiku's BChannelControl keeps independent values with
  // limits for each channel (a mixer's volumes).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ChannelSlider slider({0, 0, 200, 70}, "mix", "Mix", nullptr, 3);

  // When
  const auto initial = slider.range_for(1);
  (void)slider.set_value_for(1, 50);
  const std::optional<std::int32_t> fifty = slider.value_for(1);
  (void)slider.set_value_for(1, 150);
  const std::optional<std::int32_t> kept = slider.value_for(1);
  (void)slider.set_value_for(2, 15);
  const auto limited = slider.set_range_for(2, 10, 20);
  (void)slider.set_value_for(2, 0);
  const std::optional<std::int32_t> clipped = slider.value_for(2);
  const auto inverted = slider.set_range_for(2, 30, 20);
  (void)slider.set_all_value(70);
  std::array<std::int32_t, 3> all{};
  const std::int32_t read = slider.get_value(all, 0);
  const auto current = slider.set_current_channel(1);
  const std::int32_t value = slider.value();
  const auto no_channel = slider.set_current_channel(3);
  const auto five = slider.set_channel_count(5);
  const std::optional<std::int32_t> added = slider.value_for(4);
  const auto too_many = slider.set_channel_count(40);
  slider.set_limit_labels_for(4, "low", "high");
  const auto first = slider.range();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(initial, (widgets::Range<std::int32_t>{.min = 0, .max = 100}));
  EXPECT_EQ(fifty, 50);
  EXPECT_EQ(kept, 100);
  EXPECT_TRUE(limited.has_value());
  EXPECT_EQ(clipped, 10);
  EXPECT_EQ(inverted.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(read, 3);
  EXPECT_EQ(all, (std::array<std::int32_t, 3>{70, 70, 20}));
  EXPECT_TRUE(current.has_value());
  EXPECT_EQ(value, 70);
  EXPECT_EQ(no_channel.error().code, ErrorCode::out_of_range);
  EXPECT_TRUE(five.has_value());
  EXPECT_EQ(slider.count_channels(), 5);
  EXPECT_EQ(added, 0);
  EXPECT_EQ(too_many.error().code, ErrorCode::out_of_range);
  EXPECT_EQ(slider.min_limit_label_for(4), "low");
  EXPECT_EQ(slider.max_limit_label_for(4), "high");
  EXPECT_EQ(slider.min_limit_label_for(3), "");
  EXPECT_EQ(first, (widgets::Range<std::int32_t>{.min = 0, .max = 100}));
  EXPECT_EQ(slider.max_channel_count(), 32);
  EXPECT_FALSE(slider.supports_individual_ranges());
}

TEST(ChannelSliderTest, KeysStepTheValueAndChooseTheChannel) {
  // What is tested: A horizontal slider of three channels (0 to 100 at 0)
  // and a vertical one of two, outside a window: Right, End, Left, Space,
  // Home, Left at 0; Down twice, Down at the last channel, Up; on the
  // vertical one Up, Right, Up, Left at the first channel; a disabled
  // slider given Right.
  // Success criteria: Both are navigable. Along the grooves the arrows
  // step the current channel by 1 and stop at its limits, Home and End
  // take it to them, Space changes nothing; across the grooves they choose
  // the next or previous channel and stop at the ends. Disabled, it keeps
  // its value.
  // Why it matters: Haiku's BChannelSlider took no keys; the control
  // was out of reach without a mouse (API consistency analysis
  // 2026-12-16T15-02-14, finding 82).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ChannelSlider slider({0, 0, 200, 70}, "mix", "Mix", nullptr, 3);
  widgets::ChannelSlider upright({0, 0, 60, 200}, "upright", "Up", nullptr, 2);
  widgets::ChannelSlider disabled({0, 0, 200, 70}, "off", "Off", nullptr, 1);
  disabled.set_enabled(false);
  const auto press = [](widgets::ChannelSlider& target, char key) {
    target.key_down(std::string(1, key));
  };
  std::vector<std::int32_t> values;

  // When
  press(slider, keys::right_arrow);
  values.push_back(slider.value());
  press(slider, keys::end);
  values.push_back(slider.value());
  press(slider, keys::left_arrow);
  values.push_back(slider.value());
  press(slider, ' ');
  values.push_back(slider.value());
  press(slider, keys::home);
  press(slider, keys::left_arrow);
  values.push_back(slider.value());
  press(slider, keys::down_arrow);
  press(slider, keys::down_arrow);
  press(slider, keys::down_arrow);
  const std::int32_t last = slider.current_channel();
  press(slider, keys::up_arrow);
  const std::int32_t middle = slider.current_channel();
  press(slider, keys::right_arrow);
  press(upright, keys::up_arrow);
  press(upright, keys::right_arrow);
  press(upright, keys::up_arrow);
  press(upright, keys::left_arrow);
  press(upright, keys::left_arrow);
  press(disabled, keys::right_arrow);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(slider.flags().has(ViewFlag::navigable));
  EXPECT_EQ(values, (std::vector<std::int32_t>{1, 100, 99, 99, 0}));
  EXPECT_EQ(last, 2);
  EXPECT_EQ(middle, 1);
  EXPECT_EQ(slider.value_for(1), 1);
  EXPECT_EQ(slider.value_for(2), 0);
  EXPECT_EQ(upright.value_for(0), 1);
  EXPECT_EQ(upright.value_for(1), 1);
  EXPECT_EQ(upright.current_channel(), 0);
  EXPECT_EQ(disabled.value(), 0);
}

TEST(ChannelSliderTest, SizesAndOrientationFollowHaiku) {
  // What is tested: With the fixed text system (a line of 13, its
  // baseline at 10): sliders at 200 × 70 and at 70 × 200 with three
  // channels and the labels "Mix", "min" and "max"; their preferred
  // sizes; the horizontal one's thumb frames and range.
  // Success criteria: A frame higher than wide makes it vertical. The
  // horizontal one prefers 64 + 6 (+ 1) wide and 33 + 26 + 6 (+ 1) high,
  // the vertical one 33 + 6 (+ 1) wide and 39 + 6 + 147 (+ 1) high. Its
  // thumbs (15 × 12) lie 11 pixels apart; the range is the width less a
  // thumb and the padding (200 − 15 − 6).
  // Why it matters: Haiku's GetPreferredSize() and the thumb geometry, in
  // pixel counts.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ChannelSlider wide({0, 0, 200, 70}, "wide", "Mix", nullptr, 3);
  widgets::ChannelSlider tall({0, 0, 70, 200}, "tall", "Mix", nullptr, 3);
  wide.set_limit_labels("min", "max");
  tall.set_limit_labels("min", "max");

  // When
  float wide_width = 0;
  float wide_height = 0;
  wide.get_preferred_size(&wide_width, &wide_height);
  float tall_width = 0;
  float tall_height = 0;
  tall.get_preferred_size(&tall_width, &tall_height);
  const gfx::Rect first = wide.thumb_frame_for(0);
  const gfx::Rect second = wide.thumb_frame_for(1);
  const float range = wide.thumb_range_for(0);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(wide.orientation(), layout::Orientation::horizontal);
  EXPECT_EQ(tall.orientation(), layout::Orientation::vertical);
  EXPECT_EQ(wide_width, 64 + 6 + 1);
  EXPECT_EQ(wide_height, 33 + 26 + 6 + 1);
  EXPECT_EQ(tall_width, 33 + 6 + 1);
  EXPECT_EQ(tall_height, 39 + 6 + 147 + 1);
  EXPECT_EQ(first.width(), 15);
  EXPECT_EQ(first.height(), 12);
  EXPECT_EQ(second.y0 - first.y0, 11);
  EXPECT_EQ(range, 179);
}

// A window with horizontal sliders "mix" of three channels at (10, 10),
// 200 × 70, sending msg_changed to the window and msg_modified while dragging;
// the window keeps the messages and answers msg_ask with the values.
class MixWindow : public Window {
 public:
  MixWindow() : Window({0, 0, 300, 150}, "mix") {
    auto slider = std::make_unique<widgets::ChannelSlider>(
        gfx::Rect{10, 10, 210, 80}, "mix", "Mix",
        std::make_unique<Message>(msg_changed), 3);
    slider_ =
        dynamic_cast<widgets::ChannelSlider*>(add_child(std::move(slider)));
  }

  void message_received(Message* message) override {
    if (message->what == msg_changed || message->what == msg_modified) {
      const std::scoped_lock guard(lock_);
      messages_.push_back(*message);
      return;
    }
    if (message->what == four_char_code("MODS")) {
      slider_->set_modification_message(
          std::make_unique<Message>(msg_modified));
      return;
    }
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    for (std::int32_t i = 0; i < slider_->count_channels(); i++) {
      (void)reply.add_int32("value", slider_->value_for(i).value_or(0));
    }
    (void)message->send_reply(reply);
  }

  std::vector<Message> messages() {
    const std::scoped_lock guard(lock_);
    return messages_;
  }

 private:
  widgets::ChannelSlider* slider_ = nullptr;
  std::mutex lock_;
  std::vector<Message> messages_;
};

TEST(ChannelSliderTest, DraggingMovesAllOrOneChannel) {
  // What is tested: The horizontal sliders (range 179, grooves from x
  // 10.5 in the view) in a running window: a press with the primary
  // button on channel 1 halfway along, released; a press with the
  // secondary button on channel 2 at a quarter, dragged beyond the left
  // end, released; then with a modification message, a primary drag.
  // Success criteria: The primary press sets all three channels to 50 and
  // the release sends the message with "be:current_channel" 1, the three
  // values and all of them changed. The secondary drag moves only channel
  // 2: to 25, then 0 beyond the end; its message marks only channel 2 as
  // changed. With a modification message, each move sends it.
  // Why it matters: Haiku's BChannelSlider: the primary button moves the
  // channels together (a balance stays), the secondary one alone.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  auto owned = std::make_unique<MixWindow>();
  MixWindow* mix = owned.get();
  const Messenger window = *Looper::run(std::move(owned));
  const auto mouse = [&window](std::uint32_t what, gfx::Point where,
                               std::int32_t buttons) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    EXPECT_TRUE(window.send_message(message).has_value());
  };
  const auto values = [&window] {
    Message reply;
    EXPECT_TRUE(window.send_message(Message(msg_ask), &reply).has_value());
    EXPECT_TRUE(window.send_message(Message(msg_ask), &reply).has_value());
    std::vector<std::int32_t> result;
    for (std::int32_t i = 0; auto value = reply.find_int32("value", i); i++) {
      result.push_back(*value);
    }
    return result;
  };
  // in the window: the slider at (10, 10); its lanes 11 apart from y 20
  // (70 − 34 − 3 − 13), each 12 high
  const float lane_one = 10 + 20 + 11 + 6;
  const float lane_two = 10 + 20 + 22 + 6;

  // When
  mouse(msg_mouse_down, {10 + 10.5F + 89.5F, lane_one}, 1);
  mouse(msg_mouse_up, {10 + 10.5F + 89.5F, lane_one}, 0);
  const std::vector<std::int32_t> together = values();
  mouse(msg_mouse_down, {10 + 10.5F + 44.75F, lane_two}, 2);
  const std::vector<std::int32_t> quarter = values();
  mouse(msg_mouse_moved, {0, lane_two}, 2);
  mouse(msg_mouse_up, {0, lane_two}, 0);
  const std::vector<std::int32_t> alone = values();
  EXPECT_TRUE(window.send_message(Message(four_char_code("MODS"))).has_value());
  mouse(msg_mouse_down, {10 + 10.5F + 179, lane_one}, 1);
  mouse(msg_mouse_moved, {10 + 10.5F, lane_one}, 1);
  mouse(msg_mouse_up, {10 + 10.5F, lane_one}, 0);
  (void)values();
  const std::vector<Message> messages = mix->messages();
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(together, (std::vector<std::int32_t>{50, 50, 50}));
  EXPECT_EQ(quarter, (std::vector<std::int32_t>{50, 50, 25}));
  EXPECT_EQ(alone, (std::vector<std::int32_t>{50, 50, 0}));
  ASSERT_GE(messages.size(), 2U);
  EXPECT_EQ(messages[0].what, msg_changed);
  EXPECT_EQ(messages[0].get_int32("be:current_channel", -1), 1);
  for (std::int32_t i = 0; i < 3; i++) {
    EXPECT_EQ(messages[0].find_int32("be:channel_value", i).value_or(-1), 50);
    EXPECT_TRUE(messages[0].find_bool("be:channel_changed", i).value_or(false));
  }
  EXPECT_EQ(messages[1].get_int32("be:current_channel", -1), 2);
  EXPECT_FALSE(messages[1].find_bool("be:channel_changed", 0).value_or(true));
  EXPECT_TRUE(messages[1].find_bool("be:channel_changed", 2).value_or(false));
  ASSERT_EQ(messages.size(), 5U);
  EXPECT_EQ(messages[2].what, msg_modified);
  EXPECT_EQ(messages[3].what, msg_modified);
  EXPECT_EQ(messages[4].what, msg_changed);
  EXPECT_EQ(messages[4].find_int32("be:channel_value", 0).value_or(-1), 0);
}

TEST(ChannelSliderTest, ADragEndsWhenItsChannelGoes) {
  // What is tested: The horizontal sliders of three channels outside a
  // window (grooves from x 10.5, range 179; lanes from y 20, 11 apart):
  // channel 2 pressed halfway along, the channels reduced to one, the
  // mouse moved to the left end of the groove and released.
  // Success criteria: The press sets all channels to 50. After the
  // reduction the move changes nothing: channel 0 stays at 50.
  // Why it matters: The drag kept the index of the removed channel; the
  // move read its limits past the end of the shrunk lists and set the
  // remaining channel from them.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ChannelSlider slider({0, 0, 200, 70}, "mix", "Mix", nullptr, 3);
  const float lane_two = 20 + 22 + 6;

  // When
  slider.mouse_down({10.5F + 89.5F, lane_two});
  const std::optional<std::int32_t> pressed = slider.value_for(0);
  const auto reduced = slider.set_channel_count(1);
  slider.mouse_moved({10.5F, lane_two}, MouseTransit::inside, nullptr);
  const std::optional<std::int32_t> moved = slider.value_for(0);
  slider.mouse_up({10.5F, lane_two});
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(pressed, 50);
  EXPECT_TRUE(reduced.has_value());
  EXPECT_EQ(slider.count_channels(), 1);
  EXPECT_EQ(moved, 50);
}

TEST(ChannelSliderTest, ADragEndsWhenTheSlidersAreDisabledMeanwhile) {
  // What is tested: The horizontal sliders of three channels outside a
  // window (grooves from x 10.5, range 179; lanes from y 20, 11 apart),
  // sending msg_changed to an inbox: channel 1 pressed halfway along, the
  // sliders disabled, the mouse released; enabled again, the mouse moved
  // to the right end of the groove.
  // Success criteria: The press sets all channels to 50. The release ends
  // the drag although the sliders are disabled, and sends the message with
  // the values 50 once. The move without a press changes nothing.
  // Why it matters: The release was ignored while the sliders were
  // disabled and the drag went on: once they were enabled again, the
  // values followed the mouse without a button pressed.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  const Inbox inbox;
  widgets::ChannelSlider slider({0, 0, 200, 70}, "mix", "Mix",
                                std::make_unique<Message>(msg_changed), 3);
  slider.set_target(inbox.messenger());
  const float lane_one = 20 + 11 + 6;

  // When
  slider.mouse_down({10.5F + 89.5F, lane_one});
  const std::optional<std::int32_t> pressed = slider.value_for(1);
  slider.set_enabled(false);
  slider.mouse_up({10.5F + 89.5F, lane_one});
  slider.set_enabled(true);
  slider.mouse_moved({10.5F + 179, lane_one}, MouseTransit::inside, nullptr);
  const std::optional<std::int32_t> moved = slider.value_for(1);
  const std::vector<Message> messages = inbox.messages();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(pressed, 50);
  EXPECT_EQ(moved, 50);
  ASSERT_EQ(messages.size(), 1U);
  EXPECT_EQ(messages[0].what, msg_changed);
  EXPECT_EQ(messages[0].find_int32("be:channel_value", 1).value_or(-1), 50);
}

// Sliders whose subclass allows 40 channels.
class FortyChannels : public widgets::ChannelSlider {
 public:
  using ChannelSlider::ChannelSlider;

  [[nodiscard]] std::int32_t max_channel_count() const override { return 40; }
};

TEST(ChannelSliderTest, ASubclassMayHaveMoreThanThirtyTwoChannels) {
  // What is tested: Sliders of a subclass whose max_channel_count() is
  // 40, with 40 channels and a message for an inbox: channel 35 stepped
  // up by assistive technology; channel 36 made the current one and
  // stepped up with the Right key.
  // Success criteria: Both steps set their channel to 1 and send the
  // message with 40 values, of which only the stepped channel is marked
  // as changed.
  // Why it matters: The flags of the changed channels were an array of
  // 32: with more channels the step of channel 35 threw
  // std::out_of_range, and every message read flags past the end of the
  // array.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  const Inbox inbox;
  FortyChannels slider({0, 0, 600, 70}, "many", "Many",
                       std::make_unique<Message>(msg_changed), 3);
  slider.set_target(inbox.messenger());
  ASSERT_TRUE(slider.set_channel_count(40).has_value());
  const auto changed = [](const Message& message) {
    std::vector<std::int32_t> channels;
    for (std::int32_t i = 0; i < 40; i++) {
      if (message.find_bool("be:channel_changed", i).value_or(false)) {
        channels.push_back(i);
      }
    }
    return channels;
  };

  // When
  const auto stepped = slider.perform_accessible_item_action(
      35, accessibility::AccessibleAction::increment, Message());
  ASSERT_TRUE(slider.set_current_channel(36).has_value());
  slider.key_down(std::string(1, keys::right_arrow));
  const std::vector<Message> messages = inbox.messages();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(stepped.has_value());
  EXPECT_EQ(slider.value_for(35), 1);
  EXPECT_EQ(slider.value_for(36), 1);
  ASSERT_EQ(messages.size(), 2U);
  EXPECT_EQ(changed(messages[0]), (std::vector<std::int32_t>{35}));
  EXPECT_EQ(changed(messages[1]), (std::vector<std::int32_t>{36}));
  EXPECT_TRUE(messages[1].find_int32("be:channel_value", 39).has_value());
}

TEST(ChannelSliderTest, TheWidestLimitsDoNotOverflow) {
  // What is tested: The horizontal sliders of three channels outside a
  // window with the limits of int32 (-2^31 to 2^31 - 1), all at 0: the
  // thumb of channel 0; channel 0 pressed at the right end of its groove,
  // moved halfway back and released; then channel 1 set to the maximum
  // and stepped up by assistive technology.
  // Success criteria: At 0 the thumb is half the thumb range along. The
  // press gives the maximum, halfway gives 0; the step keeps channel 1
  // at the maximum.
  // Why it matters: Any limits with minimum <= maximum are allowed; the
  // differences were computed in int32 (undefined overflow), which put
  // the thumb at the start, made the right end the minimum and wrapped
  // the step around.
  //
  // Given
  constexpr std::int32_t min = std::numeric_limits<std::int32_t>::min();
  constexpr std::int32_t max = std::numeric_limits<std::int32_t>::max();
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ChannelSlider slider({0, 0, 200, 70}, "mix", "Mix", nullptr, 3);
  const float lane_zero = 20 + 6;

  // When
  const auto limited = slider.set_range(min, max);
  const float delta = slider.thumb_delta_for(0);
  slider.mouse_down({10.5F + 179, lane_zero});
  const std::optional<std::int32_t> at_right = slider.value_for(0);
  slider.mouse_moved({10.5F + 89.5F, lane_zero}, MouseTransit::inside, nullptr);
  const std::optional<std::int32_t> halfway = slider.value_for(0);
  slider.mouse_up({10.5F + 89.5F, lane_zero});
  (void)slider.set_value_for(1, max);
  const auto stepped = slider.perform_accessible_item_action(
      1, accessibility::AccessibleAction::increment, Message());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(limited.has_value());
  EXPECT_FLOAT_EQ(delta, slider.thumb_range_for(0) / 2);
  EXPECT_EQ(at_right, max);
  EXPECT_EQ(halfway, 0);
  EXPECT_TRUE(stepped.has_value());
  EXPECT_EQ(slider.value_for(1), max);
}

TEST(ChannelSliderTest, TheConstructorsKeepToThirtyTwoChannels) {
  // What is tested: Sliders made with 40 and with -3 channels; the first
  //   one's channels 31 and 35 stepped up by assistive technology; then
  //   set_channel_count() 32 and 33.
  // Success criteria: 40 channels become 32 (max_channel_count()), -3
  //   become 0. Channel 31 steps up, channel 35 is not found. 32 channels
  //   are accepted, 33 are out of range.
  // Why it matters: The constructors took any count, but a drag's masks
  //   hold 32 channels: the step of channel 35 threw std::out_of_range
  //   from the control, and every invocation read past the mask. 32
  //   channels, documented as allowed, were refused by set_channel_count()
  //   (API consistency analysis 2026-12-16T15-02-14, finding 2).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ChannelSlider many({0, 0, 600, 70}, "many", "Many", nullptr, 40);
  const widgets::ChannelSlider none({0, 0, 200, 70}, "none", "None", nullptr,
                                    -3);

  // When
  const std::int32_t made = many.count_channels();
  const auto last = many.perform_accessible_item_action(
      31, accessibility::AccessibleAction::increment, Message());
  const auto beyond = many.perform_accessible_item_action(
      35, accessibility::AccessibleAction::increment, Message());
  const auto thirty_two = many.set_channel_count(32);
  const auto thirty_three = many.set_channel_count(33);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(made, 32);
  EXPECT_EQ(none.count_channels(), 0);
  EXPECT_TRUE(last.has_value());
  EXPECT_EQ(many.value_for(31), 1);
  ASSERT_FALSE(beyond.has_value());
  EXPECT_EQ(beyond.error().code, ErrorCode::not_found);
  EXPECT_TRUE(thirty_two.has_value());
  EXPECT_EQ(thirty_three.error().code, ErrorCode::out_of_range);
  EXPECT_EQ(many.count_channels(), 32);
}

TEST(ChannelSliderTest, ScriptingAndAssistiveTechnology) {
  // What is tested: Through the application, the sliders "mix" (three
  // channels) of the window "Mixer": "Orientation" read and set to 1,
  // "ChannelCount" read, "current_channel" set to 2 and read, "MinLimitLabel"
  // set; outside a window, the accessible items, increment on channel 1,
  // SetValue 40 on channel 0, an item that does not exist, disabled.
  // Success criteria: Orientation 0, then 1; three channels; channel 2;
  // the label "quiet". Three Slider items "Channel 1" to "Channel 3" from
  // 0 to 100 at 0; Increment makes channel 1 1, SetValue channel 0 40;
  // item 5 is not_found; disabled, not_supported and no actions.
  // Why it matters: Haiku lists these properties (NewGUI answers them);
  // screen readers set each channel as a slider of its own.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-channel-test");
  Driver driver(app);
  auto owned = std::make_unique<Window>(gfx::Rect{100, 100, 400, 250}, "Mixer",
                                        WindowLook::titled);
  (void)owned->add_child(std::make_unique<widgets::ChannelSlider>(
      gfx::Rect{10, 10, 210, 80}, "mix", "Mix", nullptr, 3));
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const Messenger application(&app);
  const auto script = [&application](std::uint32_t command,
                                     std::string_view property, auto add) {
    Message message(command);
    add(message);
    (void)message.add_specifier(property);
    (void)message.add_specifier("View", "mix");
    (void)message.add_specifier("Window", "Mixer");
    Message reply;
    EXPECT_TRUE(application.send_message(message, &reply, 5s).has_value());
    return reply;
  };
  const auto none = [](Message&) {};
  widgets::ChannelSlider loose({0, 0, 200, 70}, "loose", "Mix", nullptr, 3);

  // When
  const Message horizontal = script(msg_get_property, "Orientation", none);
  (void)script(msg_set_property, "Orientation",
               [](Message& m) { (void)m.add_int32("data", 1); });
  const Message vertical = script(msg_get_property, "Orientation", none);
  const Message count = script(msg_get_property, "ChannelCount", none);
  (void)script(msg_set_property, "CurrentChannel",
               [](Message& m) { (void)m.add_int32("data", 2); });
  const Message channel = script(msg_get_property, "CurrentChannel", none);
  (void)script(msg_set_property, "MinLimitLabel",
               [](Message& m) { (void)m.add_string("data", "quiet"); });
  const Message label = script(msg_get_property, "MinLimitLabel", none);
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  std::vector<accessibility::AccessibleItem> items;
  loose.get_accessible_items(&items);
  const auto up = loose.perform_accessible_item_action(
      1, accessibility::AccessibleAction::increment, Message());
  Message forty;
  (void)forty.add_double("number", 40);
  const auto set = loose.perform_accessible_item_action(
      0, accessibility::AccessibleAction::set_value, forty);
  const auto missing = loose.perform_accessible_item_action(
      5, accessibility::AccessibleAction::increment, Message());
  loose.set_enabled(false);
  std::vector<accessibility::AccessibleItem> disabled_items;
  loose.get_accessible_items(&disabled_items);
  const auto refused = loose.perform_accessible_item_action(
      0, accessibility::AccessibleAction::increment, Message());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(horizontal.get_int32("result", -1), 0);
  EXPECT_EQ(vertical.get_int32("result", -1), 1);
  EXPECT_EQ(count.get_int32("result", -1), 3);
  EXPECT_EQ(channel.get_int32("result", -1), 2);
  EXPECT_EQ(label.get_string("result", ""), "quiet");
  ASSERT_EQ(items.size(), 3U);
  EXPECT_EQ(items[0].info.role, accessibility::AccessibleRole::slider);
  EXPECT_EQ(items[2].info.name, "Channel 3");
  EXPECT_EQ(items[1].info.minimum, 0);
  EXPECT_EQ(items[1].info.maximum, 100);
  EXPECT_EQ(items[1].info.numeric_value, 0);
  EXPECT_TRUE(
      items[1].info.actions.has(accessibility::AccessibleAction::increment));
  EXPECT_TRUE(up.has_value());
  EXPECT_EQ(loose.value_for(1), 1);
  EXPECT_TRUE(set.has_value());
  EXPECT_EQ(loose.value_for(0), 40);
  EXPECT_EQ(missing.error().code, ErrorCode::not_found);
  EXPECT_EQ(refused.error().code, ErrorCode::not_supported);
  EXPECT_FALSE(disabled_items.at(0).info.actions.has(
      accessibility::AccessibleAction::increment));
}

}  // namespace
