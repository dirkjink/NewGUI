/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/widgets/decimal_spinner.hpp>
#include <libngui/widgets/spinner.hpp>

#include <chrono>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/locale/number_format.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/property_info.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include "support/fixed_text_system.hpp"
#include "support/scoped_environment.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t kStepped = four_char_code("STPD");
constexpr std::uint32_t kAsk = four_char_code("ASK ");

// A window with the spinner "count" ("Count:", 0 to 5) at (10, 10), 200 ×
// 24, focused, sending kStepped to the window, which keeps the values it
// sends; kAsk is answered with the value, the text, how many it sent and
// whether the buttons work.
class SpinnerWindow : public Window {
 public:
  SpinnerWindow() : Window({0, 0, 300, 100}, "spin") {
    auto spinner = std::make_unique<widgets::Spinner>(
        gfx::Rect{10, 10, 210, 34}, "count",
        "Count:", std::make_unique<Message>(kStepped));
    spinner->set_range(0, 5);
    fSpinner = static_cast<widgets::Spinner*>(add_child(std::move(spinner)));
    fSpinner->make_focus(true);
  }

  void message_received(Message* message) override {
    if (message->what == kStepped) {
      fSent.push_back(message->get_int32("be:value", -1));
      return;
    }
    if (message->what != kAsk) {
      if (message->what == four_char_code("STYL")) {
        fSpinner->set_button_style(static_cast<widgets::SpinnerButtonStyle>(
            message->get_int32("style", 0)));
        return;
      }
      Window::message_received(message);
      return;
    }
    Message reply(kAsk);
    (void)reply.add_int32("value", fSpinner->value());
    (void)reply.add_string("text", fSpinner->text_view()->text());
    (void)reply.add_int32("sent", static_cast<std::int32_t>(fSent.size()));
    (void)reply.add_bool("up", fSpinner->is_increment_enabled());
    (void)reply.add_bool("down", fSpinner->is_decrement_enabled());
    (void)message->send_reply(reply);
  }

 private:
  widgets::Spinner* fSpinner = nullptr;
  std::vector<std::int32_t> fSent;
};

struct SpinState {
  std::int32_t value = -1;
  std::string text;
  std::int32_t sent = -1;
  bool up = false;
  bool down = false;
};

// A running SpinnerWindow, activated, with the fixed text system.
class RunningSpinner {
 public:
  RunningSpinner() {
    text::TextSystem::set_default(&fText);
    fWindow = *Looper::run(std::make_unique<SpinnerWindow>());
    Message activated(msg_window_activated);
    (void)activated.add_bool("active", true);
    EXPECT_TRUE(fWindow.send_message(activated).has_value());
  }

  ~RunningSpinner() {
    (void)fWindow.send_message(msg_quit_requested);
    (void)fWindow.wait_for_looper_quit(5s);
    text::TextSystem::set_default(nullptr);
  }

  void Key(std::string_view bytes, ModifierFlags modifiers = {}) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", bytes);
    (void)message.add_int32("modifiers",
                            static_cast<std::int32_t>(modifiers.raw()));
    EXPECT_TRUE(fWindow.send_message(message).has_value());
  }

  void Mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    EXPECT_TRUE(fWindow.send_message(message).has_value());
  }

  void Style(widgets::SpinnerButtonStyle style) {
    Message message(four_char_code("STYL"));
    (void)message.add_int32("style", static_cast<std::int32_t>(style));
    EXPECT_TRUE(fWindow.send_message(message).has_value());
  }

  SpinState Ask() {
    Message reply;
    EXPECT_TRUE(fWindow.send_message(Message(kAsk), &reply).has_value());
    EXPECT_TRUE(fWindow.send_message(Message(kAsk), &reply).has_value());
    return {reply.get_int32("value", -1),
            std::string(reply.get_string("text", "?")),
            reply.get_int32("sent", -1), reply.get_bool("up", false),
            reply.get_bool("down", false)};
  }

 private:
  FixedTextSystem fText;
  Messenger fWindow;
};

// The spinner "count" of 200 × 24 at (10, 10): its text field ends 3
// pixels before the decrement button, each button as wide as the field is
// high (20), 2 pixels from the right.
constexpr gfx::Point kIncrement{10 + 188, 10 + 12};
constexpr gfx::Point kDecrement{10 + 168, 10 + 12};

