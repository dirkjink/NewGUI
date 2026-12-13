/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/window.hpp>

#include "support/fake_platform.hpp"
#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_ok = four_char_code("OKAY");
constexpr std::uint32_t msg_remove_name = four_char_code("RMNM");

// A form: a box with an OK button that counts in a label, a check box, a
// text field, and a disabled button.
class FormWindow : public Window {
 public:
  FormWindow() : Window({100, 100, 400, 300}, "Form", WindowLook::titled) {
    auto box =
        std::make_unique<widgets::GroupBox>(gfx::Rect{10, 10, 290, 190}, "box");
    box->add_child(
        std::make_unique<widgets::Button>(gfx::Rect{10, 10, 90, 35}, "ok", "OK",
                                          std::make_unique<Message>(msg_ok)));
    box->add_child(std::make_unique<widgets::CheckBox>(
        gfx::Rect{10, 45, 150, 65}, "autosave", "Save automatically", nullptr));
    box->add_child(std::make_unique<widgets::TextField>(
        gfx::Rect{10, 75, 270, 100}, "name", "Name:", "", nullptr));
    auto off = std::make_unique<widgets::Button>(
        gfx::Rect{100, 10, 180, 35}, "off", "Off",
        std::make_unique<Message>(msg_ok));
    off->set_enabled(false);
    box->add_child(std::move(off));
    add_child(std::move(box));
    add_child(std::make_unique<widgets::Label>(gfx::Rect{10, 195, 290, 199},
                                               "count", "0"));
  }

  void message_received(Message* message) override {
    if (message->what == msg_ok) {
      count_++;
      dynamic_cast<widgets::Label*>(find_view("count"))
          ->set_text(std::to_string(count_));
      return;
    }
    if (message->what == msg_remove_name) {
      if (View* name = find_view("name")) {
        (void)name->remove_self();
      }
      return;
    }
    Window::message_received(message);
  }

 private:
  int count_ = 0;
};

// A looper that keeps itself busy for ever.
class BusyLooper : public Looper {
 public:
  BusyLooper() : Looper("busy") {}

  void message_received(Message* message) override {
    if (message->what == four_char_code("SPIN")) {
      (void)post_message(four_char_code("SPIN"));
      return;
    }
    Looper::message_received(message);
  }
};

// Opens the form on the application's platform.
Messenger open_form() {
  auto window = std::make_unique<FormWindow>();
  window->show();
  return *Looper::run(std::move(window));
}

