/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// CheckBox and RadioButton beyond control_test: events they must ignore,
// releases outside, the partial state, a new look's height.

#include "support/fixed_text_system.hpp"
#include "support/inbox.hpp"
#include "support/scoped_default.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/gfx/picture.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/channel_slider.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/color_control.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/picture_button.hpp>
#include <libngui/widgets/radio_button.hpp>
#include <libngui/widgets/slider.hpp>
#include <libngui/widgets/switch.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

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
  const ScopedDefault<text::TextSystem> scoped_text(&text);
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
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  widgets::CheckBox box({0, 0, 100, 20}, "box", "Box", nullptr);
  box.resize_to(100, 50);
  Message changed(msg_look_changed);

  // When
  box.message_received(&changed);
  const gfx::Rect after = box.bounds();
  box.message_received(&changed);

  // Then
  EXPECT_EQ(after, (gfx::Rect{0, 0, 100, 20}));
  EXPECT_EQ(box.bounds(), after);
}

TEST(RadioButtonTest, TwoStateControlsStoreOnOrOff) {
  // What is tested: set_value(7) and set_value(-1) on a button, a radio
  //   button, a switch and a check box, then set_value(widgets::control_off).
  // Success criteria: Each of them stores widgets::control_on for 7 and -1 and
  //   widgets::control_off for widgets::control_off; the check box keeps its
  //   third state widgets::control_partially_on.
  // Why it matters: A check box and a switch normalized their values while
  //   a button and a radio button stored any value, so value() ==
  //   widgets::control_on was false for a control that was on (API consistency
  //   analysis 2026-12-16T15-02-14, finding 72).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  widgets::Button button("button", "Button", nullptr);
  widgets::RadioButton radio("Radio", nullptr);
  widgets::Switch toggle("switch", "Switch", nullptr);
  widgets::CheckBox check("Check");
  const std::vector<widgets::Control*> controls = {&button, &radio, &toggle,
                                                   &check};
  std::vector<std::int32_t> sevens;
  std::vector<std::int32_t> negatives;
  std::vector<std::int32_t> offs;

  // When
  for (widgets::Control* control : controls) {
    control->set_value(7);
    sevens.push_back(control->value());
    control->set_value(widgets::control_off);
    control->set_value(-1);
    negatives.push_back(control->value());
    control->set_value(widgets::control_off);
    offs.push_back(control->value());
  }
  check.set_value(widgets::control_partially_on);
  const std::int32_t partial = check.value();

  // Then
  const std::vector<std::int32_t> on(4, widgets::control_on);
  EXPECT_EQ(sevens, on);
  EXPECT_EQ(negatives, on);
  EXPECT_EQ(offs, std::vector<std::int32_t>(4, widgets::control_off));
  EXPECT_EQ(partial, widgets::control_partially_on);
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
  const ScopedDefault<text::TextSystem> scoped_text(&text);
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

  // Then
  EXPECT_EQ(before, widgets::control_off);
  EXPECT_EQ(radio.value(), widgets::control_on);
  EXPECT_EQ(messages.size(), 1U);
  EXPECT_EQ(radio.label(), "Radio");
}

TEST(TwoStateControlsTest, APressEndsWhenTheControlIsDisabledMeanwhile) {
  // What is tested: A check box, a radio button, a switch, a button and a
  //   toggle button, each off, 100 × 20: pressed, disabled while pressed,
  //   released over it; enabled again, the mouse moved over it without a
  //   button; then a click.
  // Success criteria: The release while disabled ends the press without a
  //   click, so the value is off, and the move changes nothing. After the
  //   click the four that keep a state are on, the button is off again.
  // Why it matters: A control the program disables during a press must not
  //   act on the release; PictureButton had the rule, these had not.
  //
  // Given
  const FixedTextSystem text;
  const ScopedDefault<text::TextSystem> default_text(&text);
  const gfx::Rect frame(0, 0, 100, 20);
  const gfx::Point inside{8, 10};
  widgets::CheckBox box(frame, "box", "Box", nullptr);
  widgets::RadioButton radio(frame, "radio", "Radio", nullptr);
  widgets::Switch toggle_switch(frame, "switch", "Switch", nullptr);
  widgets::Button button(frame, "button", "Button", nullptr);
  widgets::Button toggle(frame, "toggle", "Toggle", nullptr);
  toggle.set_behavior(widgets::Button::Behavior::toggle);
  const std::vector<widgets::Control*> controls{&box, &radio, &toggle_switch,
                                                &button, &toggle};

  // When
  std::vector<std::int32_t> released;
  std::vector<std::int32_t> hovered;
  std::vector<std::int32_t> clicked;
  for (widgets::Control* control : controls) {
    control->mouse_down(inside);
    control->set_enabled(false);
    control->mouse_up(inside);
    released.push_back(control->value());
    control->set_enabled(true);
    control->mouse_moved(inside, MouseTransit::inside, nullptr);
    hovered.push_back(control->value());
    control->mouse_down(inside);
    control->mouse_up(inside);
    clicked.push_back(control->value());
  }

  // Then
  const std::vector<std::int32_t> all_off(controls.size(),
                                          widgets::control_off);
  EXPECT_EQ(released, all_off);
  EXPECT_EQ(hovered, all_off);
  EXPECT_EQ(clicked, (std::vector<std::int32_t>{1, 1, 1, 0, 1}));
}