TEST(SpinnerTest, ValuesStayInTheirRange) {
  // What is tested: A spinner from 0 to 5 outside a window: values 7, 4,
  // 4 again, -2; the text "3" and "x" taken; steps at both ends.
  // Success criteria: 7 becomes 5 ("5"), the up button off and the down
  // button on; 4 enables both; -2 becomes 0. Taking "3" gives 3, "x" 0
  // (atol()). A step past an end changes nothing. Each change invokes,
  // setting the same value does not.
  // Why it matters: Haiku's BSpinner clips to its range and tells the
  // buttons whether they can still step.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::Spinner spinner({0, 0, 200, 24}, "count",
                           "Count:", std::make_unique<Message>(kStepped));
  spinner.set_range(0, 5);

  // When
  spinner.set_value(7);
  const std::string seven(spinner.text_view()->text());
  const bool upAtMax = spinner.is_increment_enabled();
  const bool downAtMax = spinner.is_decrement_enabled();
  spinner.increment();
  const std::int32_t afterIncrement = spinner.value();
  spinner.set_value(4);
  const bool upAtFour = spinner.is_increment_enabled();
  spinner.set_value(-2);
  const std::int32_t clipped = spinner.value();
  spinner.decrement();
  const std::int32_t afterDecrement = spinner.value();
  spinner.text_view()->set_text("3");
  spinner.set_value_from_text();
  const std::int32_t three = spinner.value();
  spinner.text_view()->set_text("x");
  spinner.set_value_from_text();
  const std::int32_t none = spinner.value();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(seven, "5");
  EXPECT_FALSE(upAtMax);
  EXPECT_TRUE(downAtMax);
  EXPECT_EQ(afterIncrement, 5);
  EXPECT_TRUE(upAtFour);
  EXPECT_EQ(clipped, 0);
  EXPECT_EQ(afterDecrement, 0);
  EXPECT_EQ(three, 3);
  EXPECT_EQ(none, 0);
  EXPECT_EQ(spinner.min_value(), 0);
  EXPECT_EQ(spinner.max_value(), 5);
}

TEST(SpinnerTest, OverlongNumbersSaturate) {
  // What is tested: A spinner over the whole int32 range outside a
  // window, taking the texts of 25 nines, of minus 25 nines, " +12",
  // "-7x", "+-3" and "2147483648".
  // Success criteria: As atol() reads, but saturated: 25 nines give the
  // int32 maximum, minus 25 nines the minimum; " +12" is 12 (white space
  // and a plus sign), "-7x" -7 (digits up to the first other character),
  // "+-3" 0 (no number), "2147483648" the maximum.
  // Why it matters: A user can type any number of digits; atol() is
  // undefined for a number it cannot represent (C 7.22.1).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::Spinner spinner({0, 0, 200, 24}, "count", "Count:", nullptr);
  spinner.set_range(std::numeric_limits<std::int32_t>::min(),
                    std::numeric_limits<std::int32_t>::max());
  const auto take = [&spinner](std::string_view typed) {
    spinner.set_value(1);
    spinner.text_view()->set_text(typed);
    spinner.set_value_from_text();
    return spinner.value();
  };

  // When
  const std::int32_t nines = take(std::string(25, '9'));
  const std::int32_t minusNines = take("-" + std::string(25, '9'));
  const std::int32_t plus = take(" +12");
  const std::int32_t trailing = take("-7x");
  const std::int32_t twoSigns = take("+-3");
  const std::int32_t beyond = take("2147483648");
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(nines, std::numeric_limits<std::int32_t>::max());
  EXPECT_EQ(minusNines, std::numeric_limits<std::int32_t>::min());
  EXPECT_EQ(plus, 12);
  EXPECT_EQ(trailing, -7);
  EXPECT_EQ(twoSigns, 0);
  EXPECT_EQ(beyond, std::numeric_limits<std::int32_t>::max());
}

