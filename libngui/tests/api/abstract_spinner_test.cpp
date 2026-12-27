// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// AbstractSpinner and its parts, through Spinner and DecimalSpinner: what the
// look is asked to draw for the buttons, the field and the label; the
// buttons under the mouse; the field's keys; the label and field as two
// layout items; sizes, divider, label and state; scripting and assistive
// technology.

#include "api/abstract_spinner_looks.hpp"
#include "support/control_window.hpp"
#include "support/fixed_text_system.hpp"
#include "support/inbox.hpp"
#include "support/scoped_default.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/grid_layout.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/message_filter.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/abstract_spinner.hpp>
#include <libngui/widgets/decimal_spinner.hpp>
#include <libngui/widgets/spinner.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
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
using namespace ngui::test::abstract_spinner;

// \a color as a dump writes it: "color=(...)".
std::string color_text(const gfx::Color& color) {
  gfx::Canvas canvas({0, 0, 1, 1});
  canvas.fill_rect({0, 0, 1, 1}, gfx::Paint{.color = color});
  const std::string dump = gfx::dump_text(*canvas.finish());
  const std::size_t at = dump.find("color=");
  return dump.substr(at, dump.find(')', at) + 1 - at);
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
  const ScopedDefault<text::TextSystem> scoped_text(&text);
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

TEST(AbstractSpinnerTest, PlusAndMinusStayReadableInALowButton) {
  // What is tested: The + and - of spinners 24 and 20 high in each of the
  //   built-in looks.
  // Success criteria: The + has two bars that cross in the middle of both,
  //   the - has one; no bar is shorter than 5 pixels, and all lie inside
  //   their button.
  // Why it matters: The Be look's frame leaves 6 pixels of a button 14 wide;
  //   Haiku's fixed inset shortened the + to a dot there and the - to
  //   nothing, so that the buttons looked empty.
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  for (const char* look : {"be", "haiku", "flat"}) {
    for (const float height : {24.0F, 20.0F}) {
      SCOPED_TRACE(std::string(look) + " " + std::to_string(height));
      Window window({0, 0, 400, 200}, "spinners");
      ASSERT_TRUE(window.set_control_look(look).has_value());
      auto* spinner = window.add_child(std::make_unique<widgets::Spinner>(
          gfx::Rect{10, 10, 210, 10 + height}, "count", "", nullptr));

      // When
      const auto glyph = [spinner](const char* name) {
        View* button = spinner->find_view(name);
        // the bars of the glyph are the last ones, after the frame's lines
        return std::pair{bars(*record(*button)), button->bounds()};
      };
      const auto [plus, plus_bounds] = glyph("increment");
      const auto [minus, minus_bounds] = glyph("decrement");

      // Then
      ASSERT_GE(plus.size(), 2U);
      ASSERT_GE(minus.size(), 1U);
      const gfx::Rect across = plus[plus.size() - 2];
      const gfx::Rect upright = plus.back();
      EXPECT_GE(across.width(), 5);
      EXPECT_GE(upright.height(), 5);
      EXPECT_EQ(upright.x0 - across.x0, across.x1 - upright.x1);
      EXPECT_EQ(across.y0 - upright.y0, upright.y1 - across.y1);
      EXPECT_GE(minus.back().width(), 5);
      EXPECT_EQ(minus.back().height(), 1);
      for (const gfx::Rect& bar : {across, upright}) {
        EXPECT_TRUE(plus_bounds.contains(bar));
      }
      EXPECT_TRUE(minus_bounds.contains(minus.back()));
    }
  }
}

TEST(AbstractSpinnerTest, PlusAndMinusAreGrayWhileDisabled) {
  // What is tested: The glyphs of a spinner (0 to 5) at 3, at 5 and disabled,
  //   in the light palette.
  // Success criteria: At 3 both are drawn in the control text color; at 5 the
  //   + is not, the - still is; disabled, neither is.
  // Why it matters: A black + or - on a button that does nothing looks as if
  //   it could be clicked; the text and the arrows turn gray, too.
  //
  // Given
  register_looks();
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 400, 200}, "spinners");
  ASSERT_TRUE(window.set_control_look("spinner recording").has_value());
  auto* spinner = dynamic_cast<widgets::Spinner*>(
      window.add_child(std::make_unique<widgets::Spinner>(
          gfx::Rect{10, 10, 210, 34}, "count", "", nullptr)));
  spinner->set_range(0, 5);
  const look::Palette palette = look::Palette::light();
  const std::string text_color =
      color_text(palette.get(look::ColorRole::control_text));
  // whether the button named \a name draws its glyph in the text color
  const auto in_text_color = [&](const char* name) {
    return gfx::dump_text(*record(*spinner->find_view(name), palette))
        .contains(text_color);
  };

  // When / Then
  spinner->set_value(3);
  EXPECT_TRUE(in_text_color("increment"));
  EXPECT_TRUE(in_text_color("decrement"));
  spinner->set_value(5);
  EXPECT_FALSE(in_text_color("increment"));
  EXPECT_TRUE(in_text_color("decrement"));
  spinner->set_enabled(false);
  EXPECT_FALSE(in_text_color("increment"));
  EXPECT_FALSE(in_text_color("decrement"));
}

