/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// AbstractSpinner and its parts, through Spinner and DecimalSpinner: what the
// look is asked to draw for the buttons, the field and the label; the
// buttons under the mouse; the field's keys; the label and field as two
// layout items; sizes, divider, label and state; scripting and assistive
// technology.

#include "look/stub_look.hpp"
#include "support/control_window.hpp"
#include "support/fixed_text_system.hpp"
#include "support/inbox.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/grid_layout.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/locale/number_format.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/message_filter.hpp>
#include <libngui/messenger.hpp>
#include <libngui/property_info.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/abstract_spinner.hpp>
#include <libngui/widgets/decimal_spinner.hpp>
#include <libngui/widgets/range.hpp>
#include <libngui/widgets/spinner.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <limits>
#include <memory>
#include <optional>
#include <regex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// What the looks below were asked to draw.
struct SpinSeen {
  std::vector<gfx::Color> frame_bases;  // draw_button_frame's base
  std::vector<gfx::Color> backgrounds;  // draw_button_background's base
  std::vector<look::ControlStateFlags> button_flags;
  std::vector<look::ArrowDirection> arrows;
  std::vector<std::pair<look::ArrowDirection, look::ControlStateFlags>>
      steppers;
  std::vector<look::ControlStateFlags> fields;
  std::vector<gfx::Point> labels;
};
SpinSeen& seen() {
  static SpinSeen value;
  return value;
}

// The stub look (label spacing 5), recording a spinner's drawing into seen;
// text fields 2 in from every side.
class SpinnerRecordingLook : public StubLook {
 public:
  using StubLook::draw_button_background;
  using StubLook::draw_button_frame;
  using StubLook::draw_label;

  look::LookInfo info() const override {
    return {.id = "spinner recording",
            .display_name = "Spinner recording",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  look::Insets text_control_insets(
      const text::TextSystem& /*text*/) const override {
    return {.left = 2, .top = 2, .right = 2, .bottom = 2};
  }

  void draw_button_frame(look::DrawContext& /*unused*/, gfx::Rect& rect,
                         const gfx::Color& base, const gfx::Color& /*unused*/,
                         look::ControlStateFlags flags,
                         look::BorderFlags /*unused*/) const override {
    seen().frame_bases.push_back(base);
    seen().button_flags.push_back(flags);
    rect.inset_by(1, 1);
  }

  void draw_button_background(look::DrawContext& /*unused*/,
                              gfx::Rect& /*unused*/, const gfx::Color& base,
                              look::ControlStateFlags /*unused*/,
                              look::BorderFlags /*unused*/,
                              layout::Orientation /*unused*/) const override {
    seen().backgrounds.push_back(base);
  }

  void draw_arrow_shape(look::DrawContext& /*unused*/, gfx::Rect& /*unused*/,
                        const gfx::Color& /*unused*/,
                        look::ArrowDirection direction,
                        look::ControlStateFlags /*unused*/,
                        float /*unused*/) const override {
    seen().arrows.push_back(direction);
  }

  void draw_text_control_border(look::DrawContext& /*unused*/,
                                gfx::Rect& /*unused*/,
                                const gfx::Color& /*unused*/,
                                look::ControlStateFlags flags,
                                look::BorderFlags /*unused*/) const override {
    seen().fields.push_back(flags);
  }

  void draw_label(look::DrawContext& /*unused*/, std::string_view /*unused*/,
                  const gfx::Color& /*unused*/,
                  look::ControlStateFlags /*unused*/, const gfx::Point& where,
                  const gfx::Color* /*unused*/) const override {
    seen().labels.push_back(where);
  }

  void draw_stepper_button(look::DrawContext& /*unused*/, gfx::Rect& /*unused*/,
                           const gfx::Color& /*unused*/,
                           look::ControlStateFlags flags,
                           look::ArrowDirection direction) const override {
    seen().steppers.emplace_back(direction, flags);
  }
};

// The recording look with a stepper, text fields 30 high and no margin
// around their text.
class StepperRecordingLook : public SpinnerRecordingLook {
 public:
  look::LookInfo info() const override {
    return {.id = "spinner stepper",
            .display_name = "Spinner stepper",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  bool has_stepper() const override { return true; }

  look::Insets text_control_insets(
      const text::TextSystem& /*text*/) const override {
    return {.left = 0, .top = 0, .right = 0, .bottom = 0};
  }

  std::optional<float> control_height(
      look::ControlKind kind, const text::TextSystem& /*text*/) const override {
    if (kind == look::ControlKind::text_control) {
      return 30.0F;
    }
    return std::nullopt;
  }
};

void register_looks() {
  static const bool registered =
      look::LookRegistry::get_default().add(
          "spinner recording",
          [] { return std::make_shared<const SpinnerRecordingLook>(); }) &&
      look::LookRegistry::get_default().add("spinner stepper", [] {
        return std::make_shared<const StepperRecordingLook>();
      });
  (void)registered;
}

// \a view and its descendants invalidated.
void invalidate_all(View& view) {
  view.invalidate();
  for (std::int32_t i = 0; i < view.count_children(); i++) {
    invalidate_all(*view.child_at(i));
  }
}

// \a view recorded anew with the fixed text system in \a palette.
gfx::DisplayListRef record(
    View& view, const look::Palette& palette = look::Palette::current()) {
  invalidate_all(view);
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  return view.record_tree(
      {.caps = caps, .palette = palette, .text = text, .scale = 1});
}

// The bars of a + or - in \a list: its filled rectangles one pixel thin.
std::vector<gfx::Rect> bars(const gfx::DisplayList& list) {
  static const std::regex fill(
      R"(FillRect rect=\[([-0-9.]+) ([-0-9.]+) ([-0-9.]+) ([-0-9.]+)\])");
  const std::string dump = gfx::dump_text(list);
  std::vector<gfx::Rect> found;
  for (auto it = std::sregex_iterator(dump.begin(), dump.end(), fill);
       it != std::sregex_iterator(); ++it) {
    const gfx::Rect rect{std::stof((*it)[1].str()), std::stof((*it)[2].str()),
                         std::stof((*it)[3].str()), std::stof((*it)[4].str())};
    if (rect.width() == 1 || rect.height() == 1) {
      found.push_back(rect);
    }
  }
  return found;
}

float brightness(const gfx::Color& color) {
  return color.r + color.g + color.b;
}

TEST(AbstractSpinnerTest, TheButtonsDrawTheirStyleAndState) {
  // What is tested: Recording a spinner (0 to 5, at 5) 200 × 24 in each
  //   button style; on dark buttons; spinners 24 and 25 high with plus and
  //   minus.
  // Success criteria: Horizontal arrows point left (decrement) and right
  //   (increment), vertical ones down and up; plus and minus draw no
  //   arrows. At the maximum the increment button is disabled, both are
  //   controls. On light buttons the frames are darker than the
  //   background, on dark ones lighter. The + has a bar of odd length with
  //   the upright bar in its exact middle, the - one bar, at both heights.
  // Why it matters: Haiku's SpinnerButton::Draw(): the buttons show their
  //   direction and whether they still step, in light and dark themes.
  //
  // Given
  register_looks();
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 400, 200}, "spinners");
  ASSERT_TRUE(window.set_control_look("spinner recording").has_value());
  auto* spinner = dynamic_cast<widgets::Spinner*>(
      window.add_child(std::make_unique<widgets::Spinner>(
          gfx::Rect{10, 10, 210, 34}, "count", "Count:", nullptr)));
  spinner->set_range(0, 5);
  spinner->set_value(5);
  auto* tall = dynamic_cast<widgets::Spinner*>(
      window.add_child(std::make_unique<widgets::Spinner>(
          gfx::Rect{10, 40, 210, 65}, "tall", "", nullptr)));

  // When
  std::vector<std::vector<look::ArrowDirection>> arrows;
  for (const widgets::SpinnerButtonStyle style :
       {widgets::SpinnerButtonStyle::horizontal_arrows,
        widgets::SpinnerButtonStyle::vertical_arrows,
        widgets::SpinnerButtonStyle::plus_minus}) {
    spinner->set_button_style(style);
    seen() = {};
    (void)record(*spinner);
    arrows.push_back(seen().arrows);
  }
  const SpinSeen light = seen();
  for (const char* name : {"decrement", "increment"}) {
    spinner->find_view(name)->set_view_color(gfx::Color{0.1F, 0.1F, 0.1F, 1});
  }
  seen() = {};
  (void)record(*spinner);
  const SpinSeen dark = seen();
  const std::vector<gfx::Rect> plus24 =
      bars(*record(*spinner->find_view("increment")));
  const std::vector<gfx::Rect> minus24 =
      bars(*record(*spinner->find_view("decrement")));
  const std::vector<gfx::Rect> plus25 =
      bars(*record(*tall->find_view("increment")));
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(arrows[0],
            (std::vector<look::ArrowDirection>{look::ArrowDirection::left,
                                               look::ArrowDirection::right}));
  EXPECT_EQ(arrows[1],
            (std::vector<look::ArrowDirection>{look::ArrowDirection::down,
                                               look::ArrowDirection::up}));
  EXPECT_TRUE(arrows[2].empty());
  ASSERT_EQ(light.button_flags.size(), 2U);
  EXPECT_FALSE(light.button_flags[0].has(look::ControlState::disabled));
  EXPECT_TRUE(light.button_flags[1].has(look::ControlState::disabled));
  EXPECT_TRUE(light.button_flags[0].has(look::ControlState::is_control));
  EXPECT_LT(brightness(light.frame_bases[0]), brightness(light.backgrounds[0]));
  ASSERT_EQ(dark.frame_bases.size(), 2U);
  EXPECT_GT(brightness(dark.frame_bases[0]), brightness(dark.backgrounds[0]));
  for (const std::vector<gfx::Rect>* plus : {&plus24, &plus25}) {
    ASSERT_EQ(plus->size(), 2U);
    const gfx::Rect across = (*plus)[0];
    const gfx::Rect upright = (*plus)[1];
    EXPECT_EQ(static_cast<int>(across.width()) % 2, 1);
    EXPECT_EQ(upright.width(), 1);
    EXPECT_EQ(upright.x0 - across.x0, across.x1 - upright.x1);
  }
  EXPECT_EQ(minus24.size(), 1U);
}

TEST(AbstractSpinnerTest, ALooksStepperStacksTheButtons) {
  // What is tested: A spinner (0 to 5, at 0) 200 × 40 in a look with a
  //   stepper, text fields 30 high and no field margin: its buttons, its
  //   minimum height, its recording; disabled. A spinner 4 high with a
  //   label wider than it.
  // Success criteria: The increment button lies above the decrement
  //   button, both one button wide (the height less 4) at the right; the
  //   minimum height is the look's 30. The look draws the decrement (down)
  //   disabled at the minimum, the increment (up) not; disabled, both.
  //   Buttons and a field with no room draw nothing, only the label.
  // Why it matters: macOS-like looks stack a stepper beside the field
  //   (18.14); the look decides the field's height.
  //
  // Given
  register_looks();
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 400, 200}, "spinners");
  ASSERT_TRUE(window.set_control_look("spinner stepper").has_value());
  auto* spinner = dynamic_cast<widgets::Spinner*>(
      window.add_child(std::make_unique<widgets::Spinner>(
          gfx::Rect{10, 10, 210, 50}, "count", "Count:", nullptr)));
  spinner->set_range(0, 5);
  auto* flat = dynamic_cast<widgets::Spinner*>(
      window.add_child(std::make_unique<widgets::Spinner>(
          gfx::Rect{10, 70, 70, 74}, "flat", "A very long label", nullptr)));

