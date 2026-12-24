/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Button beyond control_test: pop-up buttons, flat buttons, toggle buttons
// under the mouse, keys and the small setters.

#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include "support/inbox.hpp"
#include "support/scoped_default.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;

constexpr std::uint32_t msg_pressed = four_char_code("PRSS");
constexpr std::uint32_t msg_pop_up = four_char_code("POPU");

// What a button asked the look below to draw.
struct ButtonSeen {
  look::ControlStateFlags frame_flags;
  bool pop_up_background = false;
  bool plain_background = false;
};
ButtonSeen& seen() {
  static ButtonSeen value;
  return value;
}

// The stub look recording a button's frame flags and background; the
// background of a button with a pop-up marker takes 20 on the right.
class ButtonRecordingLook : public StubLook {
 public:
  look::LookInfo info() const override {
    return {.id = "button recording",
            .display_name = "Button recording",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  look::Insets background_insets(
      const text::TextSystem& /*unused*/, look::BackgroundType type,
      look::ControlStateFlags /*unused*/) const override {
    return {.left = 1,
            .top = 2,
            .right =
                type == look::BackgroundType::button_with_pop_up ? 20.0F : 3.0F,
            .bottom = 4};
  }

  void do_draw_button_frame(look::DrawContext& /*unused*/,
                            gfx::Rect& /*unused*/,
                            const std::optional<gfx::Radii>& /*unused*/,
                            const gfx::Color& /*unused*/,
                            const gfx::Color& /*unused*/,
                            look::ControlStateFlags flags,
                            look::BorderFlags /*unused*/) const override {
    seen().frame_flags = flags;
  }

  void do_draw_button_background(
      look::DrawContext& /*unused*/, gfx::Rect& /*unused*/,
      const std::optional<gfx::Radii>& /*unused*/, const gfx::Color& /*unused*/,
      look::ControlStateFlags /*unused*/, look::BorderFlags /*unused*/,
      layout::Orientation /*unused*/) const override {
    seen().plain_background = true;
  }

  void do_draw_button_with_pop_up_background(
      look::DrawContext& /*unused*/, gfx::Rect& /*unused*/,
      const std::optional<gfx::Radii>& /*unused*/, const gfx::Color& /*unused*/,
      look::ControlStateFlags /*unused*/, look::BorderFlags /*unused*/,
      layout::Orientation /*unused*/) const override {
    seen().pop_up_background = true;
  }
};

void register_look() {
  static const bool registered =
      look::LookRegistry::get_default()
          .add("button recording",
               [] { return std::make_shared<const ButtonRecordingLook>(); })
          .has_value();
  (void)registered;
}

// What \a view asked the look to draw, recorded anew.
ButtonSeen record(View& view) {
  view.invalidate();
  seen() = {};
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  (void)view.record_tree(
      {.caps = caps, .palette = palette, .text = text, .scale = 1});
  return seen();
}

// A window 300 × 100 with the recording look and the button "button"
// "Menu" at (10, 10), 100 × 30, sending msg_pressed to \a inbox.
struct ButtonWindow {
  explicit ButtonWindow(const Inbox& inbox) : window({0, 0, 300, 100}, "b") {
    register_look();
    (void)window.set_control_look("button recording");
    button = dynamic_cast<widgets::Button*>(
        window.add_child(std::make_unique<widgets::Button>(
            gfx::Rect{10, 10, 110, 40}, "button", "Menu",
            std::make_unique<Message>(msg_pressed))));
    button->set_target(inbox.messenger());
  }

  Window window;
  widgets::Button* button = nullptr;
};

TEST(ButtonTest, APopUpButtonInvokesItsPopUpMessageFromItsMarker) {
  // What is tested: A button 100 wide made a pop-up button (twice), with a
  //   pop-up message: drawn; pressed on its marker (the right 23: frame 3,
  //   background 20); pressed there without a pop-up message; pressed left
  //   of the marker and released.
  // Success criteria: The look draws the background with the pop-up
  //   marker. A press on the marker sends the pop-up message at once,
  //   without turning the button on or tracking (its release sends
  //   nothing); without a pop-up message
  //   it does nothing. A press beside the marker is a normal click.
  // Why it matters: Haiku's B_POP_UP_BEHAVIOR opens a menu from the
  //   marker while the rest of the button stays a button.
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  const Inbox inbox;
  const ButtonWindow built(inbox);
  widgets::Button& button = *built.button;
  button.set_behavior(widgets::Button::Behavior::pop_up);
  button.set_behavior(widgets::Button::Behavior::pop_up);
  button.set_pop_up_message(std::make_unique<Message>(msg_pop_up));

  // When
  const ButtonSeen drawn = record(button);
  const std::uint32_t pop_up_what = button.pop_up_message()->what;
  button.mouse_down({78, 5});
  const std::int32_t value_after_marker = button.value();
  button.mouse_up({78, 5});
  button.set_pop_up_message(nullptr);
  button.mouse_down({78, 5});
  button.mouse_down({75, 5});
  const std::int32_t pressed = button.value();
  button.mouse_up({75, 5});
  const std::vector<Message> messages = inbox.messages();

  // Then
  EXPECT_TRUE(drawn.pop_up_background);
  EXPECT_FALSE(drawn.plain_background);
  EXPECT_EQ(pop_up_what, msg_pop_up);
  EXPECT_EQ(value_after_marker, widgets::control_off);
  EXPECT_EQ(pressed, widgets::control_on);
  EXPECT_EQ(button.pop_up_message(), nullptr);
  EXPECT_EQ(button.behavior(), widgets::Button::Behavior::pop_up);
  ASSERT_EQ(messages.size(), 2U);
  EXPECT_EQ(messages[0].what, msg_pop_up);
  EXPECT_EQ(messages[1].what, msg_pressed);
}

TEST(ButtonTest, AFlatButtonIsFlatUntilPressed) {
  // What is tested: A button made flat (twice): drawn with the mouse
  //   inside; pressed and drawn; moved out and released, released inside; made
  //   flat again and not flat.
  // Success criteria: The look gets the flat and hover states; while
  //   pressed the button is drawn raised (not flat). Released outside it is
  //   off, sends nothing and no longer tracks (the second release sends
  //   nothing either). is_flat() follows set_flat().
  // Why it matters: Haiku's flat buttons (toolbars) show their frame only
  //   while pressed.
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  const Inbox inbox;
  const ButtonWindow built(inbox);
  widgets::Button& button = *built.button;
  button.set_flat(true);
  button.set_flat(true);

  // When
  button.mouse_moved({5, 5}, MouseTransit::entered, nullptr);
  const ButtonSeen hovered = record(button);
  button.mouse_down({5, 5});
  const ButtonSeen pressed = record(button);
  button.mouse_moved({500, 5}, MouseTransit::exited, nullptr);
  button.mouse_up({500, 5});
  button.mouse_up({5, 5});
  const bool flat = button.is_flat();
  button.set_flat(false);
  const std::vector<Message> messages = inbox.messages();

  // Then
  EXPECT_TRUE(hovered.frame_flags.has(look::ControlState::flat));
  EXPECT_TRUE(hovered.frame_flags.has(look::ControlState::hover));
  EXPECT_TRUE(hovered.plain_background);
  EXPECT_FALSE(pressed.frame_flags.has(look::ControlState::flat));
  EXPECT_TRUE(flat);
  EXPECT_FALSE(button.is_flat());
  EXPECT_EQ(button.value(), widgets::control_off);
  EXPECT_TRUE(messages.empty());
}

TEST(ButtonTest, AToggleButtonFollowsTheMouseWhilePressed) {
  // What is tested: A toggle button that is off, pressed, moved out, moved
  //   back, released; then, on, pressed, moved out and released outside.
  // Success criteria: Pressed it shows the other state, outside again its
  //   own: on, off, on, and stays on when released inside (sending once).
  //   Pressed while on it shows off, outside on again, and released outside
  //   it stays on without sending.
  // Why it matters: Haiku's toggle buttons let a click be canceled by
  //   dragging away, as push buttons.
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  const Inbox inbox;
  const ButtonWindow built(inbox);
  widgets::Button& button = *built.button;
  button.set_behavior(widgets::Button::Behavior::toggle);
  std::vector<std::int32_t> values;
  const auto note = [&values, &button] { values.push_back(button.value()); };

  // When
  button.mouse_down({5, 5});
  note();
  button.mouse_moved({500, 5}, MouseTransit::exited, nullptr);
  note();
  button.mouse_moved({6, 5}, MouseTransit::entered, nullptr);
  note();
  button.mouse_up({6, 5});
  note();
  button.mouse_down({5, 5});
  note();
  button.mouse_moved({500, 5}, MouseTransit::exited, nullptr);
  note();
  button.mouse_up({500, 5});
  note();
  const std::vector<Message> messages = inbox.messages();

  // Then
  EXPECT_EQ(values, (std::vector<std::int32_t>{1, 0, 1, 1, 0, 1, 1}));
  EXPECT_EQ(messages.size(), 1U);
}

TEST(ButtonTest, AToggleButtonTogglesFromTheKeyboard) {
  // What is tested: A toggle button that is off, given Space, Enter and
  //   Space again.
  // Success criteria: Each key toggles it, on, off, on, and sends one
  //   message each.
  // Why it matters: Haiku's BButton switched a toggle button on from the
  //   keyboard but never off, while the mouse toggled it; a keyboard user
  //   could not undo it (API consistency analysis 2026-12-16T15-02-14, finding
  //   21).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  const Inbox inbox;
  const ButtonWindow built(inbox);
  widgets::Button& button = *built.button;
  button.set_behavior(widgets::Button::Behavior::toggle);
  std::vector<std::int32_t> values;

  // When
  for (const char key : {keys::space, keys::enter, keys::space}) {
    button.key_down(std::string(1, key));
    values.push_back(button.value());
  }
  const std::vector<Message> messages = inbox.messages();

  // Then
  EXPECT_EQ(values, (std::vector<std::int32_t>{1, 0, 1}));
  EXPECT_EQ(messages.size(), 3U);
}

TEST(ButtonTest, KeysLabelsAndDefaultsAtTheEdges) {
  // What is tested: A disabled button given Enter; an enabled one given
  //   "a" and "ab"; set_label(); get_preferred_size() into the height only;
  //   its accessible info into nothing and as a default button; made the
  //   default twice, then not default, then not default again; another
  //   button not default made not default.
  // Success criteria: Disabled, Enter sends nothing; other keys are
  //   Control's and send nothing. The label changes; the preferred height
  //   is the button's. A default button is announced as default; making it
  //   default twice changes its frame once, undoing it moves it back.
  // Why it matters: Haiku's BButton grows by 3 on each side as the default
  //   button; repeated calls must not grow it again.
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  const Inbox inbox;
  ButtonWindow built(inbox);
  widgets::Button& button = *built.button;
  auto* other = dynamic_cast<widgets::Button*>(
      built.window.add_child(std::make_unique<widgets::Button>(
          gfx::Rect{150, 10, 250, 40}, "other", "Other", nullptr)));
  const gfx::Rect plain = button.frame();

  // When
  button.set_enabled(false);
  button.key_down(std::string(1, keys::enter));
  button.set_enabled(true);
  button.key_down("a");
  button.key_down("ab");
  button.set_label("Open");
  float height = 0;
  button.get_preferred_size(nullptr, &height);
  button.get_accessible_info(nullptr);
  button.make_default(true);
  const gfx::Rect grown = button.frame();
  button.make_default(true);
  const gfx::Rect again = button.frame();
  accessibility::AccessibleInfo info;
  button.get_accessible_info(&info);
  button.make_default(false);
  button.make_default(false);
  other->make_default(false);
  const std::vector<Message> messages = inbox.messages();

  // Then
  EXPECT_TRUE(messages.empty());
  EXPECT_EQ(button.label(), "Open");
  EXPECT_EQ(height, button.preferred_size().h);
  EXPECT_EQ(grown, (gfx::Rect{plain.x0 - 3, plain.y0 - 3, plain.x1 + 3,
                              plain.y1 + 3}));
  EXPECT_EQ(again, grown);
  EXPECT_TRUE(info.states.has(accessibility::AccessibleState::is_default));
  EXPECT_EQ(button.frame(), plain);
  EXPECT_EQ(built.window.default_button(), nullptr);
  EXPECT_FALSE(other->is_default());
}

TEST(ButtonTest, ADefaultButtonStaysLargerInANewLook) {
  // What is tested: A button made at a frame 30 high, made the default button,
  //   told the look changed, then made a plain button again.
  // Success criteria: It stays 36 high in the new look and is 30 high as a
  //   plain button.
  // Why it matters: The new look gave it the plain height, so that taking the
  //   default away left it 6 lower than it was made (defect analysis
  //   2026-12-23T20-33-14, finding 15).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  const Inbox inbox;
  ButtonWindow built(inbox);
  auto* button = dynamic_cast<widgets::Button*>(
      built.window.add_child(std::make_unique<widgets::Button>(
          gfx::Rect{150, 10, 250, 40}, "other", "Other", nullptr)));
  const float plain = button->frame().height();
  button->make_default(true);
  Message changed(msg_look_changed);

  // When
  button->message_received(&changed);
  const float as_default = button->frame().height();
  button->make_default(false);

  // Then
  EXPECT_EQ(as_default, plain + 6);
  EXPECT_EQ(button->frame().height(), plain);
}

}  // namespace
