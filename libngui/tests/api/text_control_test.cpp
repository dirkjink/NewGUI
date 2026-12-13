/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/interface_defs.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/text_field.hpp>

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_ask = four_char_code("ASK ");

TEST(TextControlTest, TheFieldSitsRightOfTheDivider) {
  // What is tested: With the fixed text system (7 px per byte, lines of
  // 14): a text control "Name:" with "abc" at a frame of 200 × 30; one
  // set to "a\nb"; a grid with two text controls added by
  // add_text_control(), "Name:" and "Address:", laid out in a window of
  // 300 × 100.
  // Success criteria: The control takes the height it needs: the text
  // view's minimum (a line plus 2) plus 2 pixels of frame on each side,
  // 20; the divider is half the width (Haiku's 99) and the text view
  // sits 2 pixels inside the rest. The control is not navigable, its
  // text view is. A line break becomes a space. In the grid both fields
  // begin at the same x, right of the wider label.
  // Why it matters: The text control is the one-line field of forms; its
  // geometry follows Haiku's so that forms look the same.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  const widgets::TextField control({0, 0, 200, 30}, "name", "Name:", "abc",
                                   nullptr);
  const widgets::TextField lines({0, 0, 200, 30}, "lines", "", "a\nb", nullptr);
  Window window({0, 0, 300, 100}, "form");
  auto name =
      std::make_unique<widgets::TextField>("name", "Name:", "", nullptr);
  auto address =
      std::make_unique<widgets::TextField>("address", "Address:", "", nullptr);
  widgets::TextField* first = name.get();
  widgets::TextField* second = address.get();

  // When
  layout::builder::Grid<>(&window, 5, 5)
      .add_text_control(std::move(name), 0, 0)
      .add_text_control(std::move(address), 0, 1);
  window.layout(false);
  const auto field_left = [](widgets::TextField* text_control) {
    return text_control->frame().x0 + text_control->text_view()->frame().x0;
  };

  // Then
  EXPECT_EQ(control.bounds().height(), 20);
  EXPECT_EQ(control.divider(), 99);
  EXPECT_EQ(control.text_view()->frame(), (gfx::Rect{101, 2, 198, 18}));
  EXPECT_EQ(control.text(), "abc");
  EXPECT_FALSE(control.flags().has(ViewFlag::navigable));
  EXPECT_TRUE(control.text_view()->flags().has(ViewFlag::navigable));
  EXPECT_EQ(lines.text(), "a b");
  EXPECT_EQ(field_left(first), field_left(second));
  EXPECT_EQ(field_left(second), second->frame().x0 + second->divider() + 2);
  EXPECT_EQ(second->divider(), (7 * 8) + 6 + 1 + 5);
  text::TextSystem::set_default(nullptr);
}

TEST(TextControlTest, AssistiveTechnologySetsTheTextUnderTheLimits) {
  // What is tested: SetValue "Gxracey" from assistive technology
  // (perform_accessible_action()) on a text control with "abc" whose text
  // view has set_max_bytes(4) and disallow_char('x').
  // Success criteria: The text is "Grac": the "x" dropped, the rest cut
  // to 4 bytes.
  // Why it matters: The control set its text past its text view's
  // limits (open question Q16 of the defect analysis); assistive
  // technology types like the user.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  widgets::TextField control({0, 0, 200, 30}, "name", "Name:", "abc", nullptr);
  control.text_view()->set_max_bytes(4);
  control.text_view()->disallow_char('x');
  Message data;
  (void)data.add_string("value", "Gxracey");

  // When
  const auto result = control.perform_accessible_action(
      accessibility::AccessibleAction::set_value, data);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(result.has_value());
  EXPECT_EQ(control.text(), "Grac");
}

// A window with two text controls, "first" (message 1, modification
// message 2) and "second"; the first's field has the focus. It records the
// messages it gets and answers msg_ask with them, the first's text and the
// name of the control whose field has the focus.
class FormWindow : public Window {
 public:
  FormWindow() : Window({0, 0, 300, 200}, "form") {
    auto first = std::make_unique<widgets::TextField>(
        gfx::Rect{10, 10, 210, 30}, "first", "First:", "",
        std::make_unique<Message>(1));
    first->set_modification_message(std::make_unique<Message>(2));
    first_ = dynamic_cast<widgets::TextField*>(add_child(std::move(first)));
    add_child(std::make_unique<widgets::TextField>(
        gfx::Rect{10, 50, 210, 70}, "second", "Second:", "", nullptr));
    first_->make_focus(true);
  }

  void message_received(Message* message) override {
    if (message->what == 1 || message->what == 2) {
      received_.push_back(static_cast<std::int32_t>(message->what));
      return;
    }
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    for (const std::int32_t what : received_) {
      (void)reply.add_int32("received", what);
    }
    (void)reply.add_string("text", first_->text());
    View* focus = current_focus();
    (void)reply.add_string("focus",
                           focus != nullptr && focus->parent() != nullptr
                               ? focus->parent()->name()
                               : "");
    (void)message->send_reply(reply);
  }

 private:
  widgets::TextField* first_ = nullptr;
  std::vector<std::int32_t> received_;
};

TEST(TextControlTest, EnterAndLeavingSendTheMessage) {
  // What is tested: Typing "ab" into the focused first field; Enter;
  // Enter again; typing "c"; Tab; Tab back (Shift+Tab) and Tab again
  // without a change.
  // Success criteria: Every typed character sends the modification
  // message (2); Enter sends the control's message (1) and selects the
  // text, a second Enter without a change sends nothing; Tab moves the
  // focus to the second control and, as the text changed since Enter,
  // sends the message once more; leaving without a change sends nothing.
  // Why it matters: Applications take the value of a text field when it
  // is confirmed or left, as in Haiku.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  Messenger window = *Looper::run(std::make_unique<FormWindow>());
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  (void)window.send_message(activated);
  const auto key = [&](std::string_view bytes, ModifierFlags modifiers = {}) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", bytes);
    (void)message.add_int32("modifiers",
                            static_cast<std::int32_t>(modifiers.raw()));
    (void)window.send_message(message);
  };
  const auto ask = [&] {
    Message reply;
    (void)window.send_message(Message(msg_ask), &reply);
    (void)window.send_message(Message(msg_ask), &reply);
    return reply;
  };
  const auto received = [](const Message& reply) {
    std::vector<std::int32_t> values;
    for (std::int32_t i = 0; auto value = reply.find_int32("received", i);
         i++) {
      values.push_back(*value);
    }
    return values;
  };

  // When
  key("a");
  key("b");
  const Message typed = ask();
  key("\n");
  key("\n");
  const Message entered = ask();
  key("c");
  key("\t");
  const Message tabbed = ask();
  key("\t", Modifier::shift);
  key("\t");
  const Message left = ask();

  // Then
  EXPECT_EQ(received(typed), (std::vector<std::int32_t>{2, 2}));
  EXPECT_EQ(typed.get_string("text", "?"), "ab");
  EXPECT_EQ(received(entered), (std::vector<std::int32_t>{2, 2, 1}));
  EXPECT_EQ(received(tabbed), (std::vector<std::int32_t>{2, 2, 1, 2, 2, 1}));
  EXPECT_EQ(tabbed.get_string("text", "?"), "c");
  EXPECT_EQ(tabbed.get_string("focus", "?"), "second");
  EXPECT_EQ(received(left), received(tabbed));
  EXPECT_EQ(left.get_string("focus", "?"), "second");

  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);
  text::TextSystem::set_default(nullptr);
}

}  // namespace