TEST(PressedControlsTest, APressEndsWhenTheControlLeavesItsWindow) {
  // What is tested: Nine controls in a window, one after the other: pressed,
  //   taken out of the window and added again, the mouse then moved over the
  //   control and away without a button, and released.
  // Success criteria: Each control has the value from before the press (the
  //   sliders and the color control the one the press gave), the later moves
  //   change nothing and no message is sent.
  // Why it matters: No release reaches a view that left its window; a slider
  //   added again followed the mouse with no button pressed.
  //
  // Given
  const FixedTextSystem text;
  const ScopedDefault<text::TextSystem> default_text(&text);
  const Inbox inbox;
  Window window({0, 0, 400, 300}, "Window");
  const gfx::Rect frame(0, 0, 200, 60);
  const auto message = [] { return std::make_unique<Message>(msg_toggled); };
  std::vector<std::unique_ptr<widgets::Control>> controls;
  controls.push_back(
      std::make_unique<widgets::CheckBox>(frame, "box", "Box", message()));
  controls.push_back(
      std::make_unique<widgets::RadioButton>(frame, "radio", "R", message()));
  controls.push_back(
      std::make_unique<widgets::Switch>(frame, "switch", "S", message()));
  controls.push_back(
      std::make_unique<widgets::Button>(frame, "button", "B", message()));
  auto toggle =
      std::make_unique<widgets::Button>(frame, "toggle", "T", message());
  toggle->set_behavior(widgets::Button::Behavior::toggle);
  controls.push_back(std::move(toggle));
  controls.push_back(std::make_unique<widgets::PictureButton>(
      frame, "picture", gfx::Picture(), gfx::Picture(), message()));
  const std::size_t two_state = controls.size();
  controls.push_back(std::make_unique<widgets::Slider>(frame, "slider", "",
                                                       message(), 0, 100));
  controls.push_back(std::make_unique<widgets::ChannelSlider>(frame, "channels",
                                                              "", message()));
  controls.push_back(std::make_unique<widgets::ColorControl>(
      gfx::Point{0, 0}, widgets::ColorControlLayout::cells32x8, 8.0F, "color",
      message()));

  for (std::size_t i = 0; i < controls.size(); i++) {
    widgets::Control* const control = controls[i].get();
    control->set_target(inbox.messenger());
    window.add_child(std::move(controls[i]));

    // When
    control->mouse_down({20, 12});
    const std::int32_t pressed = control->value();
    std::unique_ptr<View> taken = control->remove_self();
    const std::int32_t left = control->value();
    window.add_child(std::move(taken));
    control->mouse_moved({90, 12}, MouseTransit::inside, nullptr);
    control->mouse_moved({500, 12}, MouseTransit::exited, nullptr);
    control->mouse_up({90, 12});

    // Then
    EXPECT_EQ(left, i < two_state ? widgets::control_off : pressed)
        << control->name();
    EXPECT_EQ(control->value(), left) << control->name();
    (void)control->remove_self();
  }
  EXPECT_TRUE(inbox.messages().empty());
}

TEST(PressedControlsTest, ASliderDisabledDuringTheDragStays) {
  // What is tested: A slider and a color control, each pressed, disabled and
  //   the mouse moved.
  // Success criteria: The value stays the one of the press.
  // Why it matters: A disabled control takes no input; ChannelSlider had the
  //   rule, these two had not.
  //
  // Given
  const FixedTextSystem text;
  const ScopedDefault<text::TextSystem> default_text(&text);
  widgets::Slider slider({0, 0, 200, 60}, "slider", "", nullptr, 0, 100);
  widgets::ColorControl color({0, 0}, widgets::ColorControlLayout::cells32x8,
                              8.0F, "color");

  for (widgets::Control* control :
       std::vector<widgets::Control*>{&slider, &color}) {
    control->mouse_down({20, 12});
    const std::int32_t pressed = control->value();

    // When
    control->set_enabled(false);
    control->mouse_moved({90, 12}, MouseTransit::inside, nullptr);

    // Then
    EXPECT_EQ(control->value(), pressed) << control->name();
  }
}

TEST(RadioButtonTest, ANewLookRestoresTheHeightOfItsFrame) {
  // What is tested: A radio button made at a frame 100 × 20, resized to
  //   100 × 50, told the look changed; one made for a layout, told the same.
  // Success criteria: The new look gives the first the height its constructor
  //   would give it now (its frame's 20); the other keeps its size, which is
  //   its layout's.
  // Why it matters: Switching the look must be like starting in it (18.7); a
  //   check box did this, a radio button beside it kept the old height
  //   (defect analysis 2026-12-23T20-33-14, finding 8).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  widgets::RadioButton button({0, 0, 100, 20}, "radio", "Radio", nullptr);
  button.resize_to(100, 50);
  widgets::RadioButton in_layout("Radio", nullptr);
  in_layout.resize_to(100, 50);
  Message changed(msg_look_changed);

  // When
  button.message_received(&changed);
  in_layout.message_received(&changed);

  // Then
  EXPECT_EQ(button.bounds(), (gfx::Rect{0, 0, 100, 20}));
  EXPECT_EQ(in_layout.bounds(), (gfx::Rect{0, 0, 100, 50}));
}

}  // namespace
