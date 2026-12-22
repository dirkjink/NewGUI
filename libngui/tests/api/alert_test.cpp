/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fake_platform.hpp"
#include "support/fixed_text_system.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/invoker.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/alert.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_ask = four_char_code("ASK ");
constexpr std::uint32_t msg_answered = four_char_code("ANSW");

// An alert that answers msg_ask with its size, its buttons' frames (in the
// window), which one is the default and its text view's state.
class AskableAlert : public widgets::Alert {
 public:
  using widgets::Alert::Alert;

  void message_received(Message* message) override {
    if (message->what != msg_ask) {
      widgets::Alert::message_received(message);
      return;
    }
    Message reply(msg_ask);
    (void)reply.add_rect("frame", frame());
    for (std::int32_t i = 0; i < count_buttons(); i++) {
      widgets::Button* button = button_at(i);
      const gfx::Point origin = button->convert_to_window(gfx::Point{0, 0});
      (void)reply.add_rect(
          "button", {origin.x, origin.y, origin.x + button->bounds().width(),
                     origin.y + button->bounds().height()});
      if (default_button() == button) {
        (void)reply.add_int32("default", i);
      }
    }
    (void)reply.add_bool("editable", text_view()->is_editable());
    (void)reply.add_string("text", text_view()->text());
    (void)message->send_reply(reply);
  }
};

// What an AskableAlert answers.
struct AlertState {
  gfx::Rect frame{};
  std::vector<gfx::Rect> buttons;
  std::int32_t default_button = -1;
  bool editable = true;
  std::string text;
};

AlertState ask(const Messenger& alert) {
  Message reply;
  (void)alert.send_message(Message(msg_ask), &reply);
  AlertState state;
  state.frame = reply.get_rect("frame", {});
  for (std::int32_t i = 0; auto button = reply.find_rect("button", i); i++) {
    state.buttons.push_back(*button);
  }
  state.default_button = reply.get_int32("default", -1);
  state.editable = reply.get_bool("editable", true);
  state.text = reply.get_string("text", "");
  return state;
}

void key_event(const Messenger& window, std::string_view bytes) {
  Message message(msg_key_down);
  (void)message.add_string("bytes", bytes);
  (void)window.send_message(message);
}

TEST(AlertTest, ButtonsSitAtTheBottomRightAsInHaiku) {
  // What is tested: With the fixed text system (plain font 12, 7 px per
  // byte): alerts with "Cancel" and "OK", shown by go(): with buttons as
  // usual, as wide as the widest, and with offset spacing; an alert
  // without buttons.
  // Success criteria: As usual, a button is at least 55 × 12 / 11
  // pixels wide; from the widest, both are equally wide; with offset
  // spacing the first is at least 62 × 12 / 11 pixels apart from the
  // second. The buttons share a line, the last is the default button,
  // and the window is at least 310 (offset: 335) × 12 / 11 pixels wide.
  // The text is shown, not editable. Without buttons go() fails. Of the
  // three modal alerts, the one shown last takes the keys (Enter) first.
  // Why it matters: Alerts look and behave as Haiku's, whose
  // applications are ported.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  const float factor = 12.0F / 11.0F;
  const auto go = [](ButtonWidth width, widgets::ButtonSpacing spacing) {
    auto alert = std::make_unique<AskableAlert>(
        "Title", "Something happened.", "Cancel", "OK", "", width, spacing,
        widgets::AlertType::warning);
    return *widgets::Alert::go(std::move(alert), [](std::int32_t) {});
  };

  // When
  const Messenger usual =
      go(ButtonWidth::as_usual, widgets::ButtonSpacing::even);
  const AlertState usual_state = ask(usual);
  const Messenger widest =
      go(ButtonWidth::from_widest, widgets::ButtonSpacing::even);
  const AlertState widest_state = ask(widest);
  const Messenger offset =
      go(ButtonWidth::from_label, widgets::ButtonSpacing::offset);
  const AlertState offset_state = ask(offset);
  const auto empty = widgets::Alert::go(std::make_unique<widgets::Alert>(),
                                        [](std::int32_t) {});

  // Then
  ASSERT_EQ(usual_state.buttons.size(), 2U);
  EXPECT_GE(usual_state.buttons[1].width(), 55 * factor);
  // on one line (the default button is bigger, as in Haiku)
  EXPECT_EQ(usual_state.buttons[0].y0 + (usual_state.buttons[0].height() / 2),
            usual_state.buttons[1].y0 + (usual_state.buttons[1].height() / 2));
  EXPECT_LT(usual_state.buttons[0].x1, usual_state.buttons[1].x0);
  EXPECT_GT(usual_state.buttons[1].x1, usual_state.frame.width() - 20);
  EXPECT_GT(usual_state.buttons[1].y1, usual_state.frame.height() - 20);
  EXPECT_EQ(usual_state.default_button, 1);
  EXPECT_GE(usual_state.frame.width(), 310 * factor);
  EXPECT_EQ(usual_state.text, "Something happened.");
  EXPECT_FALSE(usual_state.editable);
  ASSERT_EQ(widest_state.buttons.size(), 2U);
  EXPECT_EQ(widest_state.buttons[0].width(), widest_state.buttons[1].width());
  ASSERT_EQ(offset_state.buttons.size(), 2U);
  EXPECT_GE(offset_state.buttons[1].x0 - offset_state.buttons[0].x1,
            62 * factor);
  EXPECT_GE(offset_state.frame.width(), 335 * factor);
  ASSERT_FALSE(empty.has_value());
  EXPECT_EQ(empty.error().code, ErrorCode::invalid_argument);

  // the alert shown last has the input: closed in the other order
  for (const Messenger& alert : {offset, widest, usual}) {
    key_event(alert, "\n");
    EXPECT_TRUE(alert.wait_for_looper_quit(5s).has_value());
  }
  text::TextSystem::set_default(nullptr);
}

