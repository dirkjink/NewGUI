/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Unit tests of PopUpMenu: Go() where the mouse is, menus handed over,
// menus opened while their window quits, and the done callback.

#include <libngui/widgets/pop_up_menu.hpp>

#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include "support/menu_items.hpp"
#include "support/one_slot.hpp"
#include "support/recording_looper.hpp"
#include "support/scoped_look.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/menu.hpp>
#include <libngui/widgets/menu_bar.hpp>
#include <libngui/widgets/menu_field.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/private/menu_symbols.hpp>
#include <libngui/widgets/separator_item.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;
using namespace ngui::test::menu;

constexpr std::uint32_t pop_up_mode = four_char_code("PMOD");

// Pop-up menus destroyed so far.
std::atomic<int>& menus_destroyed() {
  static std::atomic<int> value = 0;
  return value;
}

// A pop-up menu that counts its destruction.
class CountingMenu : public widgets::PopUpMenu {
 public:
  CountingMenu() : widgets::PopUpMenu("context", false, false) {
    add_item(item("One", 11));
    add_item(item("Two", 12));
    add_separator_item();
    auto more = std::make_unique<widgets::Menu>("More");
    more->add_item(item("Three", 13));
    add_item(std::move(more));
    add_item(item("Four", 14));
  }

  ~CountingMenu() override { menus_destroyed()++; }
  CountingMenu(const CountingMenu&) = delete;
  CountingMenu& operator=(const CountingMenu&) = delete;
  CountingMenu(CountingMenu&&) = delete;
  CountingMenu& operator=(CountingMenu&&) = delete;
};

// A view that opens a pop-up menu where the mouse is pressed: its own
// (mode 0: auto invoke; mode 1: kept open; mode 3: auto invoke, destroyed
// when done and made anew for the next press) or a new one it hands over
// (mode 2, without auto invoke; mode 4: as 2, and the first menu closed
// without a choice opens another one from its done callback). It records
// the labels the menus report done ("-" for none) and, in mode 4, whether
// opening the other menu succeeded ("reopened", "not reopened").
class ContextView : public View {
 public:
  ContextView()
      : View({0, 0, 400, 300}, "context", {}, {}),
        menu_(std::make_unique<CountingMenu>()) {}

  void mouse_down(gfx::Point where) override {
    const gfx::Point screen = convert_to_screen(where);
    auto done = [this](widgets::MenuItem* item) {
      done_.push_back(item != nullptr ? item->label() : "-");
    };
    if (mode == 2) {
      (void)widgets::PopUpMenu::go(std::make_unique<CountingMenu>(), screen, {},
                                   done);
      return;
    }
    if (mode == 4) {
      (void)widgets::PopUpMenu::go(
          std::make_unique<CountingMenu>(), screen, {},
          [this, screen, done](widgets::MenuItem* item) {
            done(item);
            if (item != nullptr || reopened_) {
              return;
            }
            reopened_ = true;
            const bool opened =
                widgets::PopUpMenu::go(std::make_unique<CountingMenu>(), screen,
                                       {}, done)
                    .has_value();
            done_.emplace_back(opened ? "reopened" : "not reopened");
          });
      return;
    }
    if (mode == 3) {
      if (menu_ == nullptr) {
        menu_ = std::make_unique<CountingMenu>();
      }
      (void)menu_->go(screen, {.auto_invoke = true},
                      [this, done](widgets::MenuItem* item) {
                        done(item);
                        menu_.reset();
                      });
      return;
    }
    (void)menu_->go(screen, {.auto_invoke = true, .keep_open = mode == 1},
                    done);
  }

  [[nodiscard]] widgets::PopUpMenu* menu() const { return menu_.get(); }

  [[nodiscard]] const std::vector<std::string>& done() const { return done_; }

  int mode = 0;

 private:
  std::unique_ptr<CountingMenu> menu_;
  std::vector<std::string> done_;
  bool reopened_ = false;
};

// A window covered by a ContextView. It records the messages 11 .. 14 and
// answers msg_ask with the open popups, whether its menu tracks, the frame of
// the last popup, the chosen messages and the labels done.
class PopUpWindow : public Window {
 public:
  PopUpWindow() : Window({0, 0, 400, 300}, "pop-up") {
    view_ =
        dynamic_cast<ContextView*>(add_child(std::make_unique<ContextView>()));
  }

  void message_received(Message* message) override {
    if (message->what >= 11 && message->what <= 14) {
      chosen_.push_back(static_cast<std::int32_t>(message->what));
      return;
    }
    if (message->what == pop_up_mode) {
      view_->mode = message->get_int32("mode", 0);
      return;
    }
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    (void)reply.add_int32("popups", count_popups());
    (void)reply.add_bool(
        "tracking", view_->menu() != nullptr && view_->menu()->is_tracking());
    if (count_popups() > 0) {
      (void)reply.add_rect("last", popup_at(count_popups() - 1)->frame());
    }
    for (const std::int32_t chosen : chosen_) {
      (void)reply.add_int32("chosen", chosen);
    }
    for (const std::string& done : view_->done()) {
      (void)reply.add_string("done", done);
    }
    (void)message->send_reply(reply);
  }

