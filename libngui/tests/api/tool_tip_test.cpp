/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/point.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/tool_tip.hpp>

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include "support/fake_platform.hpp"
#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"

namespace {

using namespace ngui;
using namespace std::chrono_literals;
using test::FakePlatform;
using test::PixelBackend;

constexpr std::uint32_t msg_ask = four_char_code("ASK ");
constexpr std::uint32_t msg_detach = four_char_code("DTCH");
constexpr std::uint32_t msg_remove_tip = four_char_code("RMTP");
constexpr std::uint32_t msg_close_all = four_char_code("CLAL");

// A view with a tooltip for each half: "Left" and "Right".
class HalvesView : public View {
 public:
  HalvesView()
      : View({10, 160, 110, 190}, "halves", {}, {}),
        left_(std::make_shared<widgets::TextToolTip>("Left")),
        right_(std::make_shared<widgets::TextToolTip>("Right")) {}

  bool get_tool_tip_at(gfx::Point point,
                       std::shared_ptr<widgets::ToolTip>* tip) override {
    *tip = point.x < bounds().width() / 2 ? left_ : right_;
    return true;
  }

 private:
  std::shared_ptr<widgets::ToolTip> left_;
  std::shared_ptr<widgets::ToolTip> right_;
};

// A window at (100, 100) on the screen with views at y 10 ("tipped", the
// tooltip "Hello"), 60 ("plain", none, with a child without one), 110
// ("sticky", a sticky "Follow"), 160 (HalvesView) and 210 ("Parent", with
// a child without one), each 100 × 30 at x 10, and "Corner" in the bottom
// right corner. It answers msg_ask with its popups and the tooltip's frame
// and text; msg_detach removes the tipped view, msg_remove_tip the sticky
// view's tooltip; msg_close_all asks close_popup() for every popup and answers
// how many it gave back.
class TipWindow : public Window {
 public:
  explicit TipWindow(gfx::Rect frame) : Window(frame, "tips") {
    View* tipped = add_child(std::make_unique<View>(
        gfx::Rect{10, 10, 110, 40}, "tipped", ResizingMode{}, ViewFlags{}));
    tipped->set_tool_tip("Hello");
    View* plain = add_child(std::make_unique<View>(
        gfx::Rect{10, 60, 110, 90}, "plain", ResizingMode{}, ViewFlags{}));
    plain->add_child(std::make_unique<View>(gfx::Rect{0, 0, 50, 30}, "child",
                                            ResizingMode{}, ViewFlags{}));
    auto sticky = std::make_shared<widgets::TextToolTip>("Follow");
    sticky->set_sticky(true);
    add_child(std::make_unique<View>(gfx::Rect{10, 110, 110, 140}, "sticky",
                                     ResizingMode{}, ViewFlags{}))
        ->set_tool_tip(sticky);
    add_child(std::make_unique<HalvesView>());
    View* parent = add_child(std::make_unique<View>(
        gfx::Rect{10, 210, 110, 240}, "parent", ResizingMode{}, ViewFlags{}));
    parent->set_tool_tip("Parent");
    parent->add_child(std::make_unique<View>(gfx::Rect{0, 0, 50, 30}, "inner",
                                             ResizingMode{}, ViewFlags{}));
    // a view in the bottom right corner, for the screen's edges
    add_child(std::make_unique<View>(
                  gfx::Rect{frame.width() - 100, frame.height() - 30,
                            frame.width(), frame.height()},
                  "corner", ResizingMode{}, ViewFlags{}))
        ->set_tool_tip("Corner");
  }