  // When
  const gfx::Rect increment = spinner->find_view("increment")->frame();
  const gfx::Rect decrement = spinner->find_view("decrement")->frame();
  const float min_height = spinner->min_size().h;
  seen() = {};
  (void)record(*spinner);
  const SpinSeen enabled = seen();
  spinner->set_enabled(false);
  seen() = {};
  (void)record(*spinner);
  const SpinSeen disabled = seen();
  seen() = {};
  (void)record(*flat);
  const SpinSeen nothing = seen();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(increment, (gfx::Rect{162, 0, 198, 20}));
  EXPECT_EQ(decrement, (gfx::Rect{162, 20, 198, 40}));
  EXPECT_EQ(min_height, 30);
  ASSERT_EQ(enabled.steppers.size(), 2U);
  EXPECT_EQ(enabled.steppers[0].first, look::ArrowDirection::down);
  EXPECT_TRUE(enabled.steppers[0].second.has(look::ControlState::disabled));
  EXPECT_EQ(enabled.steppers[1].first, look::ArrowDirection::up);
  EXPECT_FALSE(enabled.steppers[1].second.has(look::ControlState::disabled));
  EXPECT_TRUE(enabled.button_flags.empty());
  ASSERT_EQ(disabled.steppers.size(), 2U);
  EXPECT_TRUE(disabled.steppers[1].second.has(look::ControlState::disabled));
  EXPECT_TRUE(nothing.steppers.empty());
  EXPECT_TRUE(nothing.fields.empty());
  EXPECT_EQ(nothing.labels.size(), 1U);
}

// A window with the spinner "count" (0 to 5) at (10, 10), 200 × 24, in the
// look \a look.
std::function<void(Window&)> spinner_window(std::string_view look) {
  return [look](Window& window) {
    register_looks();
    (void)window.set_control_look(look);
    auto spinner = std::make_unique<widgets::Spinner>(
        gfx::Rect{10, 10, 210, 34}, "count", "Count:", nullptr);
    spinner->set_range(0, 5);
    (void)window.add_child(std::move(spinner));
  };
}

// The spinner's value.
std::int32_t value_of(ControlWindow& window) {
  return window.with<widgets::Spinner>(
      "count", [](widgets::Spinner& spinner) { return spinner.value(); });
}

// What the look drew for the view \a name, recorded on the window's thread.
SpinSeen drawn(ControlWindow& window, std::string_view name) {
  return window.with<View>(name, [](View& view) {
    seen() = {};
    (void)record(view);
    return seen();
  });
}

// A mouse message \a what at \a where with \a buttons to the window.
void mouse(ControlWindow& window, std::uint32_t what, gfx::Point where,
           std::int32_t buttons) {
  Message message(what);
  (void)message.add_point("where", where);
  (void)message.add_int32("buttons", buttons);
  window.send(message);
}

TEST(AbstractSpinnerTest, ItsRepetitionIsAToolkitMessage) {
  // What is tested: With a ManualClock, the increment button pressed and
  //   held for 1 s, then released; a common filter of the window notes the
  //   what of every message for the button.
  // Success criteria: Besides the mouse messages the button got its
  //   repetitions, and every message it got is a toolkit message
  //   (Message::is_system()).
  // Why it matters: A message monitor leaves out the toolkit's own
  //   messages by is_system(); the repetition had the code 'rept' and
  //   filled such a log while a button was held.
  //
  // Given
  ManualClock clock;
  Clock::set_default(&clock);
  auto seen = std::make_shared<std::vector<std::uint32_t>>();
  {
    ControlWindow window(
        "Spinner", {100, 100, 400, 200}, [seen](Window& built) {
          spinner_window("spinner recording")(built);
          (void)built.add_common_filter(std::make_unique<MessageFilter>(
              MessageDelivery::any, MessageSource::any, std::nullopt,
              [seen](Message* message, Handler** target, MessageFilter*) {
                if (*target != nullptr && (*target)->name() == "increment") {
                  seen->push_back(message->what);
                }
                return FilterResult::dispatch;
              }));
        });
    const gfx::Point on_increment{10 + 188, 10 + 12};

    // When
    mouse(window, msg_mouse_moved, on_increment, 1);
    mouse(window, msg_mouse_down, on_increment, 1);
    for (int step = 0; step < 5; step++) {
      clock.advance(200ms);
      (void)value_of(window);
    }
    mouse(window, msg_mouse_up, on_increment, 0);
    (void)value_of(window);
  }
  Clock::set_default(nullptr);

  // Then
  const auto repetitions = std::ranges::count_if(*seen, [](std::uint32_t what) {
    return what != msg_mouse_moved && what != msg_mouse_down &&
           what != msg_mouse_up;
  });
  EXPECT_GE(repetitions, 1);
  for (const std::uint32_t what : *seen) {
    EXPECT_TRUE(Message(what).is_system()) << Message(what).to_string();
  }
}

