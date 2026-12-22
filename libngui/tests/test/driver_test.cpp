/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fake_platform.hpp"
#include "support/fixed_text_system.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/message_filter.hpp>
#include <libngui/messenger.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/group_box.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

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
// A window that takes 200 ms to go: its destructor waits before
// Window's takes it out of the application.
class SlowToGoWindow : public Window {
 public:
  SlowToGoWindow() : Window({100, 100, 300, 200}, "Slow", WindowLook::titled) {}
  ~SlowToGoWindow() override { std::this_thread::sleep_for(200ms); }

  SlowToGoWindow(const SlowToGoWindow&) = delete;
  SlowToGoWindow& operator=(const SlowToGoWindow&) = delete;
  SlowToGoWindow(SlowToGoWindow&&) = delete;
  SlowToGoWindow& operator=(SlowToGoWindow&&) = delete;
};

// A window that quits as a key or a mouse button goes down, as an alert
// does on Escape or a button that acts on the press.
class QuitOnPressWindow : public Window {
 public:
  QuitOnPressWindow()
      : Window({100, 100, 300, 200}, "Press", WindowLook::titled) {
    for (const std::uint32_t press : {msg_key_down, msg_mouse_down}) {
      add_common_filter(std::make_unique<MessageFilter>(
          press, [this](Message*, Handler**, MessageFilter*) {
            (void)post_message(msg_quit_requested);
            return FilterResult::skip;
          }));
    }
  }
};

// The test environment's clock, which holds the test's thread at its
// \a at-th look at the time until \a window is gone. The driver looks at
// the time once for each event it makes; held before the event that
// follows the press, it sends that event after the window has closed, as
// a user's release can come after the press closed the window.
class HoldingClock final : public Clock {
 public:
  explicit HoldingClock(Clock& clock) : clock_(clock) {}

  // Holds the calling thread at its \a at-th look from now on.
  void hold_at(int at, Messenger window) {
    thread_ = std::this_thread::get_id();
    looks_ = 0;
    at_ = at;
    window_ = std::move(window);
    held_ = false;
  }

  // Whether the hold came and saw the window gone.
  [[nodiscard]] bool held() const { return held_; }

  [[nodiscard]] Time now() const override {
    if (std::this_thread::get_id() == thread_ && ++looks_ == at_) {
      for (int i = 0; i < 500 && window_.is_valid(); i++) {
        std::this_thread::sleep_for(10ms);
      }
      held_ = !window_.is_valid();
    }
    return clock_.now();
  }

  TimerId schedule(Time when, std::function<void()> action) override {
    return clock_.schedule(when, std::move(action));
  }

  bool cancel(TimerId timer) override { return clock_.cancel(timer); }

  [[nodiscard]] std::optional<Time> next_timer() const override {
    return clock_.next_timer();
  }

 private:
  Clock& clock_;
  std::thread::id thread_;
  mutable int looks_ = 0;
  int at_ = 0;
  Messenger window_;
  mutable bool held_ = false;
};

Messenger open_quit_on_press() {
  auto window = std::make_unique<QuitOnPressWindow>();
  window->show();
  return *Looper::run(std::move(window));
}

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
  EXPECT_TRUE(form.wait_for_looper_quit(5s).has_value());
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
  EXPECT_TRUE(busy.wait_for_looper_quit(5s).has_value());
  (void)environment.clock().schedule(environment.clock().now() + 100ms, [form] {
    (void)form.send_message(msg_ok);
  });
  const auto ahead_idle = driver.wait_for_idle();
  const std::string before = driver.window("Form").find("count").text();
  const auto advanced = driver.advance(100ms);
  const std::string after = driver.window("Form").find("count").text();
  (void)form.send_message(msg_quit_requested);
  EXPECT_TRUE(form.wait_for_looper_quit(5s).has_value());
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