 private:
  ContextView* view_ = nullptr;
  std::vector<std::int32_t> chosen_;
};

// The state a PopUpWindow answers.
struct PopUpState {
  std::int32_t popups = -1;
  bool tracking = false;
  gfx::Rect last{};
  std::vector<std::int32_t> chosen;
  std::vector<std::string> done;
};

class RunningPopUps {
 public:
  RunningPopUps() : window_(*Looper::run(std::make_unique<PopUpWindow>())) {}

  ~RunningPopUps() {
    (void)window_.send_message(msg_quit_requested);
    (void)window_.wait_for_looper_quit(5s);
  }
  RunningPopUps(const RunningPopUps&) = delete;
  RunningPopUps& operator=(const RunningPopUps&) = delete;
  RunningPopUps(RunningPopUps&&) = delete;
  RunningPopUps& operator=(RunningPopUps&&) = delete;

  void mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void click(gfx::Point where) {
    mouse(msg_mouse_down, where, 1);
    mouse(msg_mouse_up, where, 0);
  }

  void key(char byte) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", std::string(1, byte));
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void mode(std::int32_t mode) {
    Message message(pop_up_mode);
    (void)message.add_int32("mode", mode);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  PopUpState ask() {
    // Twice, as RunningMenus::ask().
    Message reply;
    EXPECT_TRUE(window_.send_message(Message(msg_ask), &reply).has_value());
    EXPECT_TRUE(window_.send_message(Message(msg_ask), &reply).has_value());
    PopUpState state;
    state.popups = reply.get_int32("popups", -1);
    state.tracking = reply.get_bool("tracking", false);
    state.last = reply.get_rect("last", {});
    for (std::int32_t i = 0; auto chosen = reply.find_int32("chosen", i); i++) {
      state.chosen.push_back(*chosen);
    }
    for (std::int32_t i = 0; auto done = reply.find_string("done", i); i++) {
      state.done.emplace_back(*done);
    }
    return state;
  }

 private:
  Messenger window_;
};

TEST(PopUpMenuTest, GoOpensWhereTheMouseIsAndChooses) {
  // What is tested: With a ManualClock: the mouse pressed at (100, 100),
  // the clock advanced past the click time, the mouse dragged onto "Two"
  // and released; then a quick click at (100, 100) and a click outside the
  // menu; then the menu opened kept open and chosen with Down and Enter.
  // Success criteria: go() opens the menu with its left top corner at the
  // point (its popup, with the border, at (99, 99)) and returns at once.
  // Released on "Two" after the click time, "Two" is invoked (12) and
  // reported done. Released within the click time the menu stays open;
  // a click outside closes it with nothing chosen. Kept open, the item
  // under the mouse ("One") is selected; Down and Enter choose the next,
  // "Two".
  // Why it matters: Context menus open where the user clicks and work
  // with the mouse and the keyboard, as in Haiku.
  //
  // Given
  ManualClock clock;
  Clock::set_default(&clock);
  {
    RunningPopUps pop_ups;

    // When
    pop_ups.mouse(msg_mouse_down, {100, 100}, 1);
    const PopUpState opened = pop_ups.ask();
    clock.advance(1s);
    pop_ups.mouse(msg_mouse_moved, {120, 123}, 1);
    pop_ups.mouse(msg_mouse_up, {120, 123}, 0);
    const PopUpState dragged = pop_ups.ask();
    pop_ups.click({100, 100});
    const PopUpState clicked = pop_ups.ask();
    pop_ups.click({390, 290});
    const PopUpState outside = pop_ups.ask();
    pop_ups.mode(1);
    pop_ups.click({100, 100});
    pop_ups.key(keys::down_arrow);
    pop_ups.key(keys::enter);
    const PopUpState keys = pop_ups.ask();

    // Then
    EXPECT_EQ(opened.popups, 1);
    EXPECT_TRUE(opened.tracking);
    EXPECT_EQ(opened.last.x0, 99);
    EXPECT_EQ(opened.last.y0, 99);
    EXPECT_EQ(dragged.popups, 0);
    EXPECT_FALSE(dragged.tracking);
    EXPECT_EQ(dragged.chosen, (std::vector<std::int32_t>{12}));
    EXPECT_EQ(dragged.done, (std::vector<std::string>{"Two"}));
    EXPECT_TRUE(clicked.tracking);
    EXPECT_EQ(clicked.popups, 1);
    EXPECT_FALSE(outside.tracking);
    EXPECT_EQ(outside.popups, 0);
    EXPECT_EQ(outside.done, (std::vector<std::string>{"Two", "-"}));
    EXPECT_FALSE(keys.tracking);
    EXPECT_EQ(keys.chosen, (std::vector<std::int32_t>{12, 12}));
    EXPECT_EQ(keys.done, (std::vector<std::string>{"Two", "-", "Two"}));
  }
  Clock::set_default(nullptr);
}

TEST(PopUpMenuTest, AHandedOverMenuDestroysItself) {
  // What is tested: Menus handed over to go(): one opened with a quick
  // click and closed by a click on "Four", one opened through the
  // submenu "More" and left open when the window quits; go() of a menu
  // outside any window's message.
  // Success criteria: The chosen "Four" is reported done but not
  // invoked (no auto invoke); its menu is destroyed afterwards. The menu
  // left open is closed and destroyed with the window (three menus in
  // all, with the view's own). go() outside a window's message fails and
  // opens nothing.
  // Why it matters: A context menu made on the fly must not outlive its
  // use, nor leave a popup behind (Haiku's SetAsyncAutoDestruct()).
  //
  // Given
  const int destroyed_before = menus_destroyed();
  CountingMenu standalone;
  PopUpState chosen;
  PopUpState submenu;

  // When
  const bool outside_fails = !standalone.go({10, 10}).has_value();
  {
    RunningPopUps pop_ups;
    pop_ups.mode(2);
    pop_ups.click({100, 100});
    pop_ups.click({120, 168});
    chosen = pop_ups.ask();
    pop_ups.click({100, 100});
    pop_ups.mouse(msg_mouse_moved, {120, 147}, 0);
    submenu = pop_ups.ask();
  }
  const int destroyed = menus_destroyed() - destroyed_before;

  // Then
  EXPECT_TRUE(outside_fails);
  EXPECT_FALSE(standalone.is_tracking());
  EXPECT_EQ(chosen.popups, 0);
  EXPECT_TRUE(chosen.chosen.empty());
  EXPECT_EQ(chosen.done, (std::vector<std::string>{"Four"}));
  EXPECT_EQ(submenu.popups, 2);
  EXPECT_EQ(destroyed, 3);
}

TEST(PopUpMenuTest, AMenuOpenedWhileTheWindowQuitsIsDestroyedOnce) {
  // What is tested: A menu handed over to go() and left open when the
  // window quits; its done callback, called without a choice, hands over
  // another menu to go().
  // Success criteria: The first menu opens (one popup). The window quits;
  // both handed-over menus and the view's own menu are destroyed, each
  // once (three in all).
  // Why it matters: quit() closes the menus while the window is whole,
  // and their done callbacks are application code. A menu opened there
  // is closed with the other popups; it must neither stay open nor be
  // destroyed twice, by its popup and by its owner.
  //
  // Given
  const int destroyed_before = menus_destroyed();
  auto pop_ups = std::make_unique<RunningPopUps>();
  pop_ups->mode(4);
  pop_ups->click({100, 100});
  const PopUpState opened = pop_ups->ask();

  // When
  pop_ups.reset();
  const int destroyed = menus_destroyed() - destroyed_before;

  // Then
  EXPECT_EQ(opened.popups, 1);
  EXPECT_EQ(destroyed, 3);
}

TEST(PopUpMenuTest, TheDoneCallbackMayDestroyTheMenu) {
  // What is tested: A view's own pop-up menu whose done callback destroys
  // it (the view makes a new one for the next press): opened with a quick
  // click and closed by a click on "Four"; opened again and closed with
  // Down and Enter; opened again and closed with Escape.
  // Success criteria: Each choice is invoked ("Four" 14, then "Two" 12)
  // and reported done ("Four", "Two", "-"); each of the three menus is
  // destroyed in its callback; no popup is left and the window goes on
  // handling messages.
  // Why it matters: The callback is the natural place to drop a menu that
  // is built anew next time. The menu's tracking ends with the callback
  // and must not touch itself afterwards (a use-after-free in the mouse
  // and the key handling).
  //
  // Given
  const int destroyed_before = menus_destroyed();
  PopUpState state;
  int destroyed = 0;
  {
    RunningPopUps pop_ups;
    pop_ups.mode(3);

    // When
    pop_ups.click({100, 100});
    pop_ups.click({120, 168});
    pop_ups.click({100, 100});
    pop_ups.key(keys::down_arrow);
    pop_ups.key(keys::enter);
    pop_ups.click({100, 100});
    pop_ups.key(keys::escape);
    state = pop_ups.ask();
    destroyed = menus_destroyed() - destroyed_before;
  }

  // Then
  EXPECT_EQ(state.chosen, (std::vector<std::int32_t>{14, 12}));
  EXPECT_EQ(state.done, (std::vector<std::string>{"Four", "Two", "-"}));
  EXPECT_EQ(state.popups, 0);
  EXPECT_FALSE(state.tracking);
  EXPECT_EQ(destroyed, 3);
}

}  // namespace
