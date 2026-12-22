/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fake_platform.hpp"
#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/widgets/private/menu_private.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace std::chrono_literals;
using test::FakePlatform;
using test::PixelBackend;

constexpr std::uint32_t msg_ask = four_char_code("ASK ");
constexpr std::int32_t items = 60;

// A menu item that tells whether it is selected.
class SeenItem : public widgets::MenuItem {
 public:
  using widgets::MenuItem::is_selected;
  using widgets::MenuItem::MenuItem;
};

// A pop-up menu of 60 items "Item 0" to "Item 59" (messages 100 to 159),
// higher than the fake platform's screen of 600 pixels; item \a marked is
// marked.
std::unique_ptr<widgets::PopUpMenu> long_menu(std::int32_t marked) {
  auto menu = std::make_unique<widgets::PopUpMenu>("long", false, false);
  for (std::int32_t i = 0; i < items; i++) {
    auto item = std::make_unique<SeenItem>(
        "Item " + std::to_string(i),
        std::make_unique<Message>(static_cast<std::uint32_t>(100 + i)));
    item->set_marked(i == marked);
    menu->add_item(std::move(item));
  }
  return menu;
}

// A view that opens its long menu, kept open, where the mouse is pressed.
class LongMenuView : public View {
 public:
  explicit LongMenuView(std::int32_t marked)
      : View({0, 0, 400, 300}, "long menu", {}, {}), menu_(long_menu(marked)) {}

  void mouse_down(gfx::Point where) override {
    (void)menu_->go(convert_to_screen(where),
                    {.auto_invoke = true, .keep_open = true});
  }

  [[nodiscard]] widgets::PopUpMenu* menu() const { return menu_.get(); }

 private:
  std::unique_ptr<widgets::PopUpMenu> menu_;
};

// A window covered by a LongMenuView. It records the items chosen and
// answers kAsk with the menu's popup: its frame, the scroll value (the
// menu's bounds top), the steps, which scrollers are enabled, the selected
// item and its frame, and the bottom of the last item.
class LongMenuWindow : public Window {
 public:
  explicit LongMenuWindow(std::int32_t marked, gfx::Point origin)
      : Window({origin.x, origin.y, origin.x + 400, origin.y + 300},
               "long menu") {
    view_ = dynamic_cast<LongMenuView*>(
        add_child(std::make_unique<LongMenuView>(marked)));
  }

  void message_received(Message* message) override {
    if (message->what >= 100 && message->what < 100 + items) {
      chosen_.push_back(static_cast<std::int32_t>(message->what) - 100);
      return;
    }
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    widgets::PopUpMenu* menu = view_->menu();
    (void)reply.add_int32("popups", count_popups());
    if (auto* frame =
            count_popups() > 0
                ? dynamic_cast<widgets::details::MenuFrame*>(popup_at(0))
                : nullptr) {
      (void)reply.add_rect("frame", frame->frame());
      float small = 0;
      float large = 0;
      frame->get_steps(&small, &large);
      (void)reply.add_float("small", small);
      (void)reply.add_float("large", large);
      for (std::int32_t i = 0; i < frame->count_children(); i++) {
        if (auto* scroller = dynamic_cast<widgets::details::MenuScroller*>(
                frame->child_at(i))) {
          (void)reply.add_bool(scroller->frame().y0 < 10 ? "upper" : "lower",
                               scroller->is_enabled());
        }
      }
    }
    (void)reply.add_float("value", menu->bounds().y0);
    (void)reply.add_float("visible", menu->bounds().height());
    (void)reply.add_float("last", menu->item_at(items - 1)->frame().y1);
    if (widgets::MenuItem* marked = menu->find_marked()) {
      (void)reply.add_float("marked", marked->frame().y0);
    }
    for (std::int32_t i = 0; i < items; i++) {
      if (dynamic_cast<SeenItem*>(menu->item_at(i))->is_selected()) {
        (void)reply.add_int32("selected", i);
        (void)reply.add_rect("selectedFrame", menu->item_at(i)->frame());
      }
    }
    for (const std::int32_t chosen : chosen_) {
      (void)reply.add_int32("chosen", chosen);
    }
    (void)message->send_reply(reply);
  }