// A looper that keeps the "which" of the msg_answered messages it gets.
class AnswerLooper : public Looper {
 public:
  explicit AnswerLooper(std::shared_ptr<std::vector<std::int32_t>> answers)
      : Looper("answers"), answers_(std::move(answers)) {}

  void message_received(Message* message) override {
    if (message->what == msg_answered) {
      answers_->push_back(message->get_int32("which", -1));
      return;
    }
    if (message->what == msg_ask) {
      Message reply(msg_ask);
      for (const std::int32_t answer : *answers_) {
        (void)reply.add_int32("which", answer);
      }
      (void)message->send_reply(reply);
      return;
    }
    Looper::message_received(message);
  }

 private:
  std::shared_ptr<std::vector<std::int32_t>> answers_;
};

TEST(AlertTest, AButtonAnswersAndCloses) {
  // What is tested: An alert "Cancel", "OK" whose Cancel has Escape as
  // shortcut, shown with an invoker to a looper: Escape pressed. A second
  // one: Enter pressed. A third, shown with a callback: its "OK" clicked
  // (the button invoked by its key, Space, as the shortcut filter does)
  // twice before it quits.
  // Success criteria: Escape presses Cancel: the invoker's message
  // arrives with "which" 0 and the alert quits. Enter presses the default
  // button, OK: "which" 1. The callback gets 1, once.
  // Why it matters: go() is asynchronous (NewGUI's decision): the answer
  // arrives as a message or through a callback, never by blocking.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  auto answers = std::make_shared<std::vector<std::int32_t>>();
  const Messenger looper =
      *Looper::run(std::make_unique<AnswerLooper>(answers));
  const auto alert = [] {
    auto made =
        std::make_unique<widgets::Alert>("Title", "Sure?", "Cancel", "OK");
    made->set_shortcut(0, keys::escape);
    return made;
  };
  std::mutex lock;
  std::vector<std::int32_t> called;

  // When
  const Messenger first = *widgets::Alert::go(
      alert(), std::make_unique<Invoker>(
                   std::make_unique<Message>(msg_answered), looper));
  key_event(first, std::string(1, keys::escape));
  const bool first_quit = first.wait_for_looper_quit(5s).has_value();
  const Messenger second = *widgets::Alert::go(
      alert(), std::make_unique<Invoker>(
                   std::make_unique<Message>(msg_answered), looper));
  key_event(second, "\n");
  const bool second_quit = second.wait_for_looper_quit(5s).has_value();
  const Messenger third = *widgets::Alert::go(alert(), [&](std::int32_t which) {
    const std::scoped_lock guard(lock);
    called.push_back(which);
  });
  key_event(third, "\n");
  key_event(third, "\n");
  const bool third_quit = third.wait_for_looper_quit(5s).has_value();
  Message reply;
  (void)looper.send_message(Message(msg_ask), &reply);

  // Then
  EXPECT_TRUE(first_quit);
  EXPECT_TRUE(second_quit);
  EXPECT_TRUE(third_quit);
  EXPECT_EQ(reply.get_int32("which", -1), 0);
  auto second_which = reply.find_int32("which", 1);
  ASSERT_TRUE(second_which.has_value());
  EXPECT_EQ(*second_which, 1);
  {
    const std::scoped_lock guard(lock);
    EXPECT_EQ(called, (std::vector<std::int32_t>{1}));
  }

  (void)looper.send_message(msg_quit_requested);
  EXPECT_TRUE(looper.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);
}