TEST(SpinnerTest, KeysStepAndEnterTakesTheText) {
  // What is tested: The focused spinner (0 to 5) in a running window: Up
  // twice, Down; its "1" deleted, "4" typed and Enter; then with
  // horizontal arrow buttons
  // Up, Control+Left and Control+Right; with plus and minus again "9"
  // typed and Enter.
  // Success criteria: Up and Down step (1, 2, 1); the typed "4" becomes
  // the value with Enter. With horizontal arrows Up moves the caret only,
  // Control+Left steps down and Control+Right up. "9" is clipped to 5 and
  // shown as "5". The window gets one message for each change.
  // Why it matters: Haiku's SpinnerTextView: the keyboard steps and takes
  // typed numbers.
  //
  // Given
  RunningSpinner spinner;

  // When
  spinner.Key(std::string(1, keys::up_arrow));
  const SpinState once = spinner.Ask();
  spinner.Key(std::string(1, keys::up_arrow));
  spinner.Key(std::string(1, keys::down_arrow));
  const SpinState back = spinner.Ask();
  // the "1" replaced: Backspace after it
  spinner.Key(std::string(1, keys::end));
  spinner.Key(std::string(1, keys::backspace));
  spinner.Key("4");
  spinner.Key(std::string(1, keys::enter));
  const SpinState typed = spinner.Ask();
  spinner.Style(widgets::SpinnerButtonStyle::horizontal_arrows);
  spinner.Key(std::string(1, keys::up_arrow));
  const SpinState caretOnly = spinner.Ask();
  spinner.Key(std::string(1, keys::left_arrow), Modifier::control);
  const SpinState left = spinner.Ask();
  spinner.Key(std::string(1, keys::right_arrow), Modifier::control);
  const SpinState right = spinner.Ask();
  spinner.Style(widgets::SpinnerButtonStyle::plus_minus);
  spinner.Key(std::string(1, keys::end));
  spinner.Key(std::string(1, keys::backspace));
  spinner.Key("9");
  spinner.Key(std::string(1, keys::enter));
  const SpinState clipped = spinner.Ask();

  // Then
  EXPECT_EQ(once.value, 1);
  EXPECT_EQ(back.value, 1);
  EXPECT_EQ(typed.value, 4);
  EXPECT_EQ(caretOnly.value, 4);
  EXPECT_EQ(left.value, 3);
  EXPECT_EQ(right.value, 4);
  EXPECT_EQ(clipped.value, 5);
  EXPECT_EQ(clipped.text, "5");
  EXPECT_EQ(clipped.sent, 7);
}

TEST(SpinnerTest, AButtonRepeatsWhileItIsPressed) {
  // What is tested: With a ManualClock, the spinner (0 to 5) at 0: the
  // up button pressed, the clock on by 200 ms twice, released, on by
  // 400 ms; then the down button pressed at 1 and held for 400 ms.
  // Success criteria: The press steps at once (1), each 200 ms again (2,
  // 3); after the release nothing more. The down button steps to 0 and
  // stops there: at the minimum it is disabled.
  // Why it matters: Haiku's SpinnerButton repeats every 200 ms while it
  // is held.
  //
  // Given
  ManualClock clock;
  Clock::set_default(&clock);
  {
    RunningSpinner spinner;

    // When
    spinner.Mouse(msg_mouse_down, kIncrement, 1);
    const SpinState pressed = spinner.Ask();
    clock.advance(200ms);
    const SpinState once = spinner.Ask();
    clock.advance(200ms);
    const SpinState twice = spinner.Ask();
    spinner.Mouse(msg_mouse_up, kIncrement, 0);
    (void)spinner.Ask();
    clock.advance(400ms);
    const SpinState released = spinner.Ask();
    spinner.Key(std::string(1, keys::down_arrow));
    spinner.Key(std::string(1, keys::down_arrow));
    spinner.Mouse(msg_mouse_down, kDecrement, 1);
    clock.advance(200ms);
    (void)spinner.Ask();
    clock.advance(200ms);
    const SpinState down = spinner.Ask();
    spinner.Mouse(msg_mouse_up, kDecrement, 0);

    // Then
    EXPECT_EQ(pressed.value, 1);
    EXPECT_EQ(once.value, 2);
    EXPECT_EQ(twice.value, 3);
    EXPECT_EQ(released.value, 3);
    EXPECT_EQ(down.value, 0);
    EXPECT_FALSE(down.down);
    EXPECT_TRUE(down.up);
  }
  Clock::set_default(nullptr);
}