 private:
  LongMenuView* view_ = nullptr;
  std::vector<std::int32_t> chosen_;
};

// What a LongMenuWindow answers.
struct ScrollState {
  std::int32_t popups = -1;
  gfx::Rect frame{};
  float small = 0;
  float large = 0;
  bool upper = false;
  bool lower = false;
  float value = -1;
  float visible = 0;
  float last = 0;
  float marked = -1;
  std::int32_t selected = -1;
  gfx::Rect selected_frame{};
  std::vector<std::int32_t> chosen;
};

// A running application on the fake platform (a screen of 800 × 600 at
// \a origin) with a LongMenuWindow at \a window_at, the fixed text system and a
// ManualClock.
class RunningLongMenu {
 public:
  explicit RunningLongMenu(std::int32_t marked = -1, gfx::Point origin = {0, 0},
                           gfx::Point window_at = {0, 0})
      : app_("application/x-vnd.ngui-menu-scrolling-test") {
    Clock::set_default(&clock_);
    text::TextSystem::set_default(&text_);
    app_.set_pulse_rate(Clock::Time::zero());
    auto platform = std::make_unique<FakePlatform>();
    platform->screens = {
        {.frame = {origin.x, origin.y, origin.x + 800, origin.y + 600},
         .scale = 1,
         .primary = true}};
    EXPECT_TRUE(app_.use_platform(std::move(platform)).has_value());
    runner_ = std::thread([this] { (void)app_.run(); });
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (platform::extension::current() == nullptr &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::yield();
    }
    auto window = std::make_unique<LongMenuWindow>(marked, window_at);
    EXPECT_TRUE(
        window->use_backend(std::make_unique<PixelBackend>()).has_value());
    window->show();
    window_ = *Looper::run(std::move(window));
    Message activated(msg_window_activated);
    (void)activated.add_bool("active", true);
    (void)window_.send_message(activated);
  }

  ~RunningLongMenu() {
    (void)window_.send_message(msg_quit_requested);
    EXPECT_TRUE(window_.wait_for_looper_quit(5s).has_value());
    (void)app_messenger().send_message(msg_quit_requested);
    runner_.join();
    text::TextSystem::set_default(nullptr);
    Clock::set_default(nullptr);
  }
  RunningLongMenu(const RunningLongMenu&) = delete;
  RunningLongMenu& operator=(const RunningLongMenu&) = delete;
  RunningLongMenu(RunningLongMenu&&) = delete;
  RunningLongMenu& operator=(RunningLongMenu&&) = delete;

  void mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    (void)window_.send_message(message);
  }

  void wheel(float delta_y, ModifierFlags modifiers = {}) {
    Message message(msg_mouse_wheel_changed);
    (void)message.add_float("be:wheel_delta_x", 0);
    (void)message.add_float("be:wheel_delta_y", delta_y);
    (void)add_modifiers(message, modifiers);
    (void)window_.send_message(message);
  }

  void key(char byte) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", std::string(1, byte));
    (void)window_.send_message(message);
  }

  ScrollState ask() {
    // Twice: the first answer may come before the effects of the
    // messages the window posted to itself.
    Message reply;
    (void)window_.send_message(Message(msg_ask), &reply);
    (void)window_.send_message(Message(msg_ask), &reply);
    ScrollState state;
    state.popups = reply.get_int32("popups", -1);
    state.frame = reply.get_rect("frame", {});
    state.small = reply.get_float("small", 0);
    state.large = reply.get_float("large", 0);
    state.upper = reply.get_bool("upper", false);
    state.lower = reply.get_bool("lower", false);
    state.value = reply.get_float("value", -1);
    state.visible = reply.get_float("visible", 0);
    state.last = reply.get_float("last", 0);
    state.marked = reply.get_float("marked", -1);
    state.selected = reply.get_int32("selected", -1);
    state.selected_frame = reply.get_rect("selectedFrame", {});
    for (std::int32_t i = 0; auto chosen = reply.find_int32("chosen", i); i++) {
      state.chosen.push_back(*chosen);
    }
    return state;
  }

  ManualClock& time() { return clock_; }

 private:
  ManualClock clock_;
  test::FixedTextSystem text_;
  Application app_;
  std::thread runner_;
  Messenger window_;
};