// A view that counts the mouse buttons pressed on it.
class ClickView : public View {
 public:
  explicit ClickView(std::shared_ptr<std::atomic<int>> clicks)
      : View({0, 0, 200, 100}, "clicks", follow_all, {}),
        clicks_(std::move(clicks)) {}

  void mouse_down(gfx::Point /*where*/) override { (*clicks_)++; }

 private:
  std::shared_ptr<std::atomic<int>> clicks_;
};

// A modal window that shows and hides itself on msg_show_modal and
// msg_hide_modal, on its own thread.
constexpr std::uint32_t msg_show_modal = four_char_code("SHOW");
constexpr std::uint32_t msg_hide_modal = four_char_code("HIDE");

class ModalWindow : public Window {
 public:
  ModalWindow()
      : Window({0, 0, 50, 50}, "modal", WindowLook::bordered,
               WindowFeel::modal_app) {}

  void message_received(Message* message) override {
    if (message->what == msg_show_modal) {
      show();
    } else if (message->what == msg_hide_modal) {
      hide();
    } else {
      Window::message_received(message);
      return;
    }
    (void)message->send_reply(Message(msg_reply));
  }
};

TEST(AlertTest, AModalWindowTakesTheInputOfTheOthers) {
  // What is tested: A running window with a view that counts clicks; a
  // click; a window with WindowFeel::modal_app shown, a click on the
  // first; the modal window hidden, a click.
  // Success criteria: While the modal window is shown, the other window
  // gets no click; before and after, it does.
  // Why it matters: An alert must be answered before the application
  // goes on (Haiku's B_MODAL_APP_WINDOW_FEEL).
  //
  // Given
  auto clicks = std::make_shared<std::atomic<int>>(0);
  auto owned = std::make_unique<Window>(gfx::Rect{0, 0, 200, 100}, "normal");
  owned->add_child(std::make_unique<ClickView>(clicks));
  const Messenger normal = *Looper::run(std::move(owned));
  const Messenger modal = *Looper::run(std::make_unique<ModalWindow>());
  const auto click = [&] {
    for (const std::uint32_t what : {msg_mouse_down, msg_mouse_up}) {
      Message message(what);
      (void)message.add_point("where", {10, 10});
      (void)message.add_int32("buttons", what == msg_mouse_down ? 1 : 0);
      (void)normal.send_message(message);
    }
    // a round trip, so that the clicks are dispatched
    Message reply;
    (void)normal.send_message(Message(msg_ask), &reply);
  };
  const auto tell = [&](std::uint32_t what) {
    Message reply;
    (void)modal.send_message(Message(what), &reply);
  };

  // When
  click();
  const int before = *clicks;
  tell(msg_show_modal);
  click();
  const int while_modal = *clicks;
  tell(msg_hide_modal);
  click();
  const int after = *clicks;

  // Then
  EXPECT_EQ(before, 1);
  EXPECT_EQ(while_modal, 1);
  EXPECT_EQ(after, 2);

  (void)modal.send_message(msg_quit_requested);
  EXPECT_TRUE(modal.wait_for_looper_quit(5s).has_value());
  (void)normal.send_message(msg_quit_requested);
  EXPECT_TRUE(normal.wait_for_looper_quit(5s).has_value());
}

// A running application on the fake platform with the screens \a screens.
class RunningScreens {
 public:
  explicit RunningScreens(std::vector<platform::extension::DisplayInfo> screens)
      : app_("application/x-vnd.ngui-alert-test") {
    app_.set_pulse_rate(Clock::Time::zero());
    auto platform = std::make_unique<test::FakePlatform>();
    platform->screens = std::move(screens);
    EXPECT_TRUE(app_.use_platform(std::move(platform)).has_value());
    runner_ = std::thread([this] { (void)app_.run(); });
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (platform::extension::current() == nullptr &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::yield();
    }
  }

  ~RunningScreens() {
    (void)app_messenger().send_message(msg_quit_requested);
    runner_.join();
  }
  RunningScreens(const RunningScreens&) = delete;
  RunningScreens& operator=(const RunningScreens&) = delete;
  RunningScreens(RunningScreens&&) = delete;
  RunningScreens& operator=(RunningScreens&&) = delete;

