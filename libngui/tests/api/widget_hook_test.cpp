/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// What the hooks of the widgets may do (ADR-150): value_changed() that ends
// the scroll bar, make_focus(false) that ends the view about to get the
// focus or the bar whose menus close, a tracking hook that ends its menu bar.
// The hooks of a plain view are in view_hook_test.cpp.

#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/spinner.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/widgets/tab_view.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_ask = four_char_code("ASK ");
constexpr gfx::Rect frame = {0, 0, 100, 60};

// Tells \a window that it is active.
void activate(Window& window) {
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  window.dispatch_message(&activated, &window);
}

// A view that calls a function once when it loses the focus.
class FocusLoser : public View {
 public:
  explicit FocusLoser(std::function<void()> lost = {})
      : View(gfx::Rect{0, 0, 10, 10}, "loser", follow_left_top,
             ViewFlag::navigable),
        lost_(std::move(lost)) {}

  void make_focus(bool focus = true) override {
    View::make_focus(focus);
    if (!focus && lost_) {
      const std::function<void()> once = std::exchange(lost_, nullptr);
      once();
    }
  }

  void on_lost(std::function<void()> lost) { lost_ = std::move(lost); }

 private:
  std::function<void()> lost_;
};

// A scroll bar that destroys itself at the first value from \a limit on.
class EndingScrollBar : public widgets::ScrollBar {
 public:
  EndingScrollBar(float limit, std::atomic<int>* changes)
      : widgets::ScrollBar(gfx::Rect{0, 0, 15, 200}, "bar", nullptr, 0.0F,
                           100.0F, layout::Orientation::vertical),
        limit_(limit),
        changes_(changes) {
    set_steps(1.0F, 10.0F);
    set_proportion(0.25F);
  }

  void value_changed(float new_value) override {
    (*changes_)++;
    if (new_value >= limit_) {
      // the last use of this bar
      remove_self().reset();
    }
  }

 private:
  float limit_;
  std::atomic<int>* changes_;
};

