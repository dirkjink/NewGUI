/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The switch, the stepper and sizes a look decides (specification 18.14):
// Switch and ControlLook::draw_switch()/switch_size(), a spinner's buttons as
// a stepper (has_stepper(), draw_stepper_button()), the sides of check boxes
// and radio buttons (control_height()) and the slider's thumb
// (slider_thumb_size()).

#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/radio_button.hpp>
#include <libngui/widgets/slider.hpp>
#include <libngui/widgets/spinner.hpp>
#include <libngui/widgets/switch.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;

// What the looks below drew: the flags of each switch, the arrows and
// frames of the stepper's halves, the boxes of check boxes and radio
// buttons, the frames of text fields.
struct Seen {
  std::vector<look::ControlStateFlags> switches;
  std::vector<std::pair<look::ArrowDirection, gfx::Rect>> stepper;
  std::vector<gfx::Rect> boxes;
  std::vector<gfx::Rect> text_fields;
};
Seen& seen() {
  static Seen value;
  return value;
}

// A look with a switch of 40 x 20, a stepper, boxes 14 on a side, a
// slider thumb of 20 x 16 (14 x 20 upright) and text fields whose text lies
// 6 in from the sides and 5 from top and bottom; it records into seen.
class SizingLook : public StubLook {
 public:
  look::LookInfo info() const override {
    return {.id = "sizing",
            .display_name = "Sizing",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  std::optional<float> control_height(
      look::ControlKind kind, const text::TextSystem& /*text*/) const override {
    if (kind == look::ControlKind::check_box ||
        kind == look::ControlKind::radio_button) {
      return 14.0F;
    }
    return std::nullopt;
  }

  gfx::Size switch_size(const text::TextSystem& /*text*/) const override {
    return {40, 20};
  }

  void draw_switch(look::DrawContext& /*context*/, gfx::Rect& /*rect*/,
                   const gfx::Color& /*base*/,
                   look::ControlStateFlags flags) const override {
    seen().switches.push_back(flags);
  }

  bool has_stepper() const override { return true; }

  look::Insets text_control_insets(
      const text::TextSystem& /*text*/) const override {
    return {.left = 6, .top = 5, .right = 6, .bottom = 5};
  }

  void draw_text_control_border(look::DrawContext& /*unused*/, gfx::Rect& rect,
                                const gfx::Color& /*unused*/,
                                look::ControlStateFlags /*unused*/,
                                look::BorderFlags /*unused*/) const override {
    seen().text_fields.push_back(rect);
  }

  void draw_stepper_button(look::DrawContext& /*context*/, gfx::Rect& rect,
                           const gfx::Color& /*base*/,
                           look::ControlStateFlags /*flags*/,
                           look::ArrowDirection direction) const override {
    seen().stepper.emplace_back(direction, rect);
  }

  void draw_check_box(look::DrawContext& /*unused*/, gfx::Rect& rect,
                      const gfx::Color& /*unused*/,
                      look::ControlStateFlags /*unused*/) const override {
    seen().boxes.push_back(rect);
  }

  void draw_radio_button(look::DrawContext& /*unused*/, gfx::Rect& rect,
                         const gfx::Color& /*unused*/,
                         look::ControlStateFlags /*unused*/) const override {
    seen().boxes.push_back(rect);
  }

  std::optional<gfx::Size> slider_thumb_size(
      const text::TextSystem& /*text*/,
      layout::Orientation orientation) const override {
    return orientation == layout::Orientation::horizontal ? gfx::Size{20, 16}
                                                          : gfx::Size{16, 20};
  }
};

// \a window in the look "sizing".
void use_sizing_look(Window& window) {
  static const bool registered =
      look::LookRegistry::get_default()
          .add("sizing", [] { return std::make_shared<const SizingLook>(); })
          .has_value();
  (void)registered;
  ASSERT_TRUE(window.set_control_look("sizing").has_value());
}

// \a view recorded with the current palette.
void record(View& view) {
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  (void)view.record_tree(
      {.caps = caps, .palette = palette, .text = text, .scale = 1});
}

TEST(SwitchStepperTest, ASwitchIsOnOrOff) {
  // What is tested: A switch "Wi-Fi" in a window whose look makes
  //   switches 40 x 20; switched with space, Enter, a click inside and a
  //   click released outside; set to 7; drawn off and on; its accessible
  //   info.
  // Success criteria: It is as high as the switch and as wide as the
  //   switch, the label spacing and the label; space and Enter and the
  //   click inside switch it, the click released outside not; 7 is on. The
  //   look draws it with ControlState::activated only when on. Its role is
  //   toggle_switch, checked while on.
  // Why it matters: macOS has on/off switches (NSSwitch) where Haiku has
  //   only check boxes; Switch is the control for them, drawn and sized by
  //   the look.
  //
  // Given
  Window window({0, 0, 300, 100}, "switch");
  use_sizing_look(window);
  auto* toggle = dynamic_cast<widgets::Switch*>(window.add_child(
      std::make_unique<widgets::Switch>("wifi", "Wi-Fi", nullptr)));
  seen() = {};

  // When
  const gfx::Size preferred = toggle->preferred_size();
  toggle->resize_to(preferred.w, preferred.h);
  const std::int32_t initial = toggle->value();
  record(*toggle);
  toggle->key_down(" ");
  const std::int32_t after_space = toggle->value();
  toggle->invalidate();
  record(*toggle);
  toggle->key_down("\n");
  const std::int32_t after_enter = toggle->value();
  toggle->mouse_down({5, 5});
  toggle->mouse_up({5, 5});
  const std::int32_t after_click = toggle->value();
  toggle->mouse_down({5, 5});
  toggle->mouse_moved({500, 5}, MouseTransit::exited, nullptr);
  toggle->mouse_up({500, 5});
  const std::int32_t after_outside = toggle->value();
  toggle->set_value(7);
  accessibility::AccessibleInfo info;
  toggle->get_accessible_info(&info);

  // Then
  EXPECT_EQ(preferred.h, 20);
  EXPECT_GT(preferred.w, 40 + 5);
  EXPECT_EQ(initial, widgets::control_off);
  EXPECT_EQ(after_space, widgets::control_on);
  EXPECT_EQ(after_enter, widgets::control_off);
  EXPECT_EQ(after_click, widgets::control_on);
  EXPECT_EQ(after_outside, widgets::control_on);
  EXPECT_EQ(toggle->value(), widgets::control_on);
  ASSERT_EQ(seen().switches.size(), 2U);
  EXPECT_FALSE(seen().switches[0].has(look::ControlState::activated));
  EXPECT_TRUE(seen().switches[1].has(look::ControlState::activated));
  EXPECT_EQ(info.role, accessibility::AccessibleRole::toggle_switch);
  EXPECT_TRUE(info.states.has(accessibility::AccessibleState::checked));
  EXPECT_EQ(accessibility::accessible_role_name(
                accessibility::AccessibleRole::toggle_switch),
            "switch");
}

TEST(SwitchStepperTest, ALabelAloneMakesASwitch) {
  // What is tested: A switch made from the label "Wi-Fi" alone, and one
  // with a message, as a check box is.
  // Success criteria: Both have the label and no name, are navigable and
  // off; the second has the message.
  // Why it matters: Button, CheckBox and RadioButton have this
  // constructor; Switch, documented "as CheckBox", lacked it (API
  // consistency analysis 2026-12-16T15-02-14, finding 82).
  //
  // Given / When
  const widgets::Switch plain("Wi-Fi");
  const widgets::Switch with_message("Bluetooth", std::make_unique<Message>(7));

  // Then
  EXPECT_EQ(plain.label(), "Wi-Fi");
  EXPECT_EQ(plain.name(), "");
  EXPECT_EQ(plain.message(), nullptr);
  EXPECT_TRUE(plain.flags().has(ViewFlag::navigable));
  EXPECT_EQ(plain.value(), 0);
  ASSERT_NE(with_message.message(), nullptr);
  EXPECT_EQ(with_message.message()->what, 7U);
}

TEST(SwitchStepperTest, ALookWithoutASwitchDrawsASlider) {
  // What is tested: ControlLook::draw_switch() and switch_size() as a look
  //   without a switch of its own has them (the stub's), on.
  // Success criteria: The switch is a slider's bar and its thumb; it is
  //   twice as wide as high, as high as the plain font's line plus 2.
  // Why it matters: Haiku's looks have no switch; Switch must still look
  //   like one with them, from the slider they draw.
  //
  // Given
  const StubLook look;
  const FixedTextSystem text;
  gfx::Canvas canvas({0, 0, 100, 40});
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = palette,
                            .text = text,
                            .scale = 1};
  gfx::Rect rect{0, 0, 40, 20};

  // When
  look.draw_switch(context, rect, {}, look::ControlState::activated);
  const gfx::Size size = look.switch_size(text);

  // Then
  EXPECT_EQ(look.calls(),
            (std::vector<std::string>{"DrawSliderBar", "DrawSliderThumb"}));
  const text::FontHeight height = text.height(text::FontRole::plain);
  EXPECT_EQ(size.h, std::ceil(height.ascent + height.descent) + 2);
  EXPECT_EQ(size.w, 2 * size.h);
}

TEST(SwitchStepperTest, ASpinnersButtonsAreAStepper) {
  // What is tested: A spinner of 200 x 24 at a frame, made outside a
  //   window and added to one whose look has a stepper; recorded.
  // Success criteria: The increment button lies above the decrement,
  //   both one button wide at the right, together as high as the spinner
  //   is; the text field ends before them. The look draws the halves with
  //   draw_stepper_button(), up and down.
  // Why it matters: macOS steps a value with a stepper (NSStepper) beside
  //   the field, its two halves stacked; Haiku puts two buttons side by
  //   side.
  //
  // Given
  Window window({0, 0, 300, 100}, "stepper");
  use_sizing_look(window);
  auto spinner = std::make_unique<widgets::Spinner>(gfx::Rect{0, 0, 200, 24},
                                                    "spinner", "", nullptr);
  seen() = {};

  // When
  auto* added =
      dynamic_cast<widgets::Spinner*>(window.add_child(std::move(spinner)));
  record(*added);

  // Then
  const View* increment = added->find_view("increment");
  const View* decrement = added->find_view("decrement");
  ASSERT_NE(increment, nullptr);
  ASSERT_NE(decrement, nullptr);
  const gfx::Rect up = increment->frame();
  const gfx::Rect down = decrement->frame();
  EXPECT_EQ(up.x0, down.x0);
  EXPECT_EQ(up.x1, down.x1);
  EXPECT_EQ(up.y1, down.y0);
  EXPECT_EQ(up.y0, 0);
  EXPECT_EQ(down.y1, 24);
  EXPECT_EQ(up.x1, 198);
  ASSERT_EQ(seen().stepper.size(), 2U);
  EXPECT_TRUE((seen().stepper[0].first == look::ArrowDirection::up &&
               seen().stepper[1].first == look::ArrowDirection::down) ||
              (seen().stepper[0].first == look::ArrowDirection::down &&
               seen().stepper[1].first == look::ArrowDirection::up));
}

TEST(SwitchStepperTest, ASpinnersFieldHasTheMarginOfATextControl) {
  // What is tested: A spinner of 200 x 24 at a frame in a window whose
  //   look lays a text control's text 6 in from the sides and 5 from top
  //   and bottom (text_control_insets()) and has a stepper; recorded.
  // Success criteria: The look draws the field's frame at {0, 0, 177,
  //   24}, a pixel before the stepper (20 wide, 2 from the right); the
  //   text view lies inside it by the look's margin, {6, 5, 171, 19}.
  // Why it matters: The spinner kept Haiku's margin of 2 whatever the
  //   look; the macOS look's text view then lay over the field's edge and
  //   its focus ring (drawn under it), and the text touched the edge,
  //   unlike in a text control of the same look.
  //
  // Given
  Window window({0, 0, 300, 100}, "margin");
  use_sizing_look(window);
  auto spinner = std::make_unique<widgets::Spinner>(gfx::Rect{0, 0, 200, 24},
                                                    "spinner", "", nullptr);
  seen() = {};

  // When
  auto* added =
      dynamic_cast<widgets::Spinner*>(window.add_child(std::move(spinner)));
  record(*added);

  // Then
  ASSERT_EQ(seen().text_fields.size(), 1U);
  EXPECT_EQ(seen().text_fields[0], (gfx::Rect{0, 0, 177, 24}));
  EXPECT_EQ(added->text_view()->frame(), (gfx::Rect{6, 5, 171, 19}));
  const View* increment = added->find_view("increment");
  ASSERT_NE(increment, nullptr);
  EXPECT_EQ(increment->frame().x0, 178);
  EXPECT_EQ(increment->frame().x1, 198);
}

TEST(SwitchStepperTest, TheLookSetsBoxesAndTheSlidersThumb) {
  // What is tested: A check box and a radio button in a window whose look
  //   makes their boxes 14 on a side, recorded; a horizontal slider of
  //   200 x 40 whose look makes the thumb 20 x 16, at its minimum and its
  //   maximum, and an upright one of 40 x 200 (thumb 16 x 20).
  // Success criteria: Both boxes are 14 on a side. The thumb is 20 x 16,
  //   centered on the bar across it, and stays inside the slider at both
  //   ends; upright 16 x 20, centered across the bar.
  // Why it matters: macOS's boxes are 16 points and its slider's thumb
  //   20 x 16 at its font of 13; Haiku derives them from the font.
  //
  // Given
  Window window({0, 0, 400, 300}, "sizes");
  use_sizing_look(window);
  auto* check = window.add_child(std::make_unique<widgets::CheckBox>(
      gfx::Rect{0, 0, 100, 24}, "check", "Check", nullptr));
  auto* radio = window.add_child(std::make_unique<widgets::RadioButton>(
      gfx::Rect{0, 30, 100, 54}, "radio", "Radio", nullptr));
  auto* slider = dynamic_cast<widgets::Slider*>(
      window.add_child(std::make_unique<widgets::Slider>(
          gfx::Rect{0, 60, 200, 100}, "slider", "", nullptr, 0, 10)));
  auto* upright = dynamic_cast<widgets::Slider*>(
      window.add_child(std::make_unique<widgets::Slider>(
          gfx::Rect{210, 0, 250, 200}, "upright", "", nullptr, 0, 10)));
  upright->set_orientation(layout::Orientation::vertical);
  seen() = {};

  // When
  record(*check);
  record(*radio);
  slider->set_value(0);
  const gfx::Rect at_minimum = slider->thumb_frame();
  slider->set_value(10);
  const gfx::Rect at_maximum = slider->thumb_frame();
  const gfx::Rect bar = slider->bar_frame();
  const gfx::Rect upright_thumb = upright->thumb_frame();
  const gfx::Rect upright_bar = upright->bar_frame();

  // Then
  ASSERT_EQ(seen().boxes.size(), 2U);
  for (const gfx::Rect& box : seen().boxes) {
    EXPECT_EQ(box.width(), 14);
    EXPECT_EQ(box.height(), 14);
  }
  EXPECT_EQ(at_minimum.width(), 20);
  EXPECT_EQ(at_minimum.height(), 16);
  EXPECT_GE(at_minimum.x0, 0);
  EXPECT_LE(at_maximum.x1, 200);
  EXPECT_NEAR((at_minimum.y0 + at_minimum.y1) / 2, (bar.y0 + bar.y1) / 2, 0.5F);
  EXPECT_EQ(upright_thumb.width(), 16);
  EXPECT_EQ(upright_thumb.height(), 20);
  EXPECT_NEAR((upright_thumb.x0 + upright_thumb.x1) / 2,
              (upright_bar.x0 + upright_bar.x1) / 2, 0.5F);
}

TEST(SwitchStepperTest, ASwitchShowsItsPressAndIgnoresWhatIsNotForIt) {
  // What is tested: A switch made with a frame and without a label: its
  //   sizes, its alignment, its preferred size into nothing and into both;
  //   pressed and drawn; moved, released without a press; disabled and
  //   pressed; "a" and "ab"; set_value() to its value; its accessible
  //   info into nothing; then given the label "Wi-Fi".
  // Success criteria: Without a label the switch is as large as the look's
  //   switch (40 × 20) in every size and aligned left in the middle; it
  //   draws only the switch, clicked while pressed. Moves and releases
  //   without a press and presses while disabled change nothing; other
  //   keys pass to View; the same value changes nothing. The label widens
  //   it by the spacing (5) and the label (35).
  // Why it matters: Switch is NewGUI's own control (18.14); a look decides
  //   its size and it must not toggle by accident.
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 300, 100}, "switch");
  use_sizing_look(window);
  auto* toggle = dynamic_cast<widgets::Switch*>(
      window.add_child(std::make_unique<widgets::Switch>(
          gfx::Rect{0, 0, 60, 30}, "plain", "", nullptr)));
  seen() = {};

  // When
  const gfx::Size min = toggle->min_size();
  const gfx::Size max = toggle->max_size();
  const layout::Alignment alignment = toggle->layout_alignment();
  toggle->get_preferred_size(nullptr, nullptr);
  float width = 0;
  float height = 0;
  toggle->get_preferred_size(&width, &height);
  toggle->mouse_down({5, 5});
  toggle->invalidate();
  record(*toggle);
  toggle->mouse_moved({6, 5}, MouseTransit::inside, nullptr);
  toggle->mouse_up({6, 5});
  const std::int32_t clicked = toggle->value();
  toggle->mouse_moved({500, 5}, MouseTransit::exited, nullptr);
  toggle->mouse_up({5, 5});
  toggle->set_enabled(false);
  toggle->mouse_down({5, 5});
  toggle->mouse_up({5, 5});
  toggle->set_enabled(true);
  toggle->key_down("a");
  toggle->key_down("ab");
  toggle->set_value(widgets::control_on);
  toggle->get_accessible_info(nullptr);
  toggle->set_label("Wi-Fi");
  const gfx::Size labeled = toggle->preferred_size();

  // Then
  EXPECT_EQ(min, (gfx::Size{40, 20}));
  EXPECT_EQ(max, (gfx::Size{40, 20}));
  EXPECT_EQ(alignment.horizontal, layout::HorizontalAlignment::left);
  EXPECT_EQ(alignment.vertical, layout::VerticalAlignment::middle);
  EXPECT_EQ(width, 40);
  EXPECT_EQ(height, 20);
  ASSERT_EQ(seen().switches.size(), 1U);
  EXPECT_TRUE(seen().switches[0].has(look::ControlState::clicked));
  EXPECT_EQ(clicked, widgets::control_on);
  EXPECT_EQ(toggle->value(), widgets::control_on);
  EXPECT_EQ(labeled, (gfx::Size{40 + 5 + (7 * 5), 20}));
}

}  // namespace