 private:
  Application app_;
  std::thread runner_;
};

constexpr std::uint32_t msg_go = four_char_code("GO  ");

// A window that shows an AskableAlert "Placed" from its own thread on
// msg_go and answers with the alert's messenger and alert_position(320, 90)
// asked there.
class AlertingWindow : public Window {
 public:
  explicit AlertingWindow(gfx::Rect frame) : Window(frame, "alerting") {}

  void message_received(Message* message) override {
    if (message->what != msg_go) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_go);
    auto alert = widgets::Alert::go(
        std::make_unique<AskableAlert>("Placed", "Placed.", "OK"),
        [](std::int32_t) {});
    if (alert.has_value()) {
      (void)reply.add_messenger("alert", *alert);
    }
    (void)reply.add_point("position", widgets::Alert::alert_position(320, 90));
    (void)message->send_reply(reply);
  }
};

// Where an alert shown by a window at \a frame went, and the position
// alert_position(320, 90) gave on that window's thread.
struct Placed {
  gfx::Rect alert{};
  gfx::Point position{};
};

Placed place_from(gfx::Rect frame) {
  const Messenger window =
      *Looper::run(std::make_unique<AlertingWindow>(frame));
  Message reply;
  (void)window.send_message(Message(msg_go), &reply);
  Placed placed;
  placed.position = reply.get_point("position", {-1, -1});
  if (auto alert = reply.find_messenger("alert")) {
    placed.alert = ask(*alert).frame;
    (void)alert->send_message(msg_quit_requested);
    EXPECT_TRUE(alert->wait_for_looper_quit(5s).has_value());
  }
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());
  return placed;
}

TEST(AlertTest, AnAlertGoesOnTheScreenOfItsWindow) {
  // What is tested: Alerts with one button shown on two screens: a
  // secondary one at (0, 0, 800, 600) and the primary at (1000, 0, 1800,
  // 600). Shown from the test's thread; from a window at (100, 100) on the
  // secondary screen; from one in the bottom right corner of the primary;
  // from one that reaches above the screens at its left edge.
  // alert_position(320, 90) from the test's thread and from each window;
  // then with no screen, and with one screen that is not primary.
  // Success criteria: Without a window the alert is centered on the
  // primary screen, a quarter down (less a third of its height). From a
  // window it is centered on the window, a quarter down less a third of
  // its height but not above the window's top, and kept on the window's
  // screen: left of the right edge, above the bottom, not
  // left of or above the screen - a window off every screen counts as on
  // the primary one. alert_position() centers on the screen of the
  // calling window: (1240, 120) on the primary, (240, 120) on the
  // secondary; with no screen on 640 × 480: (160, 90); with no primary
  // screen on the first one.
  // Why it matters: Haiku puts an alert in front of the window that asks,
  // on the same screen, wholly visible.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  const gfx::Rect secondary{0, 0, 800, 600};
  const gfx::Rect primary{1000, 0, 1800, 600};

  // When
  gfx::Rect alone{};
  gfx::Point alone_position{};
  Placed on_secondary;
  Placed in_corner;
  Placed above;
  {
    const RunningScreens screens(
        {{.frame = secondary, .scale = 1, .primary = false},
         {.frame = primary, .scale = 1, .primary = true}});
    const Messenger alert = *widgets::Alert::go(
        std::make_unique<AskableAlert>("Alone", "Alone.", "OK"),
        [](std::int32_t) {});
    alone = ask(alert).frame;
    (void)alert.send_message(msg_quit_requested);
    EXPECT_TRUE(alert.wait_for_looper_quit(5s).has_value());
    alone_position = widgets::Alert::alert_position(320, 90);
    on_secondary = place_from({100, 100, 300, 200});
    in_corner = place_from({1700, 560, 1790, 590});
    above = place_from({1005, -50, 1100, 40});
  }
  gfx::Point without_screens{};
  {
    const RunningScreens screens({});
    without_screens = widgets::Alert::alert_position(320, 90);
  }
  gfx::Point without_primary{};
  {
    const RunningScreens screens(
        {{.frame = {2000, 0, 2800, 600}, .scale = 1, .primary = false}});
    without_primary = widgets::Alert::alert_position(320, 90);
  }
  text::TextSystem::set_default(nullptr);

  // Then
  const float width = alone.width();
  const float height = alone.height();
  EXPECT_NEAR(alone.x0, 1400 - (width / 2), 0.01);
  EXPECT_EQ(alone.y0, 150 - std::ceil(height / 3));
  EXPECT_EQ(alone_position, (gfx::Point{1240, 120}));
  EXPECT_NEAR(on_secondary.alert.x0, 200 - (width / 2), 0.01);
  EXPECT_EQ(on_secondary.alert.y0, 125 - std::ceil(height / 3));
  EXPECT_EQ(on_secondary.position, (gfx::Point{240, 120}));
  EXPECT_EQ(in_corner.alert.x1, 1800);
  EXPECT_EQ(in_corner.alert.y1, 600);
  EXPECT_EQ(in_corner.position, (gfx::Point{1240, 120}));
  EXPECT_EQ(above.alert.x0, 1000);
  EXPECT_EQ(above.alert.y0, 0);
  EXPECT_EQ(above.position, (gfx::Point{1240, 120}));
  EXPECT_EQ(without_screens, (gfx::Point{160, 90}));
  EXPECT_EQ(without_primary, (gfx::Point{2240, 120}));
}