TEST(DriverTest, InputTakesTheWayOfRealInput) {
  // What is tested: The driver over an application with a form: the
  // window by title; queries by name, label, path and type; a click on
  // OK, on the check box and on a disabled button; typing into the text
  // field; Tab.
  // Success criteria: find, find_by_label and find_by_path find the OK button,
  // at its frame in window coordinates (box at 10, 10 plus button at 10,
  // 10); find_all finds both buttons. The click on OK makes the label count
  // 1 (the button's message reached the window); the check box is on; the
  // disabled button changes nothing. Typed "Grüße" is the text field's
  // text, and it has the focus; Tab moves the focus away from it.
  // Why it matters: Applications test their windows with the input of
  // users (specification 20.4, rules T2 and T3).
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-driver-test");
  Driver driver(app);
  ASSERT_TRUE(driver.init_check().has_value());
  const Messenger form = open_form();

  // When
  const WindowRef window = driver.window("Form");
  const ViewRef ok = window.find<widgets::Button>("ok");
  const ViewRef by_label = window.find_by_label("OK");
  const ViewRef by_path = window.find_by_path("box/ok");
  const std::vector<ViewRef> buttons = window.find_all<widgets::Button>();
  const std::optional<gfx::Rect> frame = ok.frame();
  ASSERT_TRUE(driver.click(ok).has_value());
  ASSERT_TRUE(
      driver.click(window.find<widgets::CheckBox>("autosave")).has_value());
  ASSERT_TRUE(driver.click(window.find("off")).has_value());
  const ViewRef name = window.find<widgets::TextField>("name");
  ASSERT_TRUE(driver.type(name, "Grüße").has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::string typed = name.text();
  const bool name_focus =
      window.find_if([](View& view) { return view.is_focus(); }).is_valid();
  ASSERT_TRUE(driver.key(keys::tab).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::string count = window.find("count").text();
  const std::optional<std::int32_t> autosave = window.find("autosave").value();
  const ViewRef focus_after_tab =
      window.find_if([](View& view) { return view.is_focus(); });
  (void)form.send_message(msg_quit_requested);
  (void)form.wait_for_looper_quit(5s);
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_TRUE(ok.is_valid());
  EXPECT_TRUE(by_label.is_valid());
  EXPECT_TRUE(by_path.is_valid());
  EXPECT_EQ(buttons.size(), 2U);
  ASSERT_TRUE(frame.has_value());
  // ASSERT_TRUE checked it above.
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  EXPECT_EQ(*frame, (gfx::Rect{20, 20, 100, 45}));
  EXPECT_EQ(count, "1");
  EXPECT_EQ(autosave, 1);
  EXPECT_EQ(typed, "Grüße");
  EXPECT_TRUE(name_focus);
  EXPECT_NE(focus_after_tab.name(), "name");
}

TEST(DriverTest, IdleWaitsForTimersAndReportsWhatIsBusy) {
  // What is tested: wait_for_idle() with a looper that keeps posting to
  // itself, and with a timer of the test clock 100 ms ahead that sends
  // the form a click message; advance() by 100 ms.
  // Success criteria: With the busy looper wait_for_idle() times out, and
  // the report names the looper "busy" and its message SPIN. The timer
  // ahead does not keep the application busy, and its message has not
  // arrived; after advance() it has (the label counts 1).
  // Why it matters: Tests wait for the application instead of sleeping,
  // and time moves only when the test says (rules T1 and T3).
  //
  // Given
  TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-driver-idle-test");
  Driver driver(app);
  const Messenger form = open_form();
  const Messenger busy = *Looper::run(std::make_unique<BusyLooper>());

  // When
  ASSERT_TRUE(busy.send_message(four_char_code("SPIN")).has_value());
  const auto busy_idle = driver.wait_for_idle(50ms);
  (void)busy.send_message(msg_quit_requested);
  (void)busy.wait_for_looper_quit(5s);
  (void)environment.clock().schedule(environment.clock().now() + 100ms, [form] {
    (void)form.send_message(msg_ok);
  });
  const auto ahead_idle = driver.wait_for_idle();
  const std::string before = driver.window("Form").find("count").text();
  const auto advanced = driver.advance(100ms);
  const std::string after = driver.window("Form").find("count").text();
  (void)form.send_message(msg_quit_requested);
  (void)form.wait_for_looper_quit(5s);
  text::TextSystem::set_default(nullptr);

  // Then
  ASSERT_FALSE(busy_idle.has_value());
  EXPECT_EQ(busy_idle.error().code, ErrorCode::timed_out);
  EXPECT_NE(busy_idle.error().message.find("\"busy\""), std::string::npos)
      << busy_idle.error().message;
  EXPECT_NE(busy_idle.error().message.find("SPIN"), std::string::npos);
  EXPECT_TRUE(ahead_idle.has_value());
  EXPECT_EQ(before, "0");
  EXPECT_TRUE(advanced.has_value());
  EXPECT_EQ(after, "1");
}

TEST(DriverTest, GoneViewsAndWindowsAnswerWithNothing) {
  // What is tested: A view found, then removed from its window; the
  // window, then closed; a driver for an application that has another
  // platform.
  // Success criteria: The removed view no longer exists: no value, no
  // frame, no text, and a click on it is not_found. The closed window is
  // invalid and has no title. The driver of the other application says
  // invalid_argument.
  // Why it matters: A test must not reach into views that are gone; the
  // queries run on the window's thread and check first.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  std::optional<Error> other_error;
  {
    Application other("application/x-vnd.ngui-driver-other");
    ASSERT_TRUE(
        other.use_platform(std::make_unique<FakePlatform>()).has_value());
    const Driver other_driver(other);
    if (auto check = other_driver.init_check(); !check.has_value()) {
      other_error = check.error();
    }
  }
  Application app("application/x-vnd.ngui-driver-gone-test");
  Driver driver(app);
  const Messenger form = open_form();
  const WindowRef window = driver.window("Form");
  const ViewRef name = window.find("name");
  const bool existed = name.exists();

  // When
  ASSERT_TRUE(form.send_message(msg_remove_name).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const bool exists = name.exists();
  const auto click = driver.click(name);
  ASSERT_TRUE(form.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(form.wait_for_looper_quit(5s).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(existed);
  EXPECT_FALSE(exists);
  EXPECT_FALSE(name.value().has_value());
  EXPECT_FALSE(name.frame().has_value());
  EXPECT_EQ(name.text(), "");
  ASSERT_FALSE(click.has_value());
  EXPECT_EQ(click.error().code, ErrorCode::not_found);
  EXPECT_FALSE(window.is_valid());
  EXPECT_EQ(window.title(), "");
  ASSERT_TRUE(other_error.has_value());
  // ASSERT_TRUE checked it above.
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  EXPECT_EQ(other_error->code, ErrorCode::invalid_argument);
}

}  // namespace