TEST(AbstractSpinnerTest, TheButtonsFollowTheMouse) {
  // What is tested: With a ManualClock, in a running window: the mouse
  //   moved onto the increment button without a button pressed, then with
  //   one; pressed there; moved off the button while pressed, the clock on
  //   by 400 ms; a repetition message without a press; another message to
  //   the button. Then in a stepper look the increment button pressed.
  // Success criteria: Over the button its background is drawn darker than
  //   before; moved over with a button pressed it is not. The press steps
  //   once and draws the button activated. Leaving it releases it: no more
  //   steps. A stray repetition steps nothing. The stepper's half is drawn
  //   activated while pressed.
  // Why it matters: Haiku's SpinnerButton highlights under the mouse and
  //   stops repeating when the mouse leaves.
  //
  // Given
  ManualClock clock;
  Clock::set_default(&clock);
  {
    ControlWindow window("Spinner", {100, 100, 400, 200},
                         spinner_window("spinner recording"));
    const gfx::Point on_increment{10 + 188, 10 + 12};
    const SpinSeen before = drawn(window, "increment");

    // When
    mouse(window, msg_mouse_moved, on_increment, 0);
    mouse(window, msg_mouse_moved, {on_increment.x + 1, on_increment.y}, 0);
    const SpinSeen over = drawn(window, "increment");
    mouse(window, msg_mouse_moved, on_increment, 1);
    const SpinSeen held = drawn(window, "increment");
    mouse(window, msg_mouse_down, on_increment, 1);
    const SpinSeen pressed = drawn(window, "increment");
    const std::int32_t once = value_of(window);
    mouse(window, msg_mouse_moved, {5, 5}, 1);
    clock.advance(400ms);
    const std::int32_t left = value_of(window);
    mouse(window, msg_mouse_up, {5, 5}, 0);
    const bool stray = window.with<View>("increment", [](View& button) {
      Message repeat(four_char_code("_SPR"));
      button.message_received(&repeat);
      Message other(four_char_code("othr"));
      button.message_received(&other);
      return true;
    });

    // Then
    ASSERT_EQ(before.backgrounds.size(), 1U);
    ASSERT_EQ(over.backgrounds.size(), 1U);
    EXPECT_LT(brightness(over.backgrounds[0]),
              brightness(before.backgrounds[0]));
    ASSERT_EQ(held.backgrounds.size(), 1U);
    EXPECT_EQ(held.backgrounds[0], before.backgrounds[0]);
    ASSERT_EQ(pressed.button_flags.size(), 1U);
    EXPECT_TRUE(pressed.button_flags[0].has(look::ControlState::activated));
    EXPECT_EQ(once, 1);
    EXPECT_EQ(left, 1);
    EXPECT_TRUE(stray);
    EXPECT_EQ(value_of(window), 1);
  }
  {
    ControlWindow window("Spinner", {100, 100, 400, 200},
                         spinner_window("spinner stepper"));
    const gfx::Rect up = window.with<View>("increment", [](View& button) {
      return button.convert_to_window(button.bounds());
    });

    // When
    mouse(window, msg_mouse_down, {up.x0 + 2, up.y0 + 2}, 1);
    const SpinSeen pressed = drawn(window, "increment");
    mouse(window, msg_mouse_up, {up.x0 + 2, up.y0 + 2}, 0);

    // Then
    ASSERT_EQ(pressed.steppers.size(), 1U);
    EXPECT_TRUE(pressed.steppers[0].second.has(look::ControlState::activated));
  }
  Clock::set_default(nullptr);
}

// A window with the spinners "count" (0 to 5) at (10, 10) and "other" at
// (10, 50), "count" focused.
void two_spinners(Window& window) {
  auto count = std::make_unique<widgets::Spinner>(gfx::Rect{10, 10, 210, 34},
                                                  "count", "Count:", nullptr);
  count->set_range(0, 5);
  auto* focused = window.add_child(std::move(count));
  (void)window.add_child(std::make_unique<widgets::Spinner>(
      gfx::Rect{10, 50, 210, 74}, "other", "Other:", nullptr));
  focused->make_focus(true);
}

TEST(AbstractSpinnerTest, TheFieldsArrowsMoveTheCaretWhereTheyDoNotStep) {
  // What is tested: The focused spinner (0 to 5) in a running window: Left
  //   and Right with plus and minus buttons; Down with horizontal arrows;
  //   "3" typed and Tab; no key at all to the field.
  // Success criteria: Left, Right and Down (with horizontal arrows) move
  //   the caret and step nothing. Tab moves the focus to the next spinner,
  //   and leaving the field takes the typed 3.
  // Why it matters: Haiku's SpinnerTextView: only the arrows of the button
  //   style step; the others edit the text. Leaving the field must not
  //   lose what was typed.
  //
  // Given
  ControlWindow window("Spinners", {100, 100, 400, 200}, two_spinners);
  const auto caret = [&window] {
    return window.with<widgets::Spinner>(
        "count", [](widgets::Spinner& spinner) {
          std::int32_t start = 0;
          std::int32_t end = 0;
          spinner.text_view()->get_selection(&start, &end);
          return std::pair{start, end};
        });
  };

  // When
  const auto selected = caret();
  window.key(keys::left_arrow);
  const auto left = caret();
  window.key(keys::right_arrow);
  const auto right = caret();
  (void)window.with<widgets::Spinner>("count", [](widgets::Spinner& spinner) {
    spinner.set_button_style(widgets::SpinnerButtonStyle::horizontal_arrows);
    spinner.text_view()->key_down("");
    return true;
  });
  window.key(keys::down_arrow);
  const std::int32_t after_down = value_of(window);
  (void)window.with<widgets::Spinner>("count", [](widgets::Spinner& spinner) {
    spinner.text_view()->select_all();
    return true;
  });
  window.key('3');
  window.key(keys::tab);
  const bool other_focused =
      window.with<widgets::Spinner>("other", [](widgets::Spinner& spinner) {
        return spinner.text_view()->is_focus();
      });

  // Then
  EXPECT_EQ(selected, (std::pair{0, 1}));
  EXPECT_EQ(left, (std::pair{0, 0}));
  EXPECT_EQ(right, (std::pair{1, 1}));
  EXPECT_EQ(after_down, 0);
  EXPECT_TRUE(other_focused);
  EXPECT_EQ(value_of(window), 3);
}

constexpr std::uint32_t msg_ended = four_char_code("ENDD");

// A spinner of the kind \a Base, sending msg_ended, that removes itself from
// its parent in value_changed() and is destroyed there.
template <typename Base>
class EndsWhenItsValueChanges : public Base {
 public:
  EndsWhenItsValueChanges(gfx::Rect frame, std::string_view name)
      : Base(frame, name, "Count:", std::make_unique<Message>(msg_ended)) {}

  void value_changed() override { (void)this->remove_self(); }
};

// A window with a spinner "ending" of the kind \a Base (0 to 5 at 0) at
// (10, 10), which ends itself when its value changes and sends its message
// to \a target, and the spinner "other" at (10, 50); "ending" focused.
template <typename Base>
std::function<void(Window&)> ending_spinner(const Messenger& target) {
  return [target](Window& window) {
    auto ending = std::make_unique<EndsWhenItsValueChanges<Base>>(
        gfx::Rect{10, 10, 210, 34}, "ending");
    ending->set_range(0, 5);
    ending->set_target(target);
    auto* focused = window.add_child(std::move(ending));
    (void)window.add_child(std::make_unique<widgets::Spinner>(
        gfx::Rect{10, 50, 210, 74}, "other", "Other:", nullptr));
    focused->make_focus(true);
  };
}