TEST(AbstractSpinnerTest, ArrowsAreGrayWhileDisabled) {
  // What is tested: The arrows of a spinner (0 to 5) at 5 and disabled: the
  //   state the look gets, and what the Haiku look draws for it.
  // Success criteria: At 5 the arrow up is disabled and the arrow down is
  //   not; disabled, both are. The Haiku look strokes the disabled arrow in
  //   the button's color darkened by darken1_tint.
  // Why it matters: The Be look ignores the tint and drew the arrows of a
  //   button that does nothing like those of any other; the state must not
  //   change the arrows of the looks that follow the tint.
  //
  // Given
  register_looks();
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 400, 200}, "spinners");
  ASSERT_TRUE(window.set_control_look("spinner recording").has_value());
  auto* spinner = dynamic_cast<widgets::Spinner*>(
      window.add_child(std::make_unique<widgets::Spinner>(
          gfx::Rect{10, 10, 210, 34}, "count", "", nullptr)));
  spinner->set_range(0, 5);
  spinner->set_value(5);
  spinner->set_button_style(widgets::SpinnerButtonStyle::vertical_arrows);
  const look::Palette palette = look::Palette::light();

  // When
  seen() = {};
  (void)record(*spinner, palette);
  const SpinSeen at_maximum = seen();
  spinner->set_enabled(false);
  seen() = {};
  (void)record(*spinner, palette);
  const SpinSeen disabled = seen();
  ASSERT_TRUE(window.set_control_look("haiku").has_value());
  const std::string haiku =
      gfx::dump_text(*record(*spinner->find_view("increment"), palette));

  // Then
  ASSERT_EQ(at_maximum.arrow_flags.size(), 2U);
  EXPECT_FALSE(at_maximum.arrow_flags[0].has(look::ControlState::disabled));
  EXPECT_TRUE(at_maximum.arrow_flags[1].has(look::ControlState::disabled));
  ASSERT_EQ(disabled.arrow_flags.size(), 2U);
  EXPECT_TRUE(disabled.arrow_flags[0].has(look::ControlState::disabled));
  EXPECT_TRUE(disabled.arrow_flags[1].has(look::ControlState::disabled));
  const std::size_t arrow = haiku.rfind("StrokePolyline");
  ASSERT_NE(arrow, std::string::npos);
  EXPECT_TRUE(haiku.substr(arrow).contains(color_text(look::tint_color(
      palette.get(look::ColorRole::control_background), look::darken1_tint))))
      << haiku.substr(arrow);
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
  const ScopedDefault<text::TextSystem> scoped_text(&text);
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
  const ScopedDefault<Clock> scoped_clock(&clock);
  const auto seen = std::make_shared<std::vector<std::uint32_t>>();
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
  const ScopedDefault<Clock> scoped_clock(&clock);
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
    spinner.set_value(5);
    spinner.text_view()->select(0, 0);
    spinner.text_view()->key_down("");
    return true;
  });
  window.key(keys::down_arrow);
  const std::int32_t after_down = value_of(window);
  const auto down = caret();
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
  EXPECT_EQ(after_down, 5);
  EXPECT_EQ(down, (std::pair{1, 1}));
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
  const ScopedDefault<text::TextSystem> scoped_text(&text);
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
  // Success criteria: Without the spinner the items have no view and no
  //   size, are not visible and take a frame without reaching it. Removing the
  //   spinner from the grid deletes its items, after which it hands out new
  //   ones. A label item alone does not move its spinner: the frame needs both.
  // Why it matters: Layouts and spinners are destroyed in either order;
  //   an item must not reach a spinner that is gone.
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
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
  const bool no_view = label->view() == nullptr && field->view() == nullptr;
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

  // Then
  EXPECT_GT(label_size.w, 0);
  EXPECT_TRUE(no_view);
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
  const ScopedDefault<text::TextSystem> scoped_text(&text);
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

  // Then
  EXPECT_EQ(divider, 42 + 5);
  EXPECT_EQ(bare_divider, 0);
  EXPECT_EQ(unplaced, 42 + 5);
  EXPECT_EQ(set, 42 + 5);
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
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  widgets::Spinner spinner({0, 0, 200, 24}, "count", "Count:", nullptr);
  spinner.set_range(0, 9);

  // When
  spinner.text_view()->select_all();
  spinner.text_view()->key_down("7");
  spinner.text_view()->make_focus(true);
  spinner.text_view()->make_focus(false);
  const std::string typed(spinner.text_view()->text());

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
  const ScopedDefault<ngui::text::TextSystem> scoped_text(&text);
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

TEST(AbstractSpinnerTest, AHeldButtonStopsWhenTheSpinnerIsDisabled) {
  // What is tested: With a ManualClock, the increment button pressed (0 to
  //   1) and the spinner disabled while it is held; the clock on by 1 s;
  //   enabled again, still held, and on by another second.
  // Success criteria: The value stays 1: the press ended with the spinner.
  // Why it matters: A program disables a spinner when its value must not
  //   change any more; the button went on stepping until it was released
  //   (defect analysis 2026-12-21T19-00-10, finding 7).
  //
  // Given
  ManualClock clock;
  const test::ScopedDefault<Clock> clock_default(&clock);
  ControlWindow window("Spinner", {100, 100, 400, 200},
                       spinner_window("spinner recording"));
  const gfx::Point on_increment{10 + 188, 10 + 12};
  const auto enable = [&window](bool on) {
    return window.with<widgets::Spinner>("count", [on](widgets::Spinner& it) {
      it.set_enabled(on);
      return true;
    });
  };
  const auto hold = [&] {
    for (int step = 0; step < 5; step++) {
      clock.advance(200ms);
      (void)value_of(window);
    }
    return value_of(window);
  };

  // When
  mouse(window, msg_mouse_moved, on_increment, 1);
  mouse(window, msg_mouse_down, on_increment, 1);
  const std::int32_t pressed = value_of(window);
  (void)enable(false);
  const std::int32_t disabled = hold();
  (void)enable(true);
  const std::int32_t enabled = hold();
  mouse(window, msg_mouse_up, on_increment, 0);

  // Then
  EXPECT_EQ(pressed, 1);
  EXPECT_EQ(disabled, 1);
  EXPECT_EQ(enabled, 1);
}

}  // namespace