  void message_received(Message* message) override {
    if (message->what == msg_detach) {
      detached_ = remove_child(find_view("tipped"));
      return;
    }
    if (message->what == msg_remove_tip) {
      find_view("sticky")->set_tool_tip(std::shared_ptr<widgets::ToolTip>());
      return;
    }
    if (message->what == msg_close_all) {
      std::int32_t given = 0;
      for (std::int32_t i = count_popups() - 1; i >= 0; i--) {
        std::unique_ptr<View> closed = close_popup(popup_at(i));
        if (closed != nullptr) {
          given++;
          // kept, so that a wrong answer shows as one, not as a
          // crash
          closed_.push_back(std::move(closed));
        }
      }
      Message reply(msg_close_all);
      (void)reply.add_int32("given", given);
      (void)message->send_reply(reply);
      return;
    }
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    (void)reply.add_int32("popups", count_popups());
    for (std::int32_t i = 0; i < count_popups(); i++) {
      View* popup = popup_at(i);
      if (popup->name() != "tool tip") {
        continue;
      }
      (void)reply.add_rect("frame", popup->frame());
      if (auto* text = dynamic_cast<widgets::TextView*>(popup->child_at(0))) {
        (void)reply.add_string("text", std::string(text->text()));
        (void)reply.add_rect("textFrame", text->frame());
      }
    }
    (void)message->send_reply(reply);
  }

 private:
  std::unique_ptr<View> detached_;
  std::vector<std::unique_ptr<View>> closed_;
};

// What a TipWindow answers.
struct TipState {
  std::int32_t popups = -1;
  gfx::Rect frame{};
  std::string text;
  gfx::Rect text_frame{};
};

// A running application on the fake platform (a screen of 800 × 600) with
// a TipWindow at \a frame, the fixed text system and a ManualClock.
class RunningTips {
 public:
  explicit RunningTips(gfx::Rect frame = {100, 100, 500, 400})
      : app_("application/x-vnd.ngui-tool-tip-test") {
    Clock::set_default(&clock_);
    text::TextSystem::set_default(&text_);
    app_.set_pulse_rate(Clock::Time::zero());
    auto platform = std::make_unique<FakePlatform>();
    platform_ = platform.get();
    EXPECT_TRUE(app_.use_platform(std::move(platform)).has_value());
    runner_ = std::thread([this] { (void)app_.run(); });
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (platform::extension::current() == nullptr &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::yield();
    }
    auto window = std::make_unique<TipWindow>(frame);
    EXPECT_TRUE(
        window->use_backend(std::make_unique<PixelBackend>()).has_value());
    window->show();
    window_ = *Looper::run(std::move(window));
  }

  ~RunningTips() {
    (void)window_.send_message(msg_quit_requested);
    (void)window_.wait_for_looper_quit(5s);
    (void)app_messenger().send_message(msg_quit_requested);
    runner_.join();
    text::TextSystem::set_default(nullptr);
    Clock::set_default(nullptr);
  }
  RunningTips(const RunningTips&) = delete;
  RunningTips& operator=(const RunningTips&) = delete;
  RunningTips(RunningTips&&) = delete;
  RunningTips& operator=(RunningTips&&) = delete;