TEST(MenuScrollingTest, AMenuHigherThanTheScreenScrolls) {
  // What is tested: On a screen of 800 × 600, a pop-up menu of 60 items
  // (higher than the screen), kept open, opened at (100, 100); the mouse
  // moved onto the lower scroller and left there for 5 ms; moved onto the
  // items and left there; the wheel turned down, then up with Shift; Page
  // Down until the end; the mouse on an item and, past the click time, a
  // click.
  // Success criteria: The popup fits the screen (its border one pixel
  // beyond it) and the menu sits between scrollers of 12 pixels; at the
  // top, only the lower scroller is enabled. Over the lower scroller the
  // menu scrolls by a small step (an item's height) at once and again
  // every 5 ms; over the items it stops. The wheel scrolls by a small
  // step, with Shift by a large one, not beyond the top. Page Down
  // scrolls by a large step (the visible height less a small step), at
  // most to the end, where the last item is visible and the lower
  // scroller disabled. The item under the mouse is
  // found in the scrolled menu and chosen by the click.
  // Why it matters: Long menus can be reached in full, as in Haiku.
  //
  // Given
  RunningLongMenu menu;

  // When
  menu.mouse(msg_mouse_down, {100, 100}, 1);
  menu.mouse(msg_mouse_up, {100, 100}, 0);
  const ScrollState opened = menu.ask();
  menu.mouse(msg_mouse_moved, {150, 595}, 0);
  const ScrollState once = menu.ask();
  menu.time().advance(5ms);
  const ScrollState twice = menu.ask();
  menu.mouse(msg_mouse_moved, {150, 300}, 0);
  menu.time().advance(5ms);
  const ScrollState stopped = menu.ask();
  menu.wheel(1);
  const ScrollState wheeled = menu.ask();
  menu.wheel(-1, Modifier::shift);
  const ScrollState back = menu.ask();
  menu.key(keys::page_down);
  const ScrollState paged = menu.ask();
  for (int i = 0; i < 10; i++) {
    menu.key(keys::page_down);
  }
  const ScrollState end = menu.ask();
  menu.mouse(msg_mouse_moved, {150, 300}, 0);
  const ScrollState over = menu.ask();
  // past the click time, the click chooses (within it, it would be the
  // click that opened the menu)
  menu.time().advance(1s);
  menu.mouse(msg_mouse_down, {150, 300}, 1);
  menu.mouse(msg_mouse_up, {150, 300}, 0);
  const ScrollState chosen = menu.ask();

  // Then
  EXPECT_EQ(opened.popups, 1);
  EXPECT_EQ(opened.frame.y0, -1);
  EXPECT_EQ(opened.frame.y1, 601);
  EXPECT_EQ(opened.visible, 600 - (2 * widgets::details::menu_scroller_height));
  EXPECT_EQ(opened.value, 0);
  EXPECT_FALSE(opened.upper);
  EXPECT_TRUE(opened.lower);
  EXPECT_GT(opened.small, 0);
  EXPECT_EQ(opened.large, opened.visible - 1 - opened.small);

  EXPECT_EQ(once.value, opened.small);
  EXPECT_TRUE(once.upper);
  EXPECT_EQ(twice.value, 2 * opened.small);
  EXPECT_EQ(stopped.value, twice.value);
  EXPECT_EQ(wheeled.value, 3 * opened.small);
  EXPECT_EQ(back.value, 0);
  EXPECT_FALSE(back.upper);
  EXPECT_EQ(paged.value, std::min(opened.large, end.value));

  EXPECT_FALSE(end.lower);
  EXPECT_GE(end.value + end.visible, end.last);
  EXPECT_LT(end.value + end.visible - opened.small, end.last);

  // the menu's top on the screen is below the border and the upper
  // scroller
  const float local =
      300 - (opened.frame.y0 + 1 + widgets::details::menu_scroller_height) +
      end.value;
  EXPECT_GE(over.selected, 0);
  EXPECT_LE(over.selected_frame.y0, local);
  EXPECT_GT(over.selected_frame.y1, local);
  EXPECT_EQ(chosen.popups, 0);
  EXPECT_EQ(chosen.chosen, (std::vector<std::int32_t>{over.selected}));
}