// What became of an ending spinner.
struct Ending {
  // it is gone, and the window goes on: the other spinner takes the focus
  bool ended;
  // the values of the messages it sent
  std::vector<std::int32_t> sent;
};

// \a change made in a window with an ending spinner of the kind \a Base, and
// what became of the spinner. Each window has an inbox of its own: the
// inbox stops with the window's application.
template <typename Base, typename Change>
Ending ending_after(Change change) {
  const Inbox inbox;
  ControlWindow window("Spinners", {100, 100, 400, 200},
                       ending_spinner<Base>(inbox.messenger()));
  change(window);
  const bool gone = !window.window().find("ending").exists();
  const bool goes_on =
      window.with<widgets::Spinner>("other", [](widgets::Spinner& other) {
        other.make_focus(true);
        return other.text_view()->is_focus();
      });
  std::vector<std::int32_t> sent;
  for (const Message& message : inbox.messages()) {
    if (message.what == msg_ended) {
      sent.push_back(message.get_int32("be:value", -1));
    }
  }
  return {.ended = gone && goes_on, .sent = std::move(sent)};
}

TEST(AbstractSpinnerTest, ASpinnerMayEndItselfWhenItsValueChanges) {
  // What is tested: A spinner whose value_changed() removes it from its
  //   parent and lets it expire, in a running window, once for each way to
  //   change its value: a press on its increment button; the Up key in its
  //   field; "3" typed and Enter; "3" typed and the focus moved to another
  //   spinner; set_range(2, 5), which moves the value; and a decimal
  //   spinner's increment button. The spinner sends its message to an
  //   inbox.
  // Success criteria: Each time the spinner is gone afterwards and the
  //   window goes on: the other spinner takes the focus. Each of the
  //   user's five changes sent the message once, with the new value;
  //   set_range() sent none.
  // Why it matters: The hook was called in the middle of the change, and
  //   the spinner, its button and its field went on with themselves after
  //   it (a heap use after free for a hook that rebuilds the window's
  //   views).
  //
  // Given
  const gfx::Point on_increment{10 + 188, 10 + 12};
  const auto press = [on_increment](ControlWindow& window) {
    mouse(window, msg_mouse_down, on_increment, 1);
    mouse(window, msg_mouse_up, on_increment, 0);
  };
  const auto type_three = [](ControlWindow& window) {
    (void)window.with<widgets::Spinner>("ending",
                                        [](widgets::Spinner& spinner) {
                                          spinner.text_view()->select_all();
                                          return true;
                                        });
    window.key('3');
  };

  // When
  const Ending pressed = ending_after<widgets::Spinner>(press);
  const Ending stepped = ending_after<widgets::Spinner>(
      [](ControlWindow& window) { window.key(keys::up_arrow); });
  const Ending entered =
      ending_after<widgets::Spinner>([&type_three](ControlWindow& window) {
        type_three(window);
        window.key(keys::enter);
      });
  const Ending left =
      ending_after<widgets::Spinner>([&type_three](ControlWindow& window) {
        type_three(window);
        (void)window.with<widgets::Spinner>("other",
                                            [](widgets::Spinner& other) {
                                              other.make_focus(true);
                                              return true;
                                            });
      });
  const Ending ranged =
      ending_after<widgets::Spinner>([](ControlWindow& window) {
        (void)window.with<widgets::Spinner>("ending",
                                            [](widgets::Spinner& spinner) {
                                              spinner.set_range(2, 5);
                                              return true;
                                            });
      });
  const Ending decimal = ending_after<widgets::DecimalSpinner>(press);

  // Then
  using Sent = std::vector<std::int32_t>;
  EXPECT_TRUE(pressed.ended);
  EXPECT_EQ(pressed.sent, Sent{1});
  EXPECT_TRUE(stepped.ended);
  EXPECT_EQ(stepped.sent, Sent{1});
  EXPECT_TRUE(entered.ended);
  EXPECT_EQ(entered.sent, Sent{3});
  EXPECT_TRUE(left.ended);
  EXPECT_EQ(left.sent, Sent{3});
  EXPECT_TRUE(ranged.ended);
  EXPECT_EQ(ranged.sent, Sent{});
  EXPECT_TRUE(decimal.ended);
  // a decimal spinner's value is not the control's int32 value: 0
  EXPECT_EQ(decimal.sent, Sent{0});
}

TEST(AbstractSpinnerTest, ItsLabelAndFieldCanBeTwoLayoutItems) {
  // What is tested: A layouted spinner "Count:" split into its label item
  //   (column 0) and text view item (column 1) of a grid, under a wider
  //   label of a second split spinner; laid out twice; a second item asked
  //   for; a spinner without a label split the same way.
  // Success criteria: The spinner spans both items: its divider is where
  //   column 1 begins, its field lies 2 (the look's margin) after it. The
  //   label item is as wide as the wider label plus the label spacing; the
  //   second request gives no item. Without a label the label item is
  //   empty.
  // Why it matters: Haiku's forms align the fields of several spinners in
  //   a grid (BLayoutBuilder::Grid::AddTextControl()'s pattern).
  //
  // Given
  register_looks();
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 300, 200}, "form");
  ASSERT_TRUE(window.set_control_look("spinner recording").has_value());
  auto count = std::make_unique<widgets::Spinner>("count", "Count:", nullptr);
  std::unique_ptr<layout::LayoutItem> first_label =
      count->create_label_layout_item();
  std::unique_ptr<layout::LayoutItem> first_field =
      count->create_text_view_layout_item();
  (void)first_label->take_view(std::move(count));
  auto width =
      std::make_unique<widgets::Spinner>("width", "Wide label:", nullptr);
  std::unique_ptr<layout::LayoutItem> second_label =
      width->create_label_layout_item();
  std::unique_ptr<layout::LayoutItem> second_field =
      width->create_text_view_layout_item();
  (void)second_label->take_view(std::move(width));
  auto bare = std::make_unique<widgets::Spinner>("bare", "", nullptr);
  std::unique_ptr<layout::LayoutItem> third_label =
      bare->create_label_layout_item();
  std::unique_ptr<layout::LayoutItem> third_field =
      bare->create_text_view_layout_item();
  (void)third_label->take_view(std::move(bare));

  // When
  layout::builder::Grid<>(&window, 0, 5)
      .add(std::move(first_label), 0, 0)
      .add(std::move(first_field), 1, 0)
      .add(std::move(second_label), 0, 1)
      .add(std::move(second_field), 1, 1)
      .add(std::move(third_label), 0, 2)
      .add(std::move(third_field), 1, 2);
  auto* first = dynamic_cast<widgets::Spinner*>(window.find_view("count"));
  ASSERT_NE(first, nullptr);
  window.layout(false);
  auto* grid =
      dynamic_cast<layout::GridLayout*>(window.root_view()->get_layout());
  ASSERT_NE(grid, nullptr);
  const float column1 = grid->item_at(1, 0)->frame().x0;
  const float divider = first->divider();
  const gfx::Rect field = first->text_view()->frame();
  const gfx::Rect frame = first->frame();
  window.invalidate_layout(true);
  window.layout(false);
  const float again_divider = first->divider();
  const std::unique_ptr<layout::LayoutItem> again =
      first->create_label_layout_item();
  const std::unique_ptr<layout::LayoutItem> again_text =
      first->create_text_view_layout_item();
  const gfx::Size bare_size = grid->item_at(0, 2)->min_size();
  const bool label_visible = grid->item_at(0, 0)->is_visible();
  grid->item_at(0, 0)->set_visible(false);
  const bool still_visible = grid->item_at(0, 0)->is_visible();
  const layout::Alignment alignment = grid->item_at(1, 0)->alignment();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(frame.x0, 0);
  EXPECT_EQ(divider, column1);
  EXPECT_EQ(again_divider, column1);
  EXPECT_EQ(column1, (7 * 11) + 5 + 1);
  EXPECT_EQ(field.x0, divider + 2);
  EXPECT_EQ(again, nullptr);
  EXPECT_EQ(again_text, nullptr);
  EXPECT_EQ(bare_size, (gfx::Size{0, 0}));
  EXPECT_TRUE(label_visible);
  EXPECT_TRUE(still_visible);
  EXPECT_EQ(alignment.vertical, layout::VerticalAlignment::use_full_height);
}