  // The mouse moved to \a where in the window's content area.
  void move(gfx::Point where, bool exited = false) {
    Message message(msg_mouse_moved);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", 0);
    if (exited) {
      (void)message.add_bool("be:exited", true);
    }
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void key(char byte) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", std::string(1, byte));
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void send(std::uint32_t what) {
    EXPECT_TRUE(window_.send_message(what).has_value());
  }

  // The popups close_popup() gave back when asked for each one.
  std::int32_t close_all() {
    Message reply;
    EXPECT_TRUE(
        window_.send_message(Message(msg_close_all), &reply, 5s).has_value());
    return reply.get_int32("given", -1);
  }

  // Time passes, after the window handled what was sent to it; what the
  // time ran has been handled when this returns.
  void wait(Clock::Time duration) {
    (void)ask();
    clock_.advance(duration);
    (void)ask();
  }

  TipState ask() {
    // Twice: the first answer may come before the messages the window
    // posted to itself.
    Message reply;
    (void)window_.send_message(Message(msg_ask), &reply);
    (void)window_.send_message(Message(msg_ask), &reply);
    TipState state;
    state.popups = reply.get_int32("popups", -1);
    state.frame = reply.get_rect("frame", {});
    state.text = reply.get_string("text", "");
    state.text_frame = reply.get_rect("textFrame", {});
    return state;
  }

  // Sends \a message to the last tooltip popup made on the platform, as
  // the window system would; false if there is none.
  bool send_to_tip(const Message& message) {
    const std::vector<test::FakeWindow*> windows = platform_->windows();
    test::FakeWindow* tip = nullptr;
    for (test::FakeWindow* window : windows) {
      if (window->is_tool_tip()) {
        tip = window;
      }
    }
    if (tip == nullptr) {
      return false;
    }
    tip->send(message);
    return true;
  }

  // Whether the last window made on the platform is a tooltip popup.
  bool last_is_tool_tip() {
    const std::vector<test::FakeWindow*> windows = platform_->windows();
    return !windows.empty() && windows.back()->is_popup() &&
           windows.back()->is_tool_tip();
  }

 private:
  ManualClock clock_;
  test::FixedTextSystem text_;
  Application app_;
  FakePlatform* platform_ = nullptr;
  std::thread runner_;
  Messenger window_;
};

TEST(ToolTipTest, TipsAndTheManagerHaveHaikusDefaults) {
  // What is tested: A new TextToolTip, its text changed; one of two
  // lines; a view given a text twice, then an empty one; the manager's
  // delays set beyond their limits.
  // Success criteria: Haiku's defaults: right of and below the mouse
  // (alignment Right, Bottom), at the big spacing (ceil(11 · 1.8) = 20)
  // in both directions, not sticky; the content is a read-only text view
  // without word wrap, not scrolled (also with two lines, where turning
  // off word wrap scrolled to the caret). A second text changes the view's text
  // tooltip instead of making a new one; an empty text removes it. The show
  // delay stays within 10 ms .. 3 s (750 ms by default), the hide delay within
  // 0 .. 500 ms (50 ms by default).
  // Why it matters: Applications rely on Haiku's defaults and limits.
  //
  // Given
  test::FixedTextSystem fixed;
  text::TextSystem::set_default(&fixed);
  widgets::TextToolTip tip("Hello");
  const widgets::TextToolTip two_lines("One\nTwo");
  View view({0, 0, 10, 10}, "view", ResizingMode{}, ViewFlags{});
  const Clock::Time show_delay = widgets::ToolTipManager::show_delay();
  const Clock::Time hide_delay = widgets::ToolTipManager::hide_delay();

  // When
  tip.set_text("Changed");
  view.set_tool_tip("First");
  const std::shared_ptr<widgets::ToolTip> first = view.tool_tip();
  view.set_tool_tip("Second");
  const std::shared_ptr<widgets::ToolTip> second = view.tool_tip();
  view.set_tool_tip("");
  widgets::ToolTipManager::set_show_delay(1ms);
  const Clock::Time shortest_show = widgets::ToolTipManager::show_delay();
  widgets::ToolTipManager::set_show_delay(5s);
  const Clock::Time longest_show = widgets::ToolTipManager::show_delay();
  widgets::ToolTipManager::set_hide_delay(-1ms);
  const Clock::Time shortest_hide = widgets::ToolTipManager::hide_delay();
  widgets::ToolTipManager::set_hide_delay(1s);
  const Clock::Time longest_hide = widgets::ToolTipManager::hide_delay();
  widgets::ToolTipManager::set_show_delay(show_delay);
  widgets::ToolTipManager::set_hide_delay(hide_delay);

  // Then
  EXPECT_EQ(tip.alignment(),
            (layout::Alignment{layout::HorizontalAlignment::right,
                               layout::VerticalAlignment::bottom}));
  EXPECT_EQ(tip.mouse_relative_location(), (gfx::Point{20, 20}));
  EXPECT_FALSE(tip.is_sticky());
  auto* text = dynamic_cast<widgets::TextView*>(tip.view());
  ASSERT_NE(text, nullptr);
  EXPECT_FALSE(text->is_editable());
  EXPECT_FALSE(text->does_word_wrap());
  EXPECT_EQ(text->bounds().x0, 0);
  EXPECT_EQ(two_lines.view()->bounds().x0, 0);
  EXPECT_EQ(two_lines.view()->bounds().y0, 0);
  EXPECT_EQ(tip.text(), "Changed");
  EXPECT_EQ(first, second);
  EXPECT_EQ(dynamic_cast<widgets::TextToolTip*>(second.get())->text(),
            "Second");
  EXPECT_EQ(view.tool_tip(), nullptr);
  EXPECT_EQ(show_delay, 750ms);
  EXPECT_EQ(hide_delay, 50ms);
  EXPECT_EQ(shortest_show, 10ms);
  EXPECT_EQ(longest_show, 3s);
  EXPECT_EQ(shortest_hide, 0ms);
  EXPECT_EQ(longest_hide, 500ms);
  text::TextSystem::set_default(nullptr);
}

TEST(ToolTipTest, ARestingMouseShowsTheTip) {
  // What is tested: In a window at (100, 100) on the screen, the mouse
  // moved to (20, 20) over a view with the tooltip "Hello" and resting
  // 749 ms, then 1 ms more; separately, resting over a view without a
  // tooltip.
  // Success criteria: Nothing shows before the show delay (750 ms). Then
  // a tooltip popup of the window shows "Hello": made as a tooltip of the
  // platform (no input). Its content starts 20 pixels right of and below
  // the mouse at (120, 120) on the screen, its border a pixel outside:
  // at (139, 139). It is the text view's preferred size (the text, 5 · 7
  // = 35 wide, and its insets) with half the item spacing (6) and the
  // border around it. Not editable, the text view gets the height for its
  // width (the text without insets, as in Haiku), centered: 2 pixels less,
  // one lower. Over a view without a tooltip nothing shows.
  // Why it matters: This is when and where Haiku shows tooltips.
  //
  // Given
  RunningTips tips;

  // When
  tips.move({70, 70});
  tips.wait(750ms);
  const TipState none = tips.ask();
  tips.move({20, 20});
  tips.wait(749ms);
  const TipState early = tips.ask();
  tips.wait(1ms);
  const TipState shown = tips.ask();
  const bool tooltip_window = tips.last_is_tool_tip();

  // Then
  EXPECT_EQ(none.popups, 0);
  EXPECT_EQ(early.popups, 0);
  ASSERT_EQ(shown.popups, 1);
  EXPECT_EQ(shown.text, "Hello");
  EXPECT_TRUE(tooltip_window);
  EXPECT_EQ(shown.frame.x0, 139);
  EXPECT_EQ(shown.frame.y0, 139);
  EXPECT_EQ(shown.text_frame.x0, 7);
  EXPECT_EQ(shown.text_frame.y0, 8);
  EXPECT_EQ(shown.frame.width(), shown.text_frame.width() + 14);
  EXPECT_EQ(shown.frame.height(), shown.text_frame.height() + 2 + 14);
  EXPECT_GE(shown.text_frame.width(), 35);
}

TEST(ToolTipTest, TheMouseOverTheTipClosesItOrMovesIt) {
  // What is tested: The tooltip "Hello" shown, then a click and a move
  // the window system sends to the tooltip's own popup; then the sticky
  // tooltip "Follow" shown and a move sent to its popup.
  // Success criteria: The click is ignored (the tip stays); the move over
  // "Hello" closes it; the sticky tip stays and follows the mouse to a
  // new place.
  // Why it matters: A tooltip takes no input, but a window system may
  // still send the mouse to it when the user is fast enough; as Haiku's
  // ToolTipView::MouseMoved() it then gets out of the way or follows.
  //
  // Given
  RunningTips tips;
  Message click(msg_mouse_down);
  (void)click.add_point("where", {2, 2});
  (void)click.add_int32("buttons", 1);
  Message over(msg_mouse_moved);
  (void)over.add_point("where", {3, 3});
  (void)over.add_int32("buttons", 0);

  // When
  tips.move({20, 20});
  tips.wait(750ms);
  const TipState shown = tips.ask();
  const bool clicked = tips.send_to_tip(click);
  const TipState after_click = tips.ask();
  const bool moved = tips.send_to_tip(over);
  const TipState after_move = tips.ask();
  tips.move({20, 120});
  tips.wait(750ms);
  const TipState sticky = tips.ask();
  const bool sticky_moved = tips.send_to_tip(over);
  const TipState followed = tips.ask();

  // Then
  EXPECT_EQ(shown.popups, 1);
  EXPECT_TRUE(clicked);
  EXPECT_EQ(after_click.popups, 1);
  EXPECT_TRUE(moved);
  EXPECT_EQ(after_move.popups, 0);
  ASSERT_EQ(sticky.popups, 1);
  EXPECT_EQ(sticky.text, "Follow");
  EXPECT_TRUE(sticky_moved);
  ASSERT_EQ(followed.popups, 1);
  EXPECT_NE(followed.frame.x0, sticky.frame.x0);
}

TEST(ToolTipTest, MovesAndKeysHideTheTip) {
  // What is tested: The tooltip of the view at (10, 10) shown; the mouse
  // moved a pixel, then 49 ms and 1 ms pass; shown again and a key
  // pressed; shown again, the mouse moved and the tip shown again within
  // the hide delay (delays of 10 ms and 500 ms).
  // Success criteria: A move hides the tip after the hide delay (50 ms):
  // still there after 49 ms, gone after 50. A key hides it likewise. Shown
  // again while hidden, it stays.
  // Why it matters: A tooltip must not get in the way of the work; Haiku
  // hides it on every move and key.
  //
  // Given
  RunningTips tips;
  tips.move({20, 20});
  tips.wait(750ms);

  // When
  tips.move({21, 20});
  tips.wait(49ms);
  const TipState moved = tips.ask();
  tips.wait(1ms);
  const TipState gone = tips.ask();
  tips.wait(750ms);
  const TipState again = tips.ask();
  tips.key('a');
  tips.wait(50ms);
  const TipState keyed = tips.ask();
  widgets::ToolTipManager::set_show_delay(10ms);
  widgets::ToolTipManager::set_hide_delay(500ms);
  tips.move({22, 20});
  tips.wait(10ms);
  tips.move({23, 20});
  tips.wait(10ms);
  tips.wait(499ms);
  const TipState kept = tips.ask();
  widgets::ToolTipManager::set_show_delay(750ms);
  widgets::ToolTipManager::set_hide_delay(50ms);

  // Then
  EXPECT_EQ(moved.popups, 1);
  EXPECT_EQ(gone.popups, 0);
  EXPECT_EQ(again.popups, 1);
  EXPECT_EQ(keyed.popups, 0);
  EXPECT_EQ(kept.popups, 1);
  EXPECT_EQ(kept.text, "Hello");
}

TEST(ToolTipTest, TheTipsPopupClosesOnlyWithTheTip) {
  // What is tested: The tooltip of the view at (10, 10) shown; the window
  // asks close_popup() for every popup; the mouse rests on the view again.
  // Success criteria: close_popup() gives no popup back: the tip stays
  // shown, and shown again after the rest, with "Hello".
  // Why it matters: The tooltip keeps a pointer to its popup; closed by
  // the application, the next rest on the view used freed memory.
  //
  // Given
  RunningTips tips;
  tips.move({20, 20});
  tips.wait(750ms);
  const TipState shown = tips.ask();

  // When
  const std::int32_t given = tips.close_all();
  const TipState after = tips.ask();
  tips.move({20, 20});
  tips.wait(750ms);
  const TipState again = tips.ask();

  // Then
  EXPECT_EQ(shown.popups, 1);
  EXPECT_EQ(given, 0);
  EXPECT_EQ(after.popups, 1);
  EXPECT_EQ(again.popups, 1);
  EXPECT_EQ(again.text, "Hello");
}

TEST(ToolTipTest, AStickyTipFollowsUntilTheMouseLeaves) {
  // What is tested: The sticky tooltip "Follow" of the view at (10, 110)
  // shown with the mouse at (20, 120); the mouse moved to (30, 125), a key
  // pressed; then the mouse moved out of the view to (20, 150); shown
  // again and the window's mouse leaving it; shown again and its tooltip
  // removed.
  // Success criteria: The sticky tip moves with the mouse by (10, 5) and
  // stays on the key. Leaving the view hides it, after the hide delay.
  // Leaving the window hides it too, and removing the tooltip from the
  // view.
  // Why it matters: Sticky tooltips (Haiku's SetSticky()) follow the mouse
  // over their view and must still go away.
  //
  // Given
  RunningTips tips;
  tips.move({20, 120});
  tips.wait(750ms);
  const TipState shown = tips.ask();

  // When
  tips.move({30, 125});
  tips.key('a');
  tips.wait(50ms);
  const TipState followed = tips.ask();
  tips.move({20, 150});
  tips.wait(50ms);
  const TipState left = tips.ask();
  tips.move({20, 120});
  tips.wait(750ms);
  tips.move({500, 120}, true);
  tips.wait(50ms);
  const TipState outside = tips.ask();
  tips.move({20, 120});
  tips.wait(750ms);
  const TipState shown_again = tips.ask();
  tips.send(msg_remove_tip);
  tips.wait(50ms);
  const TipState removed = tips.ask();

  // Then
  ASSERT_EQ(shown.popups, 1);
  EXPECT_EQ(shown.text, "Follow");
  ASSERT_EQ(followed.popups, 1);
  EXPECT_EQ(followed.frame.x0, shown.frame.x0 + 10);
  EXPECT_EQ(followed.frame.y0, shown.frame.y0 + 5);
  EXPECT_EQ(left.popups, 0);
  EXPECT_EQ(outside.popups, 0);
  EXPECT_EQ(shown_again.popups, 1);
  EXPECT_EQ(removed.popups, 0);
}

TEST(ToolTipTest, TipsComeFromTheViewUnderTheMouse) {
  // What is tested: The mouse resting over a child without a tooltip in a
  // view without one, and in a view with "Parent"; over the left and then
  // the right half of a view whose get_tool_tip_at() gives "Left" and
  // "Right"; over the view with "Hello", which is then removed from the
  // window.
  // Success criteria: Without any tooltip nothing shows; a child without
  // one shows its parent's (msg_mouse_idle goes on to the parent). The halves
  // show their own tips: moving to the right half hides "Left", and
  // resting there shows "Right". A tip closes at once when its view
  // leaves the window.
  // Why it matters: Lists and other views with items give a tooltip per
  // item (get_tool_tip_at()); a tip must not outlive its view.
  //
  // Given
  RunningTips tips;

  // When
  tips.move({20, 70});
  tips.wait(750ms);
  const TipState none = tips.ask();
  tips.move({20, 220});
  tips.wait(750ms);
  const TipState parent = tips.ask();
  tips.move({20, 170});
  tips.wait(750ms);
  const TipState left = tips.ask();
  tips.move({100, 170});
  tips.wait(750ms);
  const TipState right = tips.ask();
  tips.move({20, 20});
  tips.wait(750ms);
  const TipState hello = tips.ask();
  tips.send(msg_detach);
  const TipState detached = tips.ask();

  // Then
  EXPECT_EQ(none.popups, 0);
  EXPECT_EQ(parent.text, "Parent");
  EXPECT_EQ(left.text, "Left");
  EXPECT_EQ(right.popups, 1);
  EXPECT_EQ(right.text, "Right");
  EXPECT_EQ(hello.text, "Hello");
  EXPECT_EQ(detached.popups, 0);
}

TEST(ToolTipTest, AtTheScreensEdgeTheTipGoesToTheOtherSide) {
  // What is tested: A window filling the bottom right of the 800 × 600
  // screen, (500, 400, 800, 600); the mouse resting at (290, 190) in it,
  // (790, 590) on the screen, over a view with the tooltip "Corner".
  // Success criteria: Right of the mouse the tip does not fit: its
  // content ends 2 pixels inside the screen (Haiku's inclusive right edge
  // 799 less 2: 797, so 798 as a pixel count), the border a pixel
  // further. Below it does not fit either: it goes above, its
  // content ending 20 pixels above the mouse (570), the border a pixel
  // lower.
  // Why it matters: Haiku keeps tooltips on the screen, on the other side
  // of the mouse if needed.
  //
  // Given
  RunningTips tips({500, 400, 800, 600});

  // When
  tips.move({290, 190});
  tips.wait(750ms);
  const TipState shown = tips.ask();

  // Then
  ASSERT_EQ(shown.popups, 1);
  EXPECT_EQ(shown.text, "Corner");
  EXPECT_EQ(shown.frame.x1, 798 + 1);
  EXPECT_EQ(shown.frame.y1, 570 + 1 + 1);
}

}  // namespace