TEST(AlertTest, SmallPartsAnswerAsDocumented) {
  // What is tested: An alert "Text" with the button "X" (as usual, offset
  // spacing): type() after set_type(stop), set_shortcut() and shortcut()
  // out of range, button_at() out of range, get_accessible_info() with and
  // without an info; go() without an alert in both forms. Shown with an
  // invoker without a message: a message it does not know with a reply
  // wanted, a stray button message without "which", keys of two bytes and
  // without bytes, a key that is no shortcut, then its shortcut "x".
  // Success criteria: type() is stop; out of range the shortcut is 0 and
  // the button nullptr; the info has role alert and the text as
  // description. go() without an alert is invalid_argument. The unknown
  // message is answered as by any window; the stray message, the odd keys
  // and the wrong key leave the alert open; "x" closes it. The one button
  // is at least the usual 55 × 12 / 11 = 60 pixels wide.
  // Why it matters: Programs set alerts up piece by piece, as in Haiku;
  // what an alert cannot use must not answer it by mistake.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  auto alert = std::make_unique<AskableAlert>(
      "Title", "Text", "X", "", "", ButtonWidth::as_usual,
      widgets::ButtonSpacing::offset, widgets::AlertType::info);
  alert->set_type(widgets::AlertType::stop);
  alert->set_shortcut(0, 'x');
  alert->set_shortcut(-1, 'y');
  alert->set_shortcut(1, 'z');
  accessibility::AccessibleInfo info;
  alert->get_accessible_info(&info);
  alert->get_accessible_info(nullptr);

  // When
  const widgets::AlertType type = alert->type();
  const char below = alert->shortcut(-1);
  const char above = alert->shortcut(1);
  const char first = alert->shortcut(0);
  const bool no_button =
      alert->button_at(1) == nullptr && alert->button_at(-1) == nullptr;
  const auto without_invoker_alert =
      widgets::Alert::go(nullptr, std::unique_ptr<Invoker>());
  const auto without_callback_alert =
      widgets::Alert::go(nullptr, [](std::int32_t) {});
  const Messenger shown = *widgets::Alert::go(
      std::move(alert), std::make_unique<Invoker>(nullptr, Messenger()));
  Message suites;
  const bool answered =
      shown.send_message(Message(msg_get_supported_suites), &suites)
          .has_value();
  (void)shown.send_message(Message(four_char_code("_ALB")));
  key_event(shown, "xy");
  (void)shown.send_message(Message(msg_key_down));
  key_event(shown, "q");
  const AlertState still = ask(shown);
  key_event(shown, "x");
  const bool quit = shown.wait_for_looper_quit(5s).has_value();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(type, widgets::AlertType::stop);
  EXPECT_EQ(below, 0);
  EXPECT_EQ(above, 0);
  EXPECT_EQ(first, 'x');
  EXPECT_TRUE(no_button);
  EXPECT_EQ(info.role, accessibility::AccessibleRole::alert);
  EXPECT_EQ(info.description, "Text");
  ASSERT_FALSE(without_invoker_alert.has_value());
  EXPECT_EQ(without_invoker_alert.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(without_callback_alert.has_value());
  EXPECT_EQ(without_callback_alert.error().code, ErrorCode::invalid_argument);
  EXPECT_TRUE(answered);
  EXPECT_EQ(suites.what, msg_reply);
  ASSERT_EQ(still.buttons.size(), 1U);
  EXPECT_GE(still.buttons[0].width(), 60);
  EXPECT_TRUE(quit);
}

}  // namespace