TEST(AbstractSpinnerTest, ItsLayoutItemsOutliveIt) {
  // What is tested: The label and text view items of a spinner kept after
  //   the spinner is destroyed: their sizes, visibility and a new frame;
  //   then a spinner removed from a grid with its items; a spinner with
  //   only a label item, given a frame.
  // Success criteria: Without the spinner the items have no size, are not
  //   visible and take a frame without reaching it. Removing the spinner
  //   from the grid deletes its items, after which it hands out new ones.
  //   A label item alone does not move its spinner: the frame needs both.
  // Why it matters: Layouts and spinners are destroyed in either order;
  //   an item must not reach a spinner that is gone.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  auto spinner = std::make_unique<widgets::Spinner>("count", "Count:", nullptr);
  std::unique_ptr<layout::LayoutItem> label =
      spinner->create_label_layout_item();
  std::unique_ptr<layout::LayoutItem> field =
      spinner->create_text_view_layout_item();
  const gfx::Size label_size = label->min_size();
  Window window({0, 0, 300, 200}, "form");
  auto other = std::make_unique<widgets::Spinner>("other", "Other:", nullptr);
  std::unique_ptr<layout::LayoutItem> other_label =
      other->create_label_layout_item();
  std::unique_ptr<layout::LayoutItem> other_field =
      other->create_text_view_layout_item();
  (void)other_label->take_view(std::move(other));
  layout::builder::Grid<>(&window, 0, 5)
      .add(std::move(other_label), 0, 0)
      .add(std::move(other_field), 1, 0);
  window.layout(false);
  auto* kept = dynamic_cast<widgets::Spinner*>(window.find_view("other"));
  ASSERT_NE(kept, nullptr);

  // When
  spinner.reset();
  label->invalidate_layout();
  field->invalidate_layout();
  const gfx::Size gone_label = label->min_size();
  const gfx::Size gone_field = field->preferred_size();
  const bool label_visible = label->is_visible();
  const bool field_visible = field->is_visible();
  label->set_frame({0, 0, 10, 10});
  field->set_frame({10, 0, 50, 10});
  field->set_visible(true);
  const bool field_still_hidden = !field->is_visible();
  auto alone = std::make_unique<widgets::Spinner>("alone", "Alone:", nullptr);
  alone->move_to({5, 5});
  const std::unique_ptr<layout::LayoutItem> alone_label =
      alone->create_label_layout_item();
  alone_label->set_frame({20, 20, 60, 40});
  const gfx::Rect alone_frame = alone->frame();
  auto* grid =
      dynamic_cast<layout::GridLayout*>(window.root_view()->get_layout());
  const std::unique_ptr<View> removed = grid->remove_view(kept);
  const bool new_items = kept->create_label_layout_item() != nullptr &&
                         kept->create_text_view_layout_item() != nullptr;
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_GT(label_size.w, 0);
  EXPECT_EQ(gone_label, (gfx::Size{0, 0}));
  EXPECT_EQ(gone_field, (gfx::Size{0, 0}));
  EXPECT_FALSE(label_visible);
  EXPECT_FALSE(field_visible);
  EXPECT_EQ(label->frame(), (gfx::Rect{0, 0, 10, 10}));
  EXPECT_TRUE(field_still_hidden);
  EXPECT_EQ(alone_frame.x0, 5);
  EXPECT_EQ(alone_frame.y0, 5);
  EXPECT_EQ(removed.get(), kept);
  EXPECT_TRUE(new_items);
}

TEST(AbstractSpinnerTest, AWholeLayoutedSpinnerPlacesItsDividerAfterItsLabel) {
  // What is tested: Layouted spinners added whole to a group layout:
  //   "Count:" and one without a label; laid out; "Count:" with items made
  //   but not placed, laid out again; set_divider(80) on it.
  // Success criteria: The divider is the label's width plus the look's
  //   spacing (42 + 5), 0 without a label; items without frames change
  //   nothing. set_divider() on a layouted spinner only lays it out anew,
  //   which puts the divider back after the label.
  // Why it matters: A spinner placed as one view must still keep its
  //   label clear of its field.
  //
  // Given
  register_looks();
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 300, 200}, "form");
  ASSERT_TRUE(window.set_control_look("spinner recording").has_value());
  layout::builder::Group<>(&window, layout::Orientation::vertical)
      .add(std::make_unique<widgets::Spinner>("count", "Count:", nullptr))
      .add(std::make_unique<widgets::Spinner>("bare", "", nullptr));
  auto* labeled = dynamic_cast<widgets::Spinner*>(window.find_view("count"));
  auto* unlabeled = dynamic_cast<widgets::Spinner*>(window.find_view("bare"));
  ASSERT_NE(labeled, nullptr);
  ASSERT_NE(unlabeled, nullptr);

  // When
  window.layout(false);
  const float divider = labeled->divider();
  const float bare_divider = unlabeled->divider();
  const std::unique_ptr<layout::LayoutItem> label =
      labeled->create_label_layout_item();
  const std::unique_ptr<layout::LayoutItem> field =
      labeled->create_text_view_layout_item();
  window.invalidate_layout(true);
  window.layout(false);
  const float unplaced = labeled->divider();
  labeled->set_divider(80);
  const float set = labeled->divider();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(divider, 42 + 5);
  EXPECT_EQ(bare_divider, 0);
  EXPECT_EQ(unplaced, 42 + 5);
  EXPECT_EQ(set, 42 + 5);
}

TEST(AbstractSpinnerTest, SizeDividerLabelAndStateFollowTheirSetters) {
  // What is tested: A spinner "Count:" 200 × 24 in a window: its maximum
  //   size and alignment; resize_to_preferred(); set_divider() 60.4, 60
  //   again; set_label("Longer label:"); resize_to(250, 24); disabled and
  //   enabled again; its field's color changed and msg_colors_updated;
  //   the alignment right and center, recorded. A spinner without a label
  //   resized to its preferred size.
  // Success criteria: The maximum is unlimited wide and the minimum high,
  //   aligned left in the middle. resize_to_preferred() puts the divider
  //   after the label (42 + 5), at 0 without one. The divider rounds to 60
  //   and moves the field (2 after it). With the longer label the minimum
  //   is that of the spinner without a label plus 91 + 5. Resized, the buttons
  //   follow the right edge. Disabled, the field is not navigable; enabled, it
  //   is again. The colors message gives the field the document background
  //   again. The label is drawn ending 3 before the divider (right) and
  //   centered on it.
  // Why it matters: Haiku's BAbstractSpinner setters; applications place
  //   and restyle spinners at run time.
  //
  // Given
  register_looks();
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 400, 200}, "spinners");
  ASSERT_TRUE(window.set_control_look("spinner recording").has_value());
  auto* spinner = dynamic_cast<widgets::Spinner*>(
      window.add_child(std::make_unique<widgets::Spinner>(
          gfx::Rect{10, 10, 210, 34}, "count", "Count:", nullptr)));
  auto* bare = dynamic_cast<widgets::Spinner*>(
      window.add_child(std::make_unique<widgets::Spinner>(
          gfx::Rect{10, 50, 210, 74}, "bare", "", nullptr)));

  // When
  const gfx::Size max = spinner->max_size();
  const gfx::Size min = spinner->min_size();
  const layout::Alignment alignment = spinner->layout_alignment();
  spinner->resize_to_preferred();
  const float preferred_divider = spinner->divider();
  bare->resize_to_preferred();
  const float bare_divider = bare->divider();
  spinner->resize_to(200, 24);
  spinner->set_divider(60.4F);
  spinner->set_divider(60);
  const float divider = spinner->divider();
  const float field_x = spinner->text_view()->frame().x0;
  const float bare_width = bare->min_size().w;
  spinner->set_label("Longer label:");
  const float longer = spinner->min_size().w;
  spinner->resize_to(250, 24);
  const gfx::Rect increment = spinner->find_view("increment")->frame();
  spinner->set_enabled(false);
  const bool navigable_off =
      spinner->text_view()->flags().has(ViewFlag::navigable);
  spinner->set_enabled(true);
  const bool navigable_on =
      spinner->text_view()->flags().has(ViewFlag::navigable);
  spinner->text_view()->set_view_color(gfx::Color{1, 0, 0, 1});
  Message colors(msg_colors_updated);
  spinner->message_received(&colors);
  const std::optional<gfx::Color> field_color =
      spinner->text_view()->view_color();
  std::vector<gfx::Point> labels;
  for (const layout::HorizontalAlignment align :
       {layout::HorizontalAlignment::right,
        layout::HorizontalAlignment::center}) {
    spinner->set_alignment(align);
    seen() = {};
    (void)record(*spinner);
    labels.push_back(seen().labels.at(0));
  }
  const layout::HorizontalAlignment last = spinner->alignment();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(max.w, layout::size_unlimited);
  EXPECT_EQ(max.h, min.h);
  EXPECT_EQ(alignment.horizontal, layout::HorizontalAlignment::left);
  EXPECT_EQ(alignment.vertical, layout::VerticalAlignment::middle);
  EXPECT_EQ(preferred_divider, 42 + 5);
  EXPECT_EQ(bare_divider, 0);
  EXPECT_EQ(divider, 60);
  EXPECT_EQ(field_x, 62);
  EXPECT_EQ(longer, bare_width + (7 * 13) + 5);
  EXPECT_EQ(increment.x1, 248);
  EXPECT_FALSE(navigable_off);
  EXPECT_TRUE(navigable_on);
  EXPECT_EQ(field_color,
            look::Palette::current().get(look::ColorRole::document_background));
  ASSERT_EQ(labels.size(), 2U);
  EXPECT_EQ(labels[0].x, 60 - (7 * 13) - 3);
  EXPECT_EQ(labels[1].x, 60 - std::round(7 * 13 / 2.0F));
  EXPECT_EQ(last, layout::HorizontalAlignment::center);
}