TEST(SpinnerTest, TheFieldAndButtonsShareTheFrame) {
  // What is tested: With the fixed text system: a spinner "Count:" at
  // 200 × 24 (its text field, its buttons); its minimum size; one without
  // a label.
  // Success criteria: The field begins 2 pixels right of the divider and
  // ends 3 pixels before the decrement button; each button is 20 wide
  // (the field's height) and 24 high, the increment button 2 pixels from
  // the right. The minimum is a field of "99999" (35) plus two buttons of
  // the field's height (a line of 14 + 4 + 1) plus 1, after the divider (the
  // label and the look's spacing); without a label just that.
  // Why it matters:
  // Haiku's _LayoutTextView() and _ValidateLayoutData(), in pixel counts.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::Spinner labeled({0, 0, 200, 24}, "count", "Count:", nullptr);
  widgets::Spinner bare({0, 0, 200, 24}, "bare", "", nullptr);
  const float spacing =
      look::LookRegistry::get_default().current()->default_label_spacing(text);

  // When
  const gfx::Rect field = labeled.text_view()->frame();
  const gfx::Rect decrement = labeled.find_view("decrement")->frame();
  const gfx::Rect increment = labeled.find_view("increment")->frame();
  const gfx::Size min = labeled.min_size();
  const gfx::Size bareMin = bare.min_size();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(field.x0, labeled.divider() + 2);
  EXPECT_EQ(field.y0, 2);
  EXPECT_EQ(field.y1, 22);
  EXPECT_EQ(decrement, (gfx::Rect{158, 0, 178, 24}));
  EXPECT_EQ(increment, (gfx::Rect{178, 0, 198, 24}));
  EXPECT_EQ(field.x1, decrement.x0 - 3);
  EXPECT_EQ(bareMin, (gfx::Size{35 + 2 * 19 + 1, 19}));
  EXPECT_EQ(min.w, bareMin.w + std::ceil(42 + spacing));
  EXPECT_EQ(min.h, 19);
}

TEST(DecimalSpinnerTest, ValuesFollowPrecisionAndStep) {
  // What is tested: In the "C" number format, a decimal spinner (0 to
  // 100, precision 2, step 1): 1.5; step 0.25 up; range 0 to 2 and 5; the
  // texts "1.234", "abc" and "-3" taken; precision 1 and 1.26.
  // Success criteria: "1.50"; 1.75 ("1.75"); 5 clipped to 2 ("2.00");
  // "1.234" rounded to 1.23; "abc" is no number: the value stays and its
  // text comes back; "-3" clipped to 0; with precision 1, "1.3".
  // Why it matters: Haiku's BDecimalSpinner formats and parses with the
  // locale's number format and rounds to its precision.
  //
  // Given
  const ScopedEnvironment numbers("LC_ALL", "C");
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::DecimalSpinner spinner({0, 0, 200, 24}, "zoom", "Zoom:", nullptr);

  // When
  spinner.set_value(1.5);
  const std::string half(spinner.text_view()->text());
  spinner.set_step(0.25);
  spinner.increment();
  const double stepped = spinner.value();
  const std::string steppedText(spinner.text_view()->text());
  spinner.set_range(0, 2);
  spinner.set_value(5.0);
  const std::string top(spinner.text_view()->text());
  spinner.text_view()->set_text("1.234");
  spinner.set_value_from_text();
  const double rounded = spinner.value();
  spinner.text_view()->set_text("abc");
  spinner.set_value_from_text();
  const double kept = spinner.value();
  const std::string keptText(spinner.text_view()->text());
  spinner.text_view()->set_text("-3");
  spinner.set_value_from_text();
  const double negative = spinner.value();
  spinner.set_precision(1);
  spinner.set_value(1.26);
  const std::string coarse(spinner.text_view()->text());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(half, "1.50");
  EXPECT_DOUBLE_EQ(stepped, 1.75);
  EXPECT_EQ(steppedText, "1.75");
  EXPECT_EQ(top, "2.00");
  EXPECT_DOUBLE_EQ(rounded, 1.23);
  EXPECT_DOUBLE_EQ(kept, 1.23);
  EXPECT_EQ(keptText, "1.23");
  EXPECT_DOUBLE_EQ(negative, 0);
  EXPECT_EQ(coarse, "1.3");
}