TEST(WidgetHookTest, AScrollBarMayEndInValueChanged) {
  // What is tested: Three bars in an active window whose value_changed()
  // takes the bar out of the window and destroys it: at set_value(), at a
  // press below the thumb, and, held on the lower arrow, at the second value
  // (a repeat, 300 ms later by a clock of the test, in a running window).
  // Success criteria: value_changed() was called once, once and twice; the
  // window has no bar any more; the address sanitizer sees no access to a
  // destroyed bar.
  // Why it matters: An application rebuilds its views when the user scrolls to
  // the end. The press and the repeat went on with the bar after the hook
  // (ADR-150).
  //
  // Given
  ManualClock clock;
  const ScopedDefault<Clock> scoped_clock(&clock);
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Window window({0, 0, 200, 200}, "bars");
  activate(window);
  std::atomic<int> set = 0;
  std::atomic<int> pressed = 0;
  std::atomic<int> repeated = 0;

  // When
  dynamic_cast<widgets::ScrollBar*>(
      window.add_child(std::make_unique<EndingScrollBar>(1.0F, &set)))
      ->set_value(5.0F);
  window.add_child(std::make_unique<EndingScrollBar>(1.0F, &pressed))
      ->mouse_down({7, 150});
  auto owned = std::make_unique<Window>(gfx::Rect{0, 0, 200, 200}, "repeat");
  owned->add_child(std::make_unique<EndingScrollBar>(2.0F, &repeated));
  const Messenger running = *Looper::run(std::move(owned));
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  Message press(msg_mouse_down);
  (void)press.add_point("where", {7, 190});
  (void)press.add_int32("buttons", 1);
  // an answer to a message nobody knows: the ones before it are done
  const auto settle = [&running] {
    Message reply;
    (void)running.send_message(Message(msg_ask), &reply, 5s);
  };
  (void)running.send_message(activated);
  (void)running.send_message(press);
  settle();
  const int before_repeat = repeated;
  for (int i = 0; i < 20; i++) {
    clock.advance(25ms);
    settle();
  }
  (void)running.send_message(msg_quit_requested);
  EXPECT_TRUE(running.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(set, 1);
  EXPECT_EQ(pressed, 1);
  EXPECT_EQ(before_repeat, 1);
  EXPECT_EQ(repeated, 2);
  EXPECT_EQ(window.find_view("bar"), nullptr);
}

std::unique_ptr<widgets::Menu> small_menu() {
  auto menu = std::make_unique<widgets::Menu>("menu");
  (void)menu->add_item(
      std::make_unique<widgets::MenuItem>("One", std::make_unique<Message>(1)));
  return menu;
}

TEST(WidgetHookTest, AViewMayEndWhileItGetsTheFocus) {
  // What is tested: In a window, make_focus() of a text view, a list, a list
  // with columns, a tab view, a menu field, a button, a spinner and a text
  // field, each while a view has the focus whose make_focus(false) destroys
  // the one that is to get it; and a click on such a text view and list.
  // Success criteria: Each is gone afterwards and the window has no focus
  // view; the address sanitizer sees no access to a destroyed view.
  // Why it matters: The old focus view hears first that it loses the focus,
  // and may close the editor that would have got it. The widgets went on
  // with themselves after View::make_focus() (ADR-150).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  const std::function<void(View&)> focus = [](View& view) {
    view.make_focus();
  };
  const std::function<void(View&)> click = [](View& view) {
    view.mouse_down({5, 5});
  };
  struct Case {
    std::string_view name;
    std::function<std::unique_ptr<View>()> make;
    std::function<void(View&)> act;
  };
  const auto text_view = [] {
    return std::make_unique<widgets::TextView>(frame, "victim", frame);
  };
  const auto list = [] {
    auto view = std::make_unique<widgets::ListView>(frame, "victim");
    (void)view->add_item(std::make_unique<widgets::StringItem>("One"));
    return view;
  };
  const std::vector<Case> cases = {
      {.name = "text view", .make = text_view, .act = focus},
      {.name = "text view clicked", .make = text_view, .act = click},
      {.name = "list", .make = list, .act = focus},
      {.name = "list clicked", .make = list, .act = click},
      {.name = "columns",
       .make =
           [] {
             return std::make_unique<widgets::ColumnListView>(
                 frame, "victim", follow_left_top,
                 ViewFlag::will_draw | ViewFlag::navigable);
           },
       .act = focus},
      {.name = "tabs",
       .make =
           [] { return std::make_unique<widgets::TabView>(frame, "victim"); },
       .act = focus},
      {.name = "menu field",
       .make =
           [] {
             return std::make_unique<widgets::MenuField>(frame, "victim",
                                                         "Menu:", small_menu());
           },
       .act = focus},
      {.name = "button",
       .make =
           [] {
             return std::make_unique<widgets::Button>(frame, "victim", "OK",
                                                      nullptr);
           },
       .act = focus},
      {.name = "spinner",
       .make =
           [] {
             return std::make_unique<widgets::Spinner>(frame, "victim",
                                                       "Count:", nullptr);
           },
       .act = focus},
      {.name = "text field",
       .make =
           [] {
             return std::make_unique<widgets::TextField>(
                 frame, "victim", "Name:", "Ada", nullptr);
           },
       .act = focus},
  };

  for (const Case& tested : cases) {
    Window window({0, 0, 200, 200}, "focus");
    activate(window);
    View* victim = window.add_child(tested.make());
    window
        .add_child(std::make_unique<FocusLoser>(
            [&window] { window.find_view("victim")->remove_self().reset(); }))
        ->make_focus();

    // When
    tested.act(*victim);

    // Then
    EXPECT_EQ(window.find_view("victim"), nullptr) << tested.name;
    EXPECT_EQ(window.current_focus(), nullptr) << tested.name;
  }
}