// \a command for \a property of the view \a view.
Message script(std::uint32_t command, std::string_view property,
               std::string_view view) {
  Message message(command);
  (void)message.add_specifier(property);
  (void)message.add_specifier("View", view);
  return message;
}

// A window with the spinner "count" (0 to 10 at 3) and the decimal spinner
// "zoom" (0 to 100).
void scripted_spinners(Window& window) {
  auto count = std::make_unique<widgets::Spinner>(gfx::Rect{10, 10, 210, 34},
                                                  "count", "Count:", nullptr);
  count->set_range(0, 10);
  count->set_value(3);
  (void)window.add_child(std::move(count));
  (void)window.add_child(std::make_unique<widgets::DecimalSpinner>(
      gfx::Rect{10, 40, 210, 64}, "zoom", "Zoom:", nullptr));
}

TEST(AbstractSpinnerTest, ScriptingCoversEveryProperty) {
  // What is tested: Scripting the window's spinners: "Align" set to 2
  //   (right) and read; "ButtonStyle" and "Divider" set without data;
  //   "Divider" set to 70 and read; the spinner's "MinValue" set to 4,
  //   read, set to a string; its suites; the decimal spinner's "MaxValue",
  //   "MinValue" and "Step" set and read, "Value" set to a string,
  //   "Precision" set to -1.
  // Success criteria: Align reads 2, Divider 70. ButtonStyle and Divider
  //   without data fall through to Control, which reports an error.
  //   MinValue 4 clips the value to 4; a string is bad_type. The suites
  //   name the integer spinner first. The decimal limits and step read back
  //   as set; a string value and a negative precision are bad_type.
  // Why it matters: Haiku lists these properties; remote control and
  //   tests read and set spinners through them.
  //
  // Given
  const ControlWindow window("Spinners", {100, 100, 400, 200},
                             scripted_spinners);
  const Messenger target = window.messenger();
  const auto ask = [&target](const Message& message) {
    Message reply;
    EXPECT_TRUE(target.send_message(message, &reply, 5s).has_value());
    return reply;
  };
  const auto set = [&ask](std::string_view property, std::string_view view,
                          auto add) {
    Message message = script(msg_set_property, property, view);
    add(message);
    return ask(message);
  };
  const auto none = [](Message& /*message*/) {};

  // When
  (void)set("Align", "count", [](Message& m) { (void)m.add_int32("data", 2); });
  const Message align = ask(script(msg_get_property, "Align", "count"));
  const Message style_without = set("ButtonStyle", "count", none);
  const Message divider_without = set("Divider", "count", none);
  const Message align_without = set("Align", "count", none);
  (void)set("Divider", "count",
            [](Message& m) { (void)m.add_float("data", 70); });
  const Message divider = ask(script(msg_get_property, "Divider", "count"));
  (void)set("MinValue", "count",
            [](Message& m) { (void)m.add_int32("data", 4); });
  const Message min = ask(script(msg_get_property, "MinValue", "count"));
  const Message value = ask(script(msg_get_property, "Value", "count"));
  const Message bad_min = set("MinValue", "count", [](Message& m) {
    (void)m.add_string("data", "four");
  });
  const Message suites = ask(script(msg_get_property, "Suites", "count"));
  (void)set("MaxValue", "zoom",
            [](Message& m) { (void)m.add_double("data", 50); });
  (void)set("MinValue", "zoom",
            [](Message& m) { (void)m.add_double("data", 1.5); });
  (void)set("Step", "zoom",
            [](Message& m) { (void)m.add_double("data", 0.5); });
  const Message zoom_max = ask(script(msg_get_property, "MaxValue", "zoom"));
  const Message zoom_min = ask(script(msg_get_property, "MinValue", "zoom"));
  const Message zoom_step = ask(script(msg_get_property, "Step", "zoom"));
  const Message zoom_value = ask(script(msg_get_property, "Value", "zoom"));
  const Message bad_value =
      set("Value", "zoom", [](Message& m) { (void)m.add_string("data", "x"); });
  const Message bad_precision = set(
      "Precision", "zoom", [](Message& m) { (void)m.add_int32("data", -1); });

  // Then
  EXPECT_EQ(align.get_int32("result", -1), 2);
  EXPECT_FALSE(scripting_result(style_without).has_value());
  EXPECT_FALSE(scripting_result(divider_without).has_value());
  EXPECT_FALSE(scripting_result(align_without).has_value());
  EXPECT_EQ(divider.get_float("result", -1), 70);
  EXPECT_EQ(min.get_int32("result", -1), 4);
  EXPECT_EQ(value.get_int32("result", -1), 4);
  EXPECT_EQ(scripting_result(bad_min).error().code, ErrorCode::bad_type);
  EXPECT_EQ(suites.get_string("suites", ""),
            "suite/vnd.Haiku-intenger-spinner");
  EXPECT_DOUBLE_EQ(zoom_max.get_double("result", -1), 50);
  EXPECT_DOUBLE_EQ(zoom_min.get_double("result", -1), 1.5);
  EXPECT_DOUBLE_EQ(zoom_step.get_double("result", -1), 0.5);
  EXPECT_DOUBLE_EQ(zoom_value.get_double("result", -1), 1.5);
  EXPECT_EQ(scripting_result(bad_value).error().code, ErrorCode::bad_type);
  EXPECT_EQ(scripting_result(bad_precision).error().code, ErrorCode::bad_type);
}