TEST(SpinnerTest, AssistiveTechnologyStepsAndSetsIt) {
  // What is tested: The accessible info of a spinner "Count:" from 0 to 5
  // at 4; Increment twice, Decrement, SetValue "2" and without a value;
  // disabled.
  // Success criteria: Role spin_button named "Count:", value "4", number
  // 4 between 0 and 5 in steps of 1, with Increment, Decrement, SetValue
  // and Focus. Increment goes to 5, a second is out_of_range (the up button
  // is off), Decrement to 4, SetValue "2" to 2; without "value" it is
  // invalid_argument. Disabled, only Focus stays and the steps are
  // not_supported.
  // Why it matters: Screen readers step spinners as their buttons do
  // (AccessKit's spin button).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::Spinner spinner({0, 0, 200, 24}, "count", "Count:", nullptr);
  spinner.set_range(0, 5);
  spinner.set_value(4);

  // When
  accessibility::AccessibleInfo info;
  spinner.get_accessible_info(&info);
  const auto up = spinner.perform_accessible_action(
      accessibility::AccessibleAction::increment, Message());
  const auto past = spinner.perform_accessible_action(
      accessibility::AccessibleAction::increment, Message());
  const auto down = spinner.perform_accessible_action(
      accessibility::AccessibleAction::decrement, Message());
  const std::int32_t afterDown = spinner.value();
  Message two;
  (void)two.add_string("value", "2");
  const auto set = spinner.perform_accessible_action(
      accessibility::AccessibleAction::set_value, two);
  const std::int32_t afterSet = spinner.value();
  const auto noValue = spinner.perform_accessible_action(
      accessibility::AccessibleAction::set_value, Message());
  spinner.set_enabled(false);
  accessibility::AccessibleInfo disabled;
  spinner.get_accessible_info(&disabled);
  const auto refused = spinner.perform_accessible_action(
      accessibility::AccessibleAction::increment, Message());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(info.role, accessibility::AccessibleRole::spin_button);
  EXPECT_EQ(info.name, "Count:");
  EXPECT_EQ(info.value, "4");
  EXPECT_EQ(info.numeric_value, 4);
  EXPECT_EQ(info.minimum, 0);
  EXPECT_EQ(info.maximum, 5);
  EXPECT_EQ(info.step, 1);
  EXPECT_TRUE(info.actions.has(accessibility::AccessibleAction::increment));
  EXPECT_TRUE(info.actions.has(accessibility::AccessibleAction::decrement));
  EXPECT_TRUE(info.actions.has(accessibility::AccessibleAction::set_value));
  EXPECT_TRUE(info.actions.has(accessibility::AccessibleAction::focus));
  EXPECT_TRUE(up.has_value());
  ASSERT_FALSE(past.has_value());
  EXPECT_EQ(past.error().code, ErrorCode::out_of_range);
  EXPECT_TRUE(down.has_value());
  EXPECT_EQ(afterDown, 4);
  EXPECT_TRUE(set.has_value());
  EXPECT_EQ(afterSet, 2);
  ASSERT_FALSE(noValue.has_value());
  EXPECT_EQ(noValue.error().code, ErrorCode::invalid_argument);
  EXPECT_FALSE(
      disabled.actions.has(accessibility::AccessibleAction::increment));
  EXPECT_TRUE(disabled.actions.has(accessibility::AccessibleAction::focus));
  EXPECT_EQ(refused.error().code, ErrorCode::not_supported);
}

// A window "Spinners" with the spinner "count" (0 to 10 at 3) and the
// decimal spinner "zoom".
class ScriptedWindow : public Window {
 public:
  ScriptedWindow()
      : Window({100, 100, 400, 200}, "Spinners", WindowLook::titled) {
    auto count = std::make_unique<widgets::Spinner>(gfx::Rect{10, 10, 210, 34},
                                                    "count", "Count:", nullptr);
    count->set_range(0, 10);
    count->set_value(3);
    (void)add_child(std::move(count));
    (void)add_child(std::make_unique<widgets::DecimalSpinner>(
        gfx::Rect{10, 40, 210, 64}, "zoom", "Zoom:", nullptr));
  }
};

// \a command for \a property of the view \a view of the window "Spinners".
Message Script(std::uint32_t command, std::string_view property,
               std::string_view view) {
  Message message(command);
  (void)message.add_specifier(property);
  (void)message.add_specifier("View", view);
  (void)message.add_specifier("Window", "Spinners");
  return message;
}