TEST(MenuScrollingTest, KeysAndTheMarkedItemComeIntoView) {
  // What is tested: On a screen of 800 × 600, the pop-up menu of 60 items
  // with item 20 marked, kept open, opened at (100, 100); then Up pressed
  // until the selection wraps from the first item to the last.
  // Success criteria: The menu opens scrolled to the marked item (its top
  // at the top of the visible part). The item the keys select is
  // scrolled into view: wrapping to the last item scrolls to the end.
  // Why it matters: What the user chooses with the keyboard, or chose
  // before, is visible in a long menu.
  //
  // Given
  RunningLongMenu menu(20);

  // When
  menu.mouse(msg_mouse_down, {100, 100}, 1);
  menu.mouse(msg_mouse_up, {100, 100}, 0);
  const ScrollState opened = menu.ask();
  menu.key(keys::up_arrow);
  const ScrollState up = menu.ask();
  for (std::int32_t i = 0; i < up.selected + 1; i++) {
    menu.key(keys::up_arrow);
  }
  const ScrollState wrapped = menu.ask();

  // Then
  EXPECT_EQ(opened.popups, 1);
  EXPECT_GT(opened.marked, 0);
  EXPECT_EQ(opened.value, opened.marked);
  EXPECT_GE(up.selected, 0);
  EXPECT_LE(up.selected_frame.y0, up.value + up.visible);
  EXPECT_EQ(wrapped.selected, items - 1);
  EXPECT_FALSE(wrapped.lower);
  EXPECT_LE(wrapped.selected_frame.y1, wrapped.value + wrapped.visible);
  EXPECT_GE(wrapped.selected_frame.y0, wrapped.value);
}

TEST(MenuScrollingTest, AMenuStaysOnAScreenThatDoesNotStartAtZero) {
  // What is tested: The long menu, higher than the screen, opened 16 pixels
  // left of the screen, from a window that is partly off it: on a screen at
  // (0, 0) and on one at (-900, 700).
  // Success criteria: The popup is at the same place of its screen in both,
  // and as large.
  // Why it matters: A second monitor left of the first one or below it does
  // not start at 0. The menu was moved to the edge of the first monitor
  // instead of its own one's (defect analysis 2026-12-21T19-10-20,
  // finding 7).
  //
  // Given
  const auto opened_on = [](gfx::Point origin) {
    RunningLongMenu menu(-1, origin, {origin.x - 20, origin.y});
    menu.mouse(msg_mouse_down, {4, 40}, 1);
    menu.mouse(msg_mouse_up, {4, 40}, 0);
    return menu.ask();
  };

  // When
  const ScrollState first = opened_on({0, 0});
  const ScrollState second = opened_on({-900, 700});

  // Then
  EXPECT_EQ(first.popups, 1);
  EXPECT_EQ(second.popups, 1);
  EXPECT_EQ(second.frame,
            (gfx::Rect{first.frame.x0 - 900, first.frame.y0 + 700,
                       first.frame.x1 - 900, first.frame.y1 + 700}));
}

}  // namespace