// A running window with a menu bar "bar" (File: One) and a focus view.
// msg_ask is answered with whether the bar is there and how many popups are
// open. In which hook the bar is destroyed: when the focus view loses the
// focus, when the bar loses it, or in the tracking hook of "File".
class EndingBarWindow : public Window {
 public:
  enum class When : std::uint8_t { view_loses, bar_loses, tracked };

  explicit EndingBarWindow(When when) : Window({0, 0, 200, 100}, "bar") {
    struct Bar : widgets::MenuBar {
      using widgets::MenuBar::MenuBar;
      void make_focus(bool focus = true) override {
        widgets::MenuBar::make_focus(focus);
        if (!focus && ends) {
          // the last use of this bar
          remove_self().reset();
        }
      }
      bool ends = false;
    };
    auto bar = std::make_unique<Bar>(gfx::Rect{0, 0, 200, 20}, "bar");
    bar->ends = when == When::bar_loses;
    auto file = std::make_unique<widgets::Menu>("File");
    (void)file->add_item(std::make_unique<widgets::MenuItem>(
        "One", std::make_unique<Message>(1)));
    const auto end_bar = [this] {
      if (View* found = find_view("bar"); found != nullptr) {
        found->remove_self().reset();
      }
    };
    if (when == When::tracked) {
      file->set_tracking_hook([end_bar](widgets::Menu* /*menu*/) {
        end_bar();
        return false;
      });
    }
    (void)bar->add_item(std::move(file));
    add_child(std::move(bar));
    if (when != When::bar_loses) {
      add_child(std::make_unique<FocusLoser>(
                    when == When::view_loses ? std::function<void()>(end_bar)
                                             : std::function<void()>()))
          ->make_focus();
    }
  }

  void message_received(Message* message) override {
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    (void)reply.add_bool("bar", find_view("bar") != nullptr);
    (void)reply.add_int32("popups", count_popups());
    (void)message->send_reply(reply);
  }
};

TEST(WidgetHookTest, AMenuBarMayEndWhileItsMenusTakeTheFocusOrAreTracked) {
  // What is tested: Three running windows with the bar "File", opened with
  // Command+Escape and closed with Escape. The bar is destroyed when the
  // focus view loses the focus to it (as the menus open), when the bar gives
  // the focus back (as they close), and in the tracking hook of "File".
  // Success criteria: Each window has no bar and no open menu afterwards and
  // still answers; the address sanitizer sees no access to the destroyed bar
  // or its tracking.
  // Why it matters: The tracking belongs to the bar and went on after these
  // hooks (ADR-150).
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  using When = EndingBarWindow::When;
  for (const When when : {When::view_loses, When::bar_loses, When::tracked}) {
    const Messenger window =
        *Looper::run(std::make_unique<EndingBarWindow>(when));

    // When
    for (const ModifierFlags modifiers :
         {ModifierFlags(Modifier::command), ModifierFlags()}) {
      Message key(msg_key_down);
      (void)key.add_string("bytes", std::string(1, keys::escape));
      (void)add_modifiers(key, modifiers);
      EXPECT_TRUE(window.send_message(key).has_value());
    }
    Message reply;
    // twice: a tracking hook is polled between messages
    (void)window.send_message(Message(msg_ask), &reply, 5s);
    const auto end = std::chrono::steady_clock::now() + 5s;
    while (reply.get_bool("bar", true) &&
           std::chrono::steady_clock::now() < end) {
      (void)window.send_message(Message(msg_ask), &reply, 5s);
    }
    (void)window.send_message(msg_quit_requested);
    EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());

    // Then
    EXPECT_FALSE(reply.get_bool("bar", true)) << static_cast<int>(when);
    EXPECT_EQ(reply.get_int32("popups", -1), 0) << static_cast<int>(when);
  }
}

}  // namespace
