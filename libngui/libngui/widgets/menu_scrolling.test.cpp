/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/window.hpp>

#include <libngui/widgets/private/menu_private.hpp>
#include "support/fake_platform.hpp"
#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"

namespace {

using namespace ngui;
using namespace std::chrono_literals;
using test::FakePlatform;
using test::PixelBackend;

constexpr std::uint32_t msg_ask = FourCharCode("ASK ");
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
        std::make_unique<BMessage>(static_cast<std::uint32_t>(100 + i)));
    item->set_marked(i == marked);
    menu->add_item(std::move(item));
  }
  return menu;
}

// A view that opens its long menu, kept open, where the mouse is pressed.
class LongMenuView : public BView {
 public:
  explicit LongMenuView(std::int32_t marked)
      : BView({0, 0, 400, 300}, "long menu", {}, {}),
        menu_(long_menu(marked)) {}

  void MouseDown(gfx::Point where) override {
    (void)menu_->go(ConvertToScreen(where),
                    {.auto_invoke = true, .keep_open = true});
  }

  widgets::PopUpMenu* menu() const { return menu_.get(); }

 private:
  std::unique_ptr<widgets::PopUpMenu> menu_;
};

// A window covered by a LongMenuView. It records the items chosen and
// answers kAsk with the menu's popup: its frame, the scroll value (the
// menu's bounds top), the steps, which scrollers are enabled, the selected
// item and its frame, and the bottom of the last item.
class LongMenuWindow : public BWindow {
 public:
  explicit LongMenuWindow(std::int32_t marked)
      : BWindow({0, 0, 400, 300}, "long menu") {
    view_ = static_cast<LongMenuView*>(
        AddChild(std::make_unique<LongMenuView>(marked)));
  }

  void MessageReceived(BMessage* message) override {
    if (message->what >= 100 && message->what < 100 + items) {
      chosen_.push_back(static_cast<std::int32_t>(message->what) - 100);
      return;
    }
    if (message->what != msg_ask) {
      BWindow::MessageReceived(message);
      return;
    }
    BMessage reply(msg_ask);
    widgets::PopUpMenu* menu = view_->menu();
    (void)reply.AddInt32("popups", CountPopups());
    if (auto* frame =
            CountPopups() > 0
                ? dynamic_cast<widgets::details::MenuFrame*>(PopupAt(0))
                : nullptr) {
      (void)reply.AddRect("frame", frame->Frame());
      float small = 0;
      float large = 0;
      frame->get_steps(&small, &large);
      (void)reply.AddFloat("small", small);
      (void)reply.AddFloat("large", large);
      for (std::int32_t i = 0; i < frame->CountChildren(); i++) {
        if (auto* scroller = dynamic_cast<widgets::details::MenuScroller*>(
                frame->ChildAt(i))) {
          (void)reply.AddBool(scroller->Frame().y0 < 10 ? "upper" : "lower",
                              scroller->is_enabled());
        }
      }
    }
    (void)reply.AddFloat("value", menu->Bounds().y0);
    (void)reply.AddFloat("visible", menu->Bounds().height());
    (void)reply.AddFloat("last", menu->item_at(items - 1)->frame().y1);
    if (widgets::MenuItem* marked = menu->find_marked()) {
      (void)reply.AddFloat("marked", marked->frame().y0);
    }
    for (std::int32_t i = 0; i < items; i++) {
      if (static_cast<SeenItem*>(menu->item_at(i))->is_selected()) {
        (void)reply.AddInt32("selected", i);
        (void)reply.AddRect("selectedFrame", menu->item_at(i)->frame());
      }
    }
    for (std::int32_t chosen : chosen_) {
      (void)reply.AddInt32("chosen", chosen);
    }
    (void)message->SendReply(reply);
  }

 private:
  LongMenuView* view_ = nullptr;
  std::vector<std::int32_t> chosen_;
};

// What a LongMenuWindow answers.
struct ScrollState {
  std::int32_t popups = -1;
  gfx::Rect frame;
  float small = 0;
  float large = 0;
  bool upper = false;
  bool lower = false;
  float value = -1;
  float visible = 0;
  float last = 0;
  float marked = -1;
  std::int32_t selected = -1;
  gfx::Rect selected_frame;
  std::vector<std::int32_t> chosen;
};

// A running application on the fake platform (a screen of 800 × 600) with
// a LongMenuWindow, the fixed text system and a ManualClock.
class RunningLongMenu {
 public:
  explicit RunningLongMenu(std::int32_t marked = -1)
      : app_("application/x-vnd.ngui-menu-scrolling-test") {
    Clock::SetDefault(&clock_);
    text::TextSystem::set_default(&text_);
    app_.SetPulseRate(Clock::Time::zero());
    EXPECT_TRUE(app_.UsePlatform(std::make_unique<FakePlatform>()).has_value());
    runner_ = std::thread([this] { (void)app_.Run(); });
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (platform::extension::current() == nullptr &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::yield();
    }
    auto window = std::make_unique<LongMenuWindow>(marked);
    EXPECT_TRUE(
        window->UseBackend(std::make_unique<PixelBackend>()).has_value());
    window->Show();
    window_ = *BLooper::Run(std::move(window));
    BMessage activated(kWindowActivated);
    (void)activated.AddBool("active", true);
    (void)window_.SendMessage(activated);
  }

