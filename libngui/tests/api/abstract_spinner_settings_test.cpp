/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The settings of the spinners: setters of size, divider, label and
// state, scripting of every property and its refusals, the suites,
// assistive technology, and the ranges of Spinner and DecimalSpinner.

#include "api/abstract_spinner_looks.hpp"
#include "support/code_of.hpp"
#include "support/control_window.hpp"
#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/locale/number_format.hpp>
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
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;
using namespace ngui::test::abstract_spinner;

TEST(AbstractSpinnerSettingsTest, SizeDividerLabelAndStateFollowTheirSetters) {
  // What is tested: A spinner "Count:" 200 × 24 in a window: its maximum
  //   size and alignment; resize_to_preferred(); set_divider() 60.4, 60
  //   again; set_label("Longer label:"); resize_to(250, 24); disabled and
  //   enabled again; its field's color changed and msg_colors_updated;
  //   the divider at 120 and the alignment right and center, recorded. A
  //   spinner without a label resized to its preferred size.
  // Success criteria: The maximum is unlimited wide and the minimum high,
  //   aligned left in the middle. resize_to_preferred() puts the divider
  //   after the label (42 + 5), at 0 without one. The divider rounds to 60
  //   and moves the field (2 after it). With the longer label the minimum
  //   is that of the spinner without a label plus 91 + 5. Resized, the buttons
  //   follow the right edge. Disabled, the field is not navigable; enabled, it
  //   is again. The colors message gives the field the document background
  //   again. The label is drawn ending 3 before the divider (right) and
  //   centered before it.
  // Why it matters: Haiku's BAbstractSpinner setters; applications place
  //   and restyle spinners at run time.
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
  spinner->set_divider(120);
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
  EXPECT_EQ(labels[0].x, 120 - (7 * 13) - 3);
  EXPECT_EQ(labels[1].x, std::round((120 - (7 * 13)) / 2.0F));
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

TEST(AbstractSpinnerSettingsTest, ScriptingCoversEveryProperty) {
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
  EXPECT_EQ(code_of(scripting_result(bad_min)), ErrorCode::bad_type);
  EXPECT_EQ(suites.get_string("suites", ""),
            "suite/vnd.Haiku-intenger-spinner");
  EXPECT_DOUBLE_EQ(zoom_max.get_double("result", -1), 50);
  EXPECT_DOUBLE_EQ(zoom_min.get_double("result", -1), 1.5);
  EXPECT_DOUBLE_EQ(zoom_step.get_double("result", -1), 0.5);
  EXPECT_DOUBLE_EQ(zoom_value.get_double("result", -1), 1.5);
  EXPECT_EQ(code_of(scripting_result(bad_value)), ErrorCode::bad_type);
  EXPECT_EQ(code_of(scripting_result(bad_precision)), ErrorCode::bad_type);
}

TEST(AbstractSpinnerSettingsTest,
     AScriptedAlignmentOutsideTheEnumerationIsRefused) {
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
  EXPECT_EQ(code_of(scripting_result(beyond)), ErrorCode::out_of_range);
  EXPECT_EQ(code_of(scripting_result(negative)), ErrorCode::out_of_range);
  EXPECT_EQ(align.get_int32("result", -1), 1);
}

TEST(AbstractSpinnerSettingsTest,
     ScriptedNumbersOutsideTheirDomainChangeNothing) {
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

TEST(AbstractSpinnerSettingsTest, SuitesNeedAMessage) {
  // What is tested: get_supported_suites(nullptr) of a spinner and a
  //   decimal spinner; the decimal spinner's suites.
  // Success criteria: Without a message invalid_argument; the decimal
  //   spinner's suites name it, the spinner and the control.
  // Why it matters: Scripting asks for the suites; a missing message is a
  //   caller's error, not a crash.
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  widgets::Spinner spinner({0, 0, 200, 24}, "count", "Count:", nullptr);
  widgets::DecimalSpinner decimal({0, 0, 200, 24}, "zoom", "Zoom:", nullptr);

  // When
  const auto spinner_none = spinner.get_supported_suites(nullptr);
  const auto decimal_none = decimal.get_supported_suites(nullptr);
  const auto base_none = static_cast<widgets::AbstractSpinner&>(spinner)
                             .AbstractSpinner::get_supported_suites(nullptr);
  Message suites;
  const auto decimal_suites = decimal.get_supported_suites(&suites);

  // Then
  EXPECT_EQ(code_of(spinner_none), ErrorCode::invalid_argument);
  EXPECT_EQ(code_of(decimal_none), ErrorCode::invalid_argument);
  EXPECT_EQ(code_of(base_none), ErrorCode::invalid_argument);
  EXPECT_TRUE(decimal_suites.has_value());
  EXPECT_EQ(suites.get_string("suites", ""), "suite/vnd.Haiku-decimal-spinner");
}

TEST(AbstractSpinnerSettingsTest, AssistiveTechnologySeesOneNode) {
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
  const ScopedDefault<text::TextSystem> scoped_text(&text);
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
  EXPECT_EQ(code_of(down), ErrorCode::out_of_range);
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
  const ScopedDefault<text::TextSystem> scoped_text(&text);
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
  const ScopedDefault<text::TextSystem> scoped_text(&text);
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

  // Then
  EXPECT_EQ(range, (widgets::Range<std::int32_t>{.min = -3, .max = 3}));
  EXPECT_FALSE(up_off);
  EXPECT_FALSE(down_off);
  EXPECT_FALSE(up_at_max);
  EXPECT_TRUE(down_at_max);
}

TEST(AbstractSpinnerSettingsTest, ANewLookPlacesTheFieldAndTheButtonsAnew) {
  // What is tested: A spinner made with a frame, in a window with the look
  //   "spinner recording", whose control look is then set to one with a
  //   stepper; a second spinner made in a window that has that look from the
  //   beginning.
  // Success criteria: The change moves the buttons; afterwards the children of
  //   the first spinner have the frames of the second one's.
  // Why it matters: Switching the look must be like starting in it (18.7).
  //   The buttons stayed side by side where the look draws a stepper (defect
  //   analysis 2026-12-23T20-33-14, finding 8).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  register_looks();
  const auto frames = [](const View& view) {
    std::vector<gfx::Rect> result;
    result.reserve(static_cast<std::size_t>(view.count_children()));
    for (std::int32_t i = 0; i < view.count_children(); i++) {
      result.push_back(view.child_at(i)->frame());
    }
    return result;
  };
  const auto make = [] {
    return std::make_unique<widgets::Spinner>(gfx::Rect{10, 10, 210, 40},
                                              "spinner", "Count:", nullptr);
  };
  Window changing({0, 0, 300, 100}, "changing");
  ASSERT_TRUE(changing.set_control_look("spinner recording").has_value());
  const View* changed = changing.add_child(make());
  const std::vector<gfx::Rect> before = frames(*changed);
  Window fresh({0, 0, 300, 100}, "fresh");
  ASSERT_TRUE(fresh.set_control_look("spinner stepper").has_value());
  const View* started = fresh.add_child(make());

  // When
  ASSERT_TRUE(changing.set_control_look("spinner stepper").has_value());
  Message look_changed(msg_look_changed);
  changing.find_view("spinner")->message_received(&look_changed);

  // Then
  EXPECT_NE(frames(*changed), before);
  EXPECT_EQ(frames(*changed), frames(*started));
}

}  // namespace