TEST(SpinnerTest, ScriptingReadsAndSetsTheirProperties) {
  // What is tested: Through the application: "Value" and "MaxValue" of
  // the spinner (0 to 10 at 3); "MaxValue" set to 2; "button_style" set to
  // 1 and read; "Divider" read; "button_style" 7; the decimal spinner's
  // "Precision" set to 1 and "Value" set to 2.25, both read; its suites.
  // Success criteria: 3 and 10; with the maximum 2 the value is 2;
  // button_style 1 (vertical arrows); the divider a float; 7 is
  // out_of_range. Precision 1; the decimal value 2.25 (a double). The
  // suites name the decimal spinner, the spinner and the control.
  // Why it matters: Haiku lists these properties (it answered only
  // Control's); remote control and tests read and set spinners through
  // them.
  //
  // Given
  TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-spinner-script-test");
  Driver driver(app);
  auto owned = std::make_unique<ScriptedWindow>();
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const Messenger application(&app);
  const auto ask = [&application](const Message& message) {
    Message reply;
    EXPECT_TRUE(application.send_message(message, &reply, 5s).has_value());
    return reply;
  };
  const auto set = [&ask](std::string_view property, std::string_view view,
                          auto add) {
    Message message = Script(msg_set_property, property, view);
    add(message);
    return ask(message);
  };

  // When
  const Message value = ask(Script(msg_get_property, "Value", "count"));
  const Message max = ask(Script(msg_get_property, "MaxValue", "count"));
  (void)set("MaxValue", "count",
            [](Message& m) { (void)m.add_int32("data", 2); });
  const Message clipped = ask(Script(msg_get_property, "Value", "count"));
  (void)set("ButtonStyle", "count",
            [](Message& m) { (void)m.add_int32("data", 1); });
  const Message style = ask(Script(msg_get_property, "ButtonStyle", "count"));
  const Message divider = ask(Script(msg_get_property, "Divider", "count"));
  const Message badStyle = set(
      "ButtonStyle", "count", [](Message& m) { (void)m.add_int32("data", 7); });
  (void)set("Precision", "zoom",
            [](Message& m) { (void)m.add_int32("data", 1); });
  (void)set("Value", "zoom",
            [](Message& m) { (void)m.add_double("data", 2.25); });
  const Message precision = ask(Script(msg_get_property, "Precision", "zoom"));
  const Message decimal = ask(Script(msg_get_property, "Value", "zoom"));
  const Message suites = ask(Script(msg_get_property, "Suites", "zoom"));
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(value.get_int32("result", -1), 3);
  EXPECT_EQ(max.get_int32("result", -1), 10);
  EXPECT_EQ(clipped.get_int32("result", -1), 2);
  EXPECT_EQ(style.get_int32("result", -1), 1);
  EXPECT_TRUE(divider.find_float("result").has_value());
  EXPECT_EQ(scripting_result(badStyle).error().code, ErrorCode::out_of_range);
  EXPECT_EQ(precision.get_int32("result", -1), 1);
  EXPECT_DOUBLE_EQ(decimal.get_double("result", -1), 2.25);
  std::vector<std::string> names;
  for (std::int32_t i = 0; auto suite = suites.find_string("suites", i); i++) {
    names.emplace_back(*suite);
  }
  EXPECT_EQ(names.at(0), "suite/vnd.Haiku-decimal-spinner");
  EXPECT_EQ(names.at(1), "suite/vnd.Haiku-spinner");
  EXPECT_EQ(names.at(2), "suite/vnd.Be-control");
}

TEST(NumberFormatTest, ParseReadsTheLocalesNumbers) {
  // What is tested: parse() in "C": "1234.5", " -3 ", "+2", "0.001",
  // "12345678901234567890", 3 after 310 zeros of fraction, "", "1.2.3",
  // "1,234", "x"; in de_DE (where the system has it): "1.234,5" and "1,5".
  // Success criteria: 1234.5, -3, 2, 0.001, 1.2345678901234567e19,
  // 3e-311 (not 0: the scaling stays finite); the rest bad_data ("C" has
  // no grouping). In German 1234.5 and 1.5.
  // Why it matters: DecimalSpinner takes typed numbers in the user's
  // format; Haiku's BNumberFormat::Parse().
  //
  // Given
  const locale::NumberFormat c("C");
  const locale::NumberFormat german("de_DE");

  // When / Then
  EXPECT_DOUBLE_EQ(*c.parse("1234.5"), 1234.5);
  EXPECT_DOUBLE_EQ(*c.parse(" -3 "), -3);
  EXPECT_DOUBLE_EQ(*c.parse("+2"), 2);
  EXPECT_DOUBLE_EQ(*c.parse("0.001"), 0.001);
  EXPECT_DOUBLE_EQ(*c.parse("12345678901234567890"), 1.2345678901234567e19);
  // beyond 10^308 in the scaling (found by fuzzing): small, not 0
  EXPECT_NEAR(*c.parse("0." + std::string(310, '0') + "3") / 3e-311, 1, 1e-9);
  for (const char* bad : {"", "1.2.3", "1,234", "x", "-"}) {
    EXPECT_EQ(c.parse(bad).error().code, ErrorCode::bad_data) << bad;
  }
  if (german.is_system_locale()) {
    EXPECT_DOUBLE_EQ(*german.parse(german.format(1234.5, 1)), 1234.5);
    EXPECT_DOUBLE_EQ(*german.parse("1,5"), 1.5);
  }
}

}  // namespace
