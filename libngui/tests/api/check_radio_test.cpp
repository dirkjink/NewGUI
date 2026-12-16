/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// CheckBox and RadioButton beyond control_test: events they must ignore,
// releases outside, the partial state, a new look's height.

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/radio_button.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>

#include "support/fixed_text_system.hpp"
#include "support/inbox.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;

constexpr std::uint32_t msg_toggled = four_char_code("TOGL");

TEST(CheckBoxTest, StrayEventsAndReleasesOutsideChangeNothing) {
  // What is tested: A check box 100 × 20 sending msg_toggled: disabled,
  //   Enter and a press; "a"; a move and a release without a press; a
  //   press released outside without a move; its preferred size into
  //   nothing; set_value() to its value; partially on, its accessible
  //   info, also into nothing.
  // Success criteria: Nothing of that changes the value or sends a message.
  //   A partially-on check box is announced as mixed, not checked.
  // Why it matters: Haiku's BCheckBox ignores what is not a click or its
  //   keys; screen readers must hear the third state.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  const Inbox inbox;
  widgets::CheckBox box({0, 0, 100, 20}, "box", "Box",
                        std::make_unique<Message>(msg_toggled));
  box.set_target(inbox.messenger());

  // When
  box.set_enabled(false);
  box.key_down(std::string(1, keys::enter));
  box.mouse_down({5, 5});
  box.set_enabled(true);
  box.key_down("a");
  box.mouse_moved({5, 5}, MouseTransit::inside, nullptr);
  box.mouse_up({5, 5});
  box.mouse_down({5, 5});
  box.mouse_up({500, 5});
  box.get_preferred_size(nullptr, nullptr);
  const std::int32_t unchanged = box.value();
  box.set_value(widgets::control_off);
  box.set_value(widgets::control_partially_on);
  accessibility::AccessibleInfo info;
  box.get_accessible_info(&info);
  box.get_accessible_info(nullptr);
  const std::vector<Message> messages = inbox.messages();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(unchanged, widgets::control_off);
  EXPECT_TRUE(messages.empty());
  EXPECT_TRUE(info.states.has(accessibility::AccessibleState::mixed));
  EXPECT_FALSE(info.states.has(accessibility::AccessibleState::checked));
}

TEST(CheckBoxTest, ANewLookRestoresTheHeightOfItsFrame) {
  // What is tested: A check box made at a frame 100 × 20, resized to 100 ×
  //   50, told the look changed; told again.
  // Success criteria: The new look gives it the height its constructor
  //   would give it now (its frame's 20); told again, nothing changes.
  // Why it matters: Switching the look must be like starting in it (18.7).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::CheckBox box({0, 0, 100, 20}, "box", "Box", nullptr);
  box.resize_to(100, 50);
  Message changed(msg_look_changed);

  // When
  box.message_received(&changed);
  const gfx::Rect after = box.bounds();
  box.message_received(&changed);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(after, (gfx::Rect{0, 0, 100, 20}));
  EXPECT_EQ(box.bounds(), after);
}

TEST(RadioButtonTest, StrayEventsAndKeysWhileOnChangeNothing) {
  // What is tested: A radio button made with only a label and a message to
  //   msg_toggled: disabled and pressed; "a"; a move and a release without
  //   a press; its preferred size into nothing; turned on by space, then
  //   space and Enter again; its accessible info into nothing.
  // Success criteria: Only the first space turns it on and sends; keys
  //   while it is on and stray events do nothing (a radio button is never
  //   turned off by itself).
  // Why it matters: Haiku's BRadioButton can only be chosen, not
  //   unchosen, by its own keys.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  const Inbox inbox;
  widgets::RadioButton radio("Radio", std::make_unique<Message>(msg_toggled));
  radio.set_target(inbox.messenger());
  radio.resize_to(100, 20);

  // When
  radio.set_enabled(false);
  radio.mouse_down({5, 5});
  radio.set_enabled(true);
  radio.key_down("a");
  radio.mouse_moved({5, 5}, MouseTransit::inside, nullptr);
  radio.mouse_up({5, 5});
  radio.get_preferred_size(nullptr, nullptr);
  const std::int32_t before = radio.value();
  radio.key_down(" ");
  radio.key_down(" ");
  radio.key_down(std::string(1, keys::enter));
  radio.get_accessible_info(nullptr);
  const std::vector<Message> messages = inbox.messages();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(before, widgets::control_off);
  EXPECT_EQ(radio.value(), widgets::control_on);
  EXPECT_EQ(messages.size(), 1U);
  EXPECT_EQ(radio.label(), "Radio");
}

}  // namespace