  ~RunningLongMenu() {
    (void)window_.SendMessage(kQuitRequested);
    (void)window_.WaitForLooperQuit(5s);
    (void)AppMessenger().SendMessage(kQuitRequested);
    runner_.join();
    text::TextSystem::set_default(nullptr);
    Clock::SetDefault(nullptr);
  }

  void mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons) {
    BMessage message(what);
    (void)message.AddPoint("where", where);
    (void)message.AddInt32("buttons", buttons);
    (void)window_.SendMessage(message);
  }

  void wheel(float delta_y, BModifierFlags modifiers = {}) {
    BMessage message(kMouseWheelChanged);
    (void)message.AddFloat("be:wheel_delta_x", 0);
    (void)message.AddFloat("be:wheel_delta_y", delta_y);
    (void)message.AddInt32("modifiers",
                           static_cast<std::int32_t>(modifiers.Raw()));
    (void)window_.SendMessage(message);
  }

  void key(char byte) {
    BMessage message(kKeyDown);
    (void)message.AddString("bytes", std::string(1, byte));
    (void)window_.SendMessage(message);
  }

  ScrollState ask() {
    // Twice: the first answer may come before the effects of the
    // messages the window posted to itself.
    BMessage reply;
    (void)window_.SendMessage(BMessage(msg_ask), &reply);
    (void)window_.SendMessage(BMessage(msg_ask), &reply);
    ScrollState state;
    state.popups = reply.GetInt32("popups", -1);
    state.frame = reply.GetRect("frame", {});
    state.small = reply.GetFloat("small", 0);
    state.large = reply.GetFloat("large", 0);
    state.upper = reply.GetBool("upper", false);
    state.lower = reply.GetBool("lower", false);
    state.value = reply.GetFloat("value", -1);
    state.visible = reply.GetFloat("visible", 0);
    state.last = reply.GetFloat("last", 0);
    state.marked = reply.GetFloat("marked", -1);
    state.selected = reply.GetInt32("selected", -1);
    state.selected_frame = reply.GetRect("selectedFrame", {});
    for (std::int32_t i = 0; auto chosen = reply.FindInt32("chosen", i); i++) {
      state.chosen.push_back(*chosen);
    }
    return state;
  }

  ManualClock& time() { return clock_; }

 private:
  ManualClock clock_;
  test::FixedTextSystem text_;
  BApplication app_;
  std::thread runner_;
  BMessenger window_;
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
  menu.mouse(kMouseDown, {100, 100}, 1);
  menu.mouse(kMouseUp, {100, 100}, 0);
  const ScrollState opened = menu.ask();
  menu.mouse(kMouseMoved, {150, 595}, 0);
  const ScrollState once = menu.ask();
  menu.time().Advance(5ms);
  const ScrollState twice = menu.ask();
  menu.mouse(kMouseMoved, {150, 300}, 0);
  menu.time().Advance(5ms);
  const ScrollState stopped = menu.ask();
  menu.wheel(1);
  const ScrollState wheeled = menu.ask();
  menu.wheel(-1, BModifier::Shift);
  const ScrollState back = menu.ask();
  menu.key(keys::kPageDown);
  const ScrollState paged = menu.ask();
  for (int i = 0; i < 10; i++) {
    menu.key(keys::kPageDown);
  }
  const ScrollState end = menu.ask();
  menu.mouse(kMouseMoved, {150, 300}, 0);
  const ScrollState over = menu.ask();
  // past the click time, the click chooses (within it, it would be the
  // click that opened the menu)
  menu.time().Advance(1s);
  menu.mouse(kMouseDown, {150, 300}, 1);
  menu.mouse(kMouseUp, {150, 300}, 0);
  const ScrollState chosen = menu.ask();

  // Then
  EXPECT_EQ(opened.popups, 1);
  EXPECT_EQ(opened.frame.y0, -1);
  EXPECT_EQ(opened.frame.y1, 601);
  EXPECT_EQ(opened.visible, 600 - 2 * widgets::details::menu_scroller_height);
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
  menu.mouse(kMouseDown, {100, 100}, 1);
  menu.mouse(kMouseUp, {100, 100}, 0);
  const ScrollState opened = menu.ask();
  menu.key(keys::kUpArrow);
  const ScrollState up = menu.ask();
  for (std::int32_t i = 0; i < up.selected + 1; i++) {
    menu.key(keys::kUpArrow);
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

}  // namespace