TEST(AbstractSpinnerTest, AScriptedAlignmentOutsideTheEnumerationIsRefused) {
  // What is tested: Scripting the window's spinner: "Align" set to 1
  //   (right), then to 99 and to -1, and read.
  // Success criteria: 99 and -1 are no alignment: out_of_range, and Align
  //   still reads 1.
  // Why it matters: Scripting data comes from outside. Any int32 was
  //   stored as the alignment, while "ButtonStyle" beside it checked its
  //   number.
  //
  // Given
  const ControlWindow window("Spinners", {100, 100, 400, 200},
                             scripted_spinners);
  const Messenger target = window.messenger();
  const auto ask = [&target](const Message& message) {
    Message reply;
    EXPECT_TRUE(target.send_message(message, &reply, 5s).has_value());
    return reply;
  };
  const auto set = [&ask](std::int32_t alignment) {
    Message message = script(msg_set_property, "Align", "count");
    (void)message.add_int32("data", alignment);
    return ask(message);
  };

  // When
  const Message right = set(1);
  const Message beyond = set(99);
  const Message negative = set(-1);
  const Message align = ask(script(msg_get_property, "Align", "count"));

  // Then
  EXPECT_TRUE(scripting_result(right).has_value());
  EXPECT_EQ(scripting_result(beyond).error().code, ErrorCode::out_of_range);
  EXPECT_EQ(scripting_result(negative).error().code, ErrorCode::out_of_range);
  EXPECT_EQ(align.get_int32("result", -1), 1);
}

TEST(AbstractSpinnerTest, ScriptedNumbersOutsideTheirDomainChangeNothing) {
  // What is tested: Scripting the window's spinners: "Divider" set to 70,
  //   then to NaN; the decimal spinner's "Value" set to 2.5, then "Value",
  //   "Step", "MinValue" and "MaxValue" set to NaN; its "Precision" set to
  //   400 and the text "7.25" taken as its value.
  // Success criteria: NaN keeps what was there: the divider 70, the value
  //   2.5, the step 1, the limits 0 and 100. With 400 digits after the
  //   separator the typed number is taken as it is: 7.25.
  // Why it matters: Scripting data comes from outside. NaN passed the
  //   comparisons of the range and became the divider, the value or a
  //   limit; rounding to more digits than a double has overflowed to
  //   infinity and made the value NaN (ADR-138: NaN keeps the old value).
  //
  // Given
  ControlWindow window("Spinners", {100, 100, 400, 200}, scripted_spinners);
  const Messenger target = window.messenger();
  const auto ask = [&target](const Message& message) {
    Message reply;
    EXPECT_TRUE(target.send_message(message, &reply, 5s).has_value());
    return reply;
  };
  const auto set = [&ask](std::string_view property, std::string_view view,
                          auto add) {
    Message message = script(msg_set_property, property, view);
    add(message);
    return ask(message);
  };
  const auto get = [&ask](std::string_view property, std::string_view view) {
    return ask(script(msg_get_property, property, view));
  };
  const auto nan_float = [](Message& m) {
    (void)m.add_float("data", std::numeric_limits<float>::quiet_NaN());
  };
  const auto nan_double = [](Message& m) {
    (void)m.add_double("data", std::numeric_limits<double>::quiet_NaN());
  };

  // When
  (void)set("Divider", "count",
            [](Message& m) { (void)m.add_float("data", 70); });
  (void)set("Divider", "count", nan_float);
  const Message divider = get("Divider", "count");
  (void)set("Value", "zoom",
            [](Message& m) { (void)m.add_double("data", 2.5); });
  (void)set("Value", "zoom", nan_double);
  (void)set("Step", "zoom", nan_double);
  (void)set("MinValue", "zoom", nan_double);
  (void)set("MaxValue", "zoom", nan_double);
  const Message zoom_value = get("Value", "zoom");
  const Message zoom_step = get("Step", "zoom");
  const Message zoom_min = get("MinValue", "zoom");
  const Message zoom_max = get("MaxValue", "zoom");
  (void)set("Precision", "zoom",
            [](Message& m) { (void)m.add_int32("data", 400); });
  const double typed = window.with<widgets::DecimalSpinner>(
      "zoom", [](widgets::DecimalSpinner& zoom) {
        zoom.text_view()->set_text(locale::NumberFormat().format(7.25, 2));
        zoom.set_value_from_text();
        return zoom.value();
      });

  // Then
  EXPECT_EQ(divider.get_float("result", -1), 70);
  EXPECT_DOUBLE_EQ(zoom_value.get_double("result", -1), 2.5);
  EXPECT_DOUBLE_EQ(zoom_step.get_double("result", -1), 1);
  EXPECT_DOUBLE_EQ(zoom_min.get_double("result", -1), 0);
  EXPECT_DOUBLE_EQ(zoom_max.get_double("result", -1), 100);
  EXPECT_DOUBLE_EQ(typed, 7.25);
}