TEST(DriverTest, IdleWaitsUntilAQuitWindowIsGone) {
  // What is tested: A shown window whose destructor takes 200 ms is asked
  // to quit (without waiting for it); then wait_for_idle().
  // Success criteria: wait_for_idle() succeeds, and afterwards the
  // window is gone: driver.window("Slow") is invalid.
  // Why it matters: The looper's queue closes when its loop ends, before
  // the window is destroyed; wait_for_idle() took the closed queue as
  // idle and returned while the window was still there, so a test that
  // looked for the next window found the old one.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-driver-quit-test");
  Driver driver(app);
  auto slow = std::make_unique<SlowToGoWindow>();
  slow->show();
  const Messenger window = *Looper::run(std::move(slow));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const bool shown = driver.window("Slow").is_valid();

  // When
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  const auto idle = driver.wait_for_idle();
  const bool left = driver.window("Slow").is_valid();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(shown);
  EXPECT_TRUE(idle.has_value());
  EXPECT_FALSE(left);
}

TEST(DriverTest, AWindowThatNeverRunsDoesNotHoldUpTheWait) {
  // What is tested: A window made and shown but never run (its looper
  // has no thread), next to a running form; then wait_for_idle() with a
  // timeout of 1 s.
  // Success criteria: wait_for_idle() succeeds.
  // Why it matters: Nothing ever handles the messages of a looper that
  // does not run; counting them as work to wait for made every later
  // wait of the test run into its timeout.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-driver-unrun-test");
  Driver driver(app);
  const Messenger form = open_form();
  Window unrun({100, 100, 300, 200}, "Unrun", WindowLook::titled);
  unrun.show();

  // When
  const auto idle = driver.wait_for_idle(1s);
  (void)form.send_message(msg_quit_requested);
  EXPECT_TRUE(form.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(idle.has_value()) << idle.error().message;
}

TEST(DriverTest, APressThatClosesTheWindowIsNoError) {
  // What is tested: key(), click_at() and drag() on a window that quits
  // when the key or the mouse button goes down; the clock holds the
  // driver before the event after the press until the window is gone.
  // Success criteria: All three succeed, the clock saw the window gone
  // each time, and no window "Press" is left.
  // Why it matters: An alert closes on Escape, some buttons act on the
  // press. The release then has no window to go to, as on a window
  // system; the driver reported "the looper has quit" for input that did
  // what it should, so tests failed at random under load, and it sent the
  // release through the platform window, which the closed window may
  // already have destroyed.
  //
  // Given
  TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  HoldingClock clock(environment.clock());
  Clock::set_default(&clock);
  Application app("application/x-vnd.ngui-driver-press-test");
  Driver driver(app);

  // When
  Messenger window = open_quit_on_press();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  clock.hold_at(2, window);  // the key's down, then its up
  const auto key = driver.key(keys::escape);
  const bool key_held = clock.held();

  window = open_quit_on_press();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  WindowRef ref = driver.window("Press");
  clock.hold_at(3, window);  // the move there, the down, then the up
  const auto click = Driver::click_at(ref, {50, 50});
  const bool click_held = clock.held();

  window = open_quit_on_press();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  ref = driver.window("Press");
  clock.hold_at(3, window);  // the move there, the down, then the moves
  const auto drag = Driver::drag(ref, {20, 20}, {80, 80});
  const bool drag_held = clock.held();

  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const bool left = driver.window("Press").is_valid();
  Clock::set_default(&environment.clock());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(key.has_value()) << key.error().message;
  EXPECT_TRUE(key_held);
  EXPECT_TRUE(click.has_value()) << click.error().message;
  EXPECT_TRUE(click_held);
  EXPECT_TRUE(drag.has_value()) << drag.error().message;
  EXPECT_TRUE(drag_held);
  EXPECT_FALSE(left);
}

TEST(DriverTest, GoneViewsAndWindowsAnswerWithNothing) {
  // What is tested: A view found, then removed from its window; the
  // window, then closed; a driver for an application that has another
  // platform.
  // Success criteria: The removed view no longer exists: no value, no
  // frame, no text, and a click, a scroll or typing on it is not_found.
  // The closed window is invalid and has no title; nothing is found in
  // it, nothing runs on its views, and a click into it is not_found. The driver
  // of the other application says invalid_argument. Why it matters: A test must
  // not reach into views that are gone; the queries run on the window's thread
  // and check first.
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
  const auto scrolled = driver.scroll(name, 0, 1);
  const auto typed = driver.type(name, "x");
  ASSERT_TRUE(form.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(form.wait_for_looper_quit(5s).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::vector<ViewRef> all_after = window.find_all<View>();
  const ViewRef any_after = window.find_if([](View&) { return true; });
  const auto ran_after = name.run([](View&) {});
  const auto clicked_after = Driver::click_at(window, {1, 1});
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(existed);
  EXPECT_FALSE(exists);
  EXPECT_FALSE(name.value().has_value());
  EXPECT_FALSE(name.frame().has_value());
  EXPECT_EQ(name.text(), "");
  ASSERT_FALSE(click.has_value());
  EXPECT_EQ(click.error().code, ErrorCode::not_found);
  EXPECT_EQ(scrolled.error().code, ErrorCode::not_found);
  EXPECT_EQ(typed.error().code, ErrorCode::not_found);
  EXPECT_TRUE(all_after.empty());
  EXPECT_FALSE(any_after.is_valid());
  EXPECT_EQ(ran_after.error().code, ErrorCode::not_found);
  EXPECT_EQ(clicked_after.error().code, ErrorCode::not_found);
  EXPECT_FALSE(window.is_valid());
  EXPECT_EQ(window.title(), "");
  ASSERT_TRUE(other_error.has_value());
  // ASSERT_TRUE checked it above.
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  EXPECT_EQ(other_error->code, ErrorCode::invalid_argument);
}

TEST(DriverTest, AnApplicationThatCannotRunIsReported) {
  // What is tested: A driver for an application whose signature is no
  // application MIME type: its Application::init_check() fails, and its
  // run() would return at once.
  // Success criteria: The driver's init_check() is the application's error
  // (invalid_argument, naming the signature), and so are wait_for_idle()
  // and advance(); the driver has no windows.
  // Why it matters: A start that failed is reported where it happened. A
  // test would otherwise go on with an application that does not run and
  // fail later, at a wait or a query, with a report that names another
  // cause.
  //
  // Given
  const TestEnvironment environment;
  Application app("no signature");
  ASSERT_FALSE(app.init_check().has_value());

  // When
  Driver driver(app);
  const auto check = driver.init_check();
  const auto idle = driver.wait_for_idle(10ms);
  const auto advanced = driver.advance(10ms);
  const std::vector<WindowRef> windows = driver.windows();

  // Then
  ASSERT_FALSE(check.has_value());
  EXPECT_EQ(check.error().code, ErrorCode::invalid_argument);
  EXPECT_NE(check.error().message.find("no signature"), std::string::npos)
      << check.error().message;
  ASSERT_FALSE(idle.has_value());
  EXPECT_EQ(idle.error().message, check.error().message);
  ASSERT_FALSE(advanced.has_value());
  EXPECT_EQ(advanced.error().message, check.error().message);
  EXPECT_TRUE(windows.empty());
}

TEST(DriverTest, QueriesOfNothingAnswerWithNothing) {
  // What is tested: A ViewRef and a WindowRef that refer to nothing, and
  // a driver of an application with another platform: its waits, window
  // queries, input and advance() without the test clock.
  // Success criteria: The empty references answer with nothing: invalid,
  // no name, focus, label, text, value, frame (0, 0, 0, 0) or title,
  // no views found, an empty accessibility tree; run() is not_found. The
  // driver without platform says invalid_argument for wait_for_idle()
  // and advance(), has no windows, and input is not_found.
  // Why it matters: A query that found nothing must be safe to use, so
  // that a test fails at its assertion and not with a crash.
  //
  // Given
  const ViewRef nothing;
  const WindowRef no_window;
  Application other("application/x-vnd.ngui-driver-nothing");
  ASSERT_TRUE(other.use_platform(std::make_unique<FakePlatform>()).has_value());
  Driver driver(other);

  // When
  const auto ran = nothing.run([](View&) {});
  const auto idle = driver.wait_for_idle(10ms);
  const auto advanced = driver.advance(10ms);
  const std::vector<WindowRef> windows = driver.windows();
  const WindowRef form = driver.window("Form");
  const auto key = driver.key('a');
  const auto typed = driver.type("a");
  const auto clicked = Driver::click_at(no_window, {1, 1});
  const auto dragged = Driver::drag(no_window, {1, 1}, {5, 5});
  const auto scrolled = driver.scroll(nothing, 0, 1);

  // Then
  EXPECT_FALSE(nothing.is_valid());
  EXPECT_FALSE(nothing.exists());
  EXPECT_EQ(nothing.name(), "");
  EXPECT_FALSE(nothing.has_focus());
  EXPECT_EQ(nothing.label(), "");
  EXPECT_EQ(nothing.text(), "");
  EXPECT_FALSE(nothing.value().has_value());
  ASSERT_FALSE(ran.has_value());
  EXPECT_EQ(ran.error().code, ErrorCode::not_found);
  EXPECT_FALSE(no_window.is_valid());
  EXPECT_EQ(no_window.title(), "");
  EXPECT_EQ(no_window.frame(), (gfx::Rect{0, 0, 0, 0}));
  EXPECT_FALSE(no_window.find("ok").is_valid());
  EXPECT_TRUE(no_window.find_all<widgets::Button>().empty());
  EXPECT_FALSE(no_window.find_by_path("box/ok").is_valid());
  EXPECT_TRUE(no_window.accessible_tree().nodes.empty());
  ASSERT_FALSE(idle.has_value());
  EXPECT_EQ(idle.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(advanced.has_value());
  EXPECT_EQ(advanced.error().code, ErrorCode::invalid_argument);
  EXPECT_TRUE(windows.empty());
  EXPECT_FALSE(form.is_valid());
  EXPECT_EQ(key.error().code, ErrorCode::not_found);
  EXPECT_EQ(typed.error().code, ErrorCode::not_found);
  EXPECT_EQ(clicked.error().code, ErrorCode::not_found);
  EXPECT_EQ(dragged.error().code, ErrorCode::not_found);
  EXPECT_FALSE(scrolled.has_value());
}

// A view that keeps the wheel deltas it gets.
class WheelView : public View {
 public:
  WheelView() : View(gfx::Rect{0, 0, 100, 100}, "wheel") {}

  void message_received(Message* message) override {
    if (message->what == msg_mouse_wheel_changed) {
      dy += message->get_float("be:wheel_delta_y", 0);
    }
    View::message_received(message);
  }

  float dy = 0;
};

TEST(DriverTest, LabelsPathsDragsAndTheWheel) {
  // What is tested: On the form: label() and text() of a button and of a
  // group box, text() of a text view; find_by_label() of a label's text;
  // find_by_path() of a missing child, a missing top view and an empty
  // path; has_focus() of the focus and of the text field after a click
  // into it; the accessibility tree; click_at() and drag() (with no
  // steps) on the OK button; scroll() over a view of a second window.
  // Success criteria: A button's label and text are "OK"; a group box has
  // neither; a text view's text is its text. find_by_label("0") finds
  // the count label. Missing paths find nothing. The focus is the text
  // view inside the clicked field, not the field. The tree has nodes.
  // click_at() and the drag that ends on the button each count once (2).
  // The view under the mouse gets the wheel's 3.
  // Why it matters: Tests find views as users see them and use every
  // kind of pointer input.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-driver-more-test");
  Driver driver(app);
  const Messenger form = open_form();
  auto wheel_window = std::make_unique<Window>(gfx::Rect{500, 100, 700, 300},
                                               "Wheel", WindowLook::titled);
  auto* wheel = dynamic_cast<WheelView*>(
      wheel_window->add_child(std::make_unique<WheelView>()));
  auto text_view = std::make_unique<widgets::TextView>(
      gfx::Rect{0, 100, 100, 150}, "notes", gfx::Rect{0, 0, 100, 50});
  text_view->set_text("Notes");
  wheel_window->add_child(std::move(text_view));
  wheel_window->show();
  const Messenger wheel_messenger = *Looper::run(std::move(wheel_window));
  const WindowRef window = driver.window("Form");
  const WindowRef wheel_ref = driver.window("Wheel");

  // When
  const ViewRef ok = window.find("ok");
  const ViewRef box = window.find("box");
  const ViewRef counter = window.find_by_label("0");
  const ViewRef missing_child = window.find_by_path("box/nothing");
  const ViewRef missing_top = window.find_by_path("nothing/ok");
  const ViewRef empty_path = window.find_by_path("");
  const ViewRef name = window.find("name");
  ASSERT_TRUE(driver.click(name).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const bool focus =
      window.find_if([](View& view) { return view.is_focus(); }).has_focus();
  const bool field_focus = name.has_focus();
  const std::string ok_label = ok.label();
  const std::string ok_text = ok.text();
  const std::string box_label = box.label();
  const std::string box_text = box.text();
  const std::string counter_name = counter.name();
  const std::size_t nodes = window.accessible_tree().nodes.size();
  ASSERT_TRUE(Driver::click_at(window, {60, 32}).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  ASSERT_TRUE(Driver::drag(window, {30, 30}, {50, 30}, 0).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::string count = window.find("count").text();
  ASSERT_TRUE(driver.scroll(wheel_ref.find("wheel"), 0, 3).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const float dy = wheel_ref.find("wheel")
                       .with<WheelView>([](WheelView& view) { return view.dy; })
                       .value_or(0);
  const std::string notes = wheel_ref.find("notes").text();
  (void)wheel_messenger.send_message(msg_quit_requested);
  EXPECT_TRUE(wheel_messenger.wait_for_looper_quit(5s).has_value());
  (void)form.send_message(msg_quit_requested);
  EXPECT_TRUE(form.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(ok_label, "OK");
  EXPECT_EQ(ok_text, "OK");
  EXPECT_EQ(box_label, "");
  EXPECT_EQ(box_text, "");
  EXPECT_EQ(counter_name, "count");
  EXPECT_FALSE(missing_child.is_valid());
  EXPECT_FALSE(missing_top.is_valid());
  EXPECT_FALSE(empty_path.is_valid());
  EXPECT_TRUE(focus);
  EXPECT_FALSE(field_focus);
  EXPECT_GT(nodes, 1U);
  EXPECT_EQ(count, "2");
  EXPECT_EQ(dy, 3);
  EXPECT_EQ(notes, "Notes");
  EXPECT_NE(wheel, nullptr);
}

// A looper that blocks on its first message until released.
class BlockedLooper : public Looper {
 public:
  explicit BlockedLooper(std::shared_future<void> release)
      : Looper("blocked"), release_(std::move(release)) {}

  void message_received(Message* message) override {
    if (message->what == four_char_code("WAIT")) {
      release_.wait();
      return;
    }
    Looper::message_received(message);
  }

 private:
  std::shared_future<void> release_;
};

TEST(DriverTest, TheReportNamesQueuedMessagesAndDueTimers) {
  // What is tested: wait_for_idle() while a looper is blocked in a
  // message with ten more queued (codes that are no characters), and
  // while a timer of the test clock is due but not run.
  // Success criteria: Both time out. The first report names the looper,
  // the message it handles ("WAIT") and the ten queued, the first eight
  // with "?" for bytes that are no characters, then "..."; the second
  // says that a timer is due.
  // Why it matters: When a test hangs, the report must say which looper
  // and which messages keep the application busy.
  //
  // Given
  TestEnvironment environment;
  Application app("application/x-vnd.ngui-driver-report-test");
  Driver driver(app);
  std::promise<void> release;
  const Messenger blocked = *Looper::run(
      std::make_unique<BlockedLooper>(release.get_future().share()));

  // When
  ASSERT_TRUE(blocked.send_message(four_char_code("WAIT")).has_value());
  for (int i = 0; i < 10; i++) {
    ASSERT_TRUE(blocked.send_message(0x01020304U).has_value());
  }
  const auto busy = driver.wait_for_idle(50ms);
  release.set_value();
  (void)blocked.send_message(msg_quit_requested);
  EXPECT_TRUE(blocked.wait_for_looper_quit(5s).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  (void)environment.clock().schedule(environment.clock().now(), [] {});
  const auto due = driver.wait_for_idle(50ms);

  // Then
  ASSERT_FALSE(busy.has_value());
  const std::string& report = busy.error().message;
  EXPECT_NE(report.find("looper \"blocked\": handling WAIT; 10 queued (????"),
            std::string::npos)
      << report;
  EXPECT_NE(report.find(", ...)"), std::string::npos) << report;
  ASSERT_FALSE(due.has_value());
  EXPECT_NE(due.error().message.find("a timer is due at"), std::string::npos)
      << due.error().message;
}

}  // namespace
