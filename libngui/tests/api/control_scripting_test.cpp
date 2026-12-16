/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Control itself: its scripting properties Label, Value and Enabled, its
// suites, its focus and its accessible info as a plain control.

#include <libngui/accessibility/accessibility.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/messenger.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/control.hpp>

#include <chrono>
#include <cstdint>
#include <memory>
#include <string_view>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/property_info.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include "support/control_window.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// \a command for \a property of the view "ok".
Message script(std::uint32_t command, std::string_view property) {
  Message message(command);
  (void)message.add_specifier(property);
  (void)message.add_specifier("View", "ok");
  return message;
}

TEST(ControlTest, ScriptingSetsLabelValueAndEnabled) {
  // What is tested: Scripting the window's button "ok": "Label" set to
  //   "Go" and read; "Value" set to 1 and read; "Enabled" set to false and
  //   read; "Label" set without data; its suites; get_supported_suites()
  //   without a message.
  // Success criteria: Each property reads back what was set. Without data
  //   Control does not answer and the view reports an error. The suites
  //   end with the control's suite. Suites without a message are
  //   invalid_argument.
  // Why it matters: Haiku's BControl publishes these properties for
  //   scripting (hey, remote control).
  //
  // Given
  ControlWindow window("Script", {100, 100, 300, 200}, [](Window& built) {
    (void)built.add_child(std::make_unique<widgets::Button>(
        gfx::Rect{10, 10, 90, 40}, "ok", "OK", nullptr));
  });
  const Messenger target = window.messenger();
  const auto ask = [&target](const Message& message) {
    Message reply;
    EXPECT_TRUE(target.send_message(message, &reply, 5s).has_value());
    return reply;
  };

  // When
  Message label = script(msg_set_property, "Label");
  (void)label.add_string("data", "Go");
  (void)ask(label);
  const Message read_label = ask(script(msg_get_property, "Label"));
  Message value = script(msg_set_property, "Value");
  (void)value.add_int32("data", 1);
  (void)ask(value);
  const Message read_value = ask(script(msg_get_property, "Value"));
  Message enabled = script(msg_set_property, "Enabled");
  (void)enabled.add_bool("data", false);
  (void)ask(enabled);
  const Message read_enabled = ask(script(msg_get_property, "Enabled"));
  const Message without_data = ask(script(msg_set_property, "Label"));
  const Message suites = ask(script(msg_get_property, "Suites"));
  const auto no_suites =
      window.with<widgets::Button>("ok", [](widgets::Button& button) {
        return button.get_supported_suites(nullptr).error().code;
      });

  // Then
  EXPECT_EQ(read_label.get_string("result", ""), "Go");
  EXPECT_EQ(read_value.get_int32("result", -1), 1);
  EXPECT_FALSE(read_enabled.get_bool("result", true));
  EXPECT_FALSE(scripting_result(without_data).has_value());
  bool control_suite = false;
  for (std::int32_t i = 0; auto suite = suites.find_string("suites", i); i++) {
    control_suite = control_suite || *suite == "suite/vnd.Be-control";
  }
  EXPECT_TRUE(control_suite);
  EXPECT_EQ(no_suites, ErrorCode::invalid_argument);
}

// A control of its own, which says whether its focus is changing.
class PlainControl : public widgets::Control {
 public:
  PlainControl()
      : widgets::Control(gfx::Rect{0, 0, 20, 20}, "plain", "Plain", nullptr,
                         follow_left_top,
                         ViewFlag::will_draw | ViewFlag::navigable) {}

  using Control::is_focus_changing;
};

TEST(ControlTest, APlainControlIsGenericAndKeepsItsFocus) {
  // What is tested: A control of its own in a window: unfocused, told to
  //   lose the focus; given the focus, given it again; whether its focus is
  //   changing afterwards; its accessible info.
  // Success criteria: Losing a focus it does not have and taking one it has
  //   change nothing; the focus is not changing once make_focus() returns.
  //   A control without a role of its own is generic, named by its label,
  //   clickable.
  // Why it matters: Haiku's BControl redraws on a focus change only;
  //   assistive technology needs a role for every control.
  //
  // Given
  Window window({0, 0, 100, 100}, "plain");
  auto* control = dynamic_cast<PlainControl*>(
      window.add_child(std::make_unique<PlainControl>()));

  // When
  control->make_focus(false);
  const bool unfocused = control->is_focus();
  control->make_focus(true);
  control->make_focus(true);
  const bool focused = control->is_focus();
  const bool changing = control->is_focus_changing();
  accessibility::AccessibleInfo info;
  control->get_accessible_info(&info);

  // Then
  EXPECT_FALSE(unfocused);
  EXPECT_TRUE(focused);
  EXPECT_FALSE(changing);
  EXPECT_EQ(info.role, accessibility::AccessibleRole::generic);
  EXPECT_EQ(info.name, "Plain");
  EXPECT_TRUE(info.actions.has(accessibility::AccessibleAction::click));
}

}  // namespace