TEST(AbstractSpinnerTest, SuitesNeedAMessage) {
  // What is tested: get_supported_suites(nullptr) of a spinner and a
  //   decimal spinner; the decimal spinner's suites.
  // Success criteria: Without a message invalid_argument; the decimal
  //   spinner's suites name it, the spinner and the control.
  // Why it matters: Scripting asks for the suites; a missing message is a
  //   caller's error, not a crash.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::Spinner spinner({0, 0, 200, 24}, "count", "Count:", nullptr);
  widgets::DecimalSpinner decimal({0, 0, 200, 24}, "zoom", "Zoom:", nullptr);

  // When
  const auto spinner_none = spinner.get_supported_suites(nullptr);
  const auto decimal_none = decimal.get_supported_suites(nullptr);
  const auto base_none = static_cast<widgets::AbstractSpinner&>(spinner)
                             .AbstractSpinner::get_supported_suites(nullptr);
  Message suites;
  const auto decimal_suites = decimal.get_supported_suites(&suites);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(spinner_none.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(decimal_none.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(base_none.error().code, ErrorCode::invalid_argument);
  EXPECT_TRUE(decimal_suites.has_value());
  EXPECT_EQ(suites.get_string("suites", ""), "suite/vnd.Haiku-decimal-spinner");
}

TEST(AbstractSpinnerTest, AssistiveTechnologySeesOneNode) {
  // What is tested: The accessibility tree of a window with a spinner (0
  //   to 5, at 0); the actions focus, decrement at the minimum and expand;
  //   get_accessible_info(nullptr).
  // Success criteria: The spinner is one spin_button node without
  //   children: its field and buttons are not exposed. Focus focuses its
  //   field; decrement at the minimum is out_of_range; expand is left to
  //   View (an error).
  // Why it matters: Screen readers announce one spin button, as AccessKit
  //   models it, not a text field and two buttons.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 300, 100}, "spin");
  auto* spinner = dynamic_cast<widgets::Spinner*>(
      window.add_child(std::make_unique<widgets::Spinner>(
          gfx::Rect{10, 10, 210, 34}, "count", "Count:", nullptr)));
  spinner->set_range(0, 5);

  // When
  const accessibility::AccessibleTree tree = window.get_accessible_tree();
  const auto focus = spinner->perform_accessible_action(
      accessibility::AccessibleAction::focus, Message());
  const bool focused = spinner->text_view()->is_focus();
  const auto down = spinner->perform_accessible_action(
      accessibility::AccessibleAction::decrement, Message());
  const auto expand = spinner->perform_accessible_action(
      accessibility::AccessibleAction::expand, Message());
  spinner->get_accessible_info(nullptr);
  text::TextSystem::set_default(nullptr);

  // Then
  std::vector<accessibility::AccessibleRole> roles;
  for (const accessibility::AccessibleNode& node : tree.nodes) {
    roles.push_back(node.info.role);
    if (node.info.role == accessibility::AccessibleRole::spin_button) {
      EXPECT_TRUE(node.children.empty());
    }
  }
  EXPECT_EQ(std::count(roles.begin(), roles.end(),
                       accessibility::AccessibleRole::spin_button),
            1);
  EXPECT_EQ(std::count(roles.begin(), roles.end(),
                       accessibility::AccessibleRole::button),
            0);
  EXPECT_TRUE(focus.has_value());
  EXPECT_TRUE(focused);
  EXPECT_EQ(down.error().code, ErrorCode::out_of_range);
  EXPECT_FALSE(expand.has_value());
}

TEST(DecimalSpinnerTest, RangeStepEnablingAndAccessibleInfo) {
  // What is tested: A layouted decimal spinner (0 to 100 at 0): range();
  //   decrement() at 0 and after set_value(3) (an
  //   int); precision 2 set again; disabled twice and enabled at 100; its
  //   accessible info at 2.5 with step 0.5; get_accessible_info(nullptr).
  // Success criteria: range() gives 0 and 100; decrement stays at 0, from 3
  //   goes to 2. Disabled both buttons are off; enabled at 100 the increment
  //   button stays off and the decrement button is on. The info has the
  //   number 2.5, the limits and the step.
  // Why it matters: Haiku's BDecimalSpinner keeps its buttons in step with
  //   its range; assistive technology reads its numbers.
  //
  // Given
  const ScopedEnvironment numbers("LC_ALL", "C");
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::DecimalSpinner spinner("zoom", "Zoom:", nullptr);

  // When
  const widgets::Range<double> range = spinner.range();
  spinner.decrement();
  const double at_zero = spinner.value();
  spinner.set_value(3);
  spinner.decrement();
  const double two = spinner.value();
  spinner.set_precision(2);
  spinner.set_enabled(false);
  spinner.set_enabled(false);
  const bool up_disabled = spinner.is_increment_enabled();
  const bool down_disabled = spinner.is_decrement_enabled();
  spinner.set_value(100.0);
  spinner.set_enabled(true);
  const bool up_at_max = spinner.is_increment_enabled();
  const bool down_at_max = spinner.is_decrement_enabled();
  spinner.set_step(0.5);
  spinner.set_value(2.5);
  accessibility::AccessibleInfo info;
  spinner.get_accessible_info(&info);
  spinner.get_accessible_info(nullptr);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_DOUBLE_EQ(range.min, 0);
  EXPECT_DOUBLE_EQ(range.max, 100);
  EXPECT_DOUBLE_EQ(spinner.min_value(), 0);
  EXPECT_DOUBLE_EQ(spinner.max_value(), 100);
  EXPECT_DOUBLE_EQ(at_zero, 0);
  EXPECT_DOUBLE_EQ(two, 2);
  EXPECT_FALSE(up_disabled);
  EXPECT_FALSE(down_disabled);
  EXPECT_FALSE(up_at_max);
  EXPECT_TRUE(down_at_max);
  EXPECT_EQ(info.role, accessibility::AccessibleRole::spin_button);
  EXPECT_EQ(info.numeric_value, 2.5);
  EXPECT_EQ(info.minimum, 0);
  EXPECT_EQ(info.maximum, 100);
  EXPECT_EQ(info.step, 0.5);
  EXPECT_EQ(info.value, "2.50");
}

TEST(SpinnerTest, RangeAndEnablingKeepTheButtonsInStep) {
  // What is tested: A layouted spinner (-3 to 3 at 0): range(); disabled
  //   twice; enabled at 3; enabled again.
  // Success criteria: range() gives -3 and 3. Disabled, both buttons are
  //   off; enabled at 3 only the decrement button is on.
  // Why it matters: Haiku's BSpinner::SetEnabled() keeps the buttons in
  //   step with the value.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::Spinner spinner("count", "Count:", nullptr);
  spinner.set_range(-3, 3);

  // When
  const widgets::Range<std::int32_t> range = spinner.range();
  spinner.set_enabled(false);
  spinner.set_enabled(false);
  const bool up_off = spinner.is_increment_enabled();
  const bool down_off = spinner.is_decrement_enabled();
  spinner.set_value(3);
  spinner.set_enabled(true);
  spinner.set_enabled(true);
  const bool up_at_max = spinner.is_increment_enabled();
  const bool down_at_max = spinner.is_decrement_enabled();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(range, (widgets::Range<std::int32_t>{.min = -3, .max = 3}));
  EXPECT_FALSE(up_off);
  EXPECT_FALSE(down_off);
  EXPECT_FALSE(up_at_max);
  EXPECT_TRUE(down_at_max);
}

TEST(AbstractSpinnerTest, AFieldOutsideAWindowIsAPlainTextView) {
  // What is tested: The field of a spinner outside a window: "7" typed,
  //   focused and unfocused.
  // Success criteria: The digit is inserted as in any text view; the
  //   spinner's value is not taken from it (the field reaches its spinner
  //   only in a window).
  // Why it matters: Spinners are built before they are shown; their
  //   fields must work as text views until then.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::Spinner spinner({0, 0, 200, 24}, "count", "Count:", nullptr);
  spinner.set_range(0, 9);

  // When
  spinner.text_view()->select_all();
  spinner.text_view()->key_down("7");
  spinner.text_view()->make_focus(true);
  spinner.text_view()->make_focus(false);
  const std::string typed(spinner.text_view()->text());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(typed, "7");
  EXPECT_EQ(spinner.value(), 0);
}

}  // namespace

namespace {

// A spinner of its own: steps a count by 2, takes the text's length as the
// value; counts value_changed().
class EvenSpinner : public ngui::widgets::AbstractSpinner {
 public:
  EvenSpinner() : AbstractSpinner({0, 0, 200, 24}, "even", "Even:", nullptr) {}

  void increment() override { step(2); }
  void decrement() override { step(-2); }

  void set_value_from_text() override {
    set_value(static_cast<std::int32_t>(text_view()->text().size()));
    value_changed();
  }

  [[nodiscard]] int changes() const { return changes_; }

 private:
  void step(std::int32_t by) {
    set_value(value() + by);
    value_changed();
    changes_++;
  }

  int changes_ = 0;
};

TEST(AbstractSpinnerTest, ASpinnerOfItsOwnGetsTheBaseBehavior) {
  // What is tested: A subclass of AbstractSpinner stepping by 2: increment
  //   twice and decrement through assistive technology, SetValue "abc";
  //   disabled twice and enabled twice; get_property without specifiers
  //   given to it, to a Spinner and to a DecimalSpinner.
  // Success criteria: The steps reach the subclass (4, then 2), SetValue
  //   puts the text into the field and lets the subclass read it (3); the
  //   base's value_changed() hook does nothing. Setting the same state
  //   twice is the same as once. A scripting message without specifiers
  //   is left to Control: nothing changes.
  // Why it matters: AbstractSpinner is Haiku's base for spinners of other
  //   number types; its behavior must not depend on Spinner.
  //
  // Given
  ngui::test::FixedTextSystem text;
  ngui::text::TextSystem::set_default(&text);
  EvenSpinner spinner;
  ngui::widgets::Spinner count({0, 0, 200, 24}, "count", "Count:", nullptr);
  ngui::widgets::DecimalSpinner zoom({0, 0, 200, 24}, "zoom", "Zoom:", nullptr);
  using ngui::accessibility::AccessibleAction;

  // When
  (void)spinner.perform_accessible_action(AccessibleAction::increment,
                                          ngui::Message());
  (void)spinner.perform_accessible_action(AccessibleAction::increment,
                                          ngui::Message());
  const std::int32_t four = spinner.value();
  (void)spinner.perform_accessible_action(AccessibleAction::decrement,
                                          ngui::Message());
  const std::int32_t two = spinner.value();
  ngui::Message abc;
  (void)abc.add_string("value", "abc");
  (void)spinner.perform_accessible_action(AccessibleAction::set_value, abc);
  const std::int32_t three = spinner.value();
  spinner.set_enabled(false);
  spinner.set_enabled(false);
  const bool disabled =
      !spinner.is_enabled() && !spinner.text_view()->is_editable();
  spinner.set_enabled(true);
  spinner.set_enabled(true);
  for (ngui::Handler* handler :
       std::initializer_list<ngui::Handler*>{&spinner, &count, &zoom}) {
    ngui::Message get(ngui::msg_get_property);
    handler->message_received(&get);
  }
  ngui::text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(four, 4);
  EXPECT_EQ(two, 2);
  EXPECT_EQ(three, 3);
  EXPECT_EQ(spinner.changes(), 3);
  EXPECT_TRUE(disabled);
  EXPECT_TRUE(spinner.is_enabled());
  EXPECT_TRUE(spinner.text_view()->is_editable());
  EXPECT_EQ(count.value(), 0);
  EXPECT_DOUBLE_EQ(zoom.value(), 0);
}

}  // namespace
