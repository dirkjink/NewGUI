/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/widgets/group_box.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/clock.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/layout/layout_builder.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/layout/split_view.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/scroll_view.hpp>
#include <libngui/widgets/tab_view.hpp>
#include <libngui/window.hpp>

namespace {

using namespace ngui;
using namespace std::chrono_literals;

// A view for a layout with explicit sizes: minimum 50 × 20, preferred
// 80 × 30, maximum 200 × 100.
std::unique_ptr<View> sized_child() {
  auto child = std::make_unique<View>("child");
  child->set_explicit_min_size({50, 20});
  child->set_explicit_preferred_size({80, 30});
  child->set_explicit_max_size({200, 100});
  return child;
}

TEST(BoxTest, SizesAddTheBorderAndTheLabel) {
  // What is tested: The sizes of boxes around a child of minimum 50 × 20,
  // preferred 80 × 30, maximum 200 × 100, with the placeholder font
  // (ascent 9, descent 3, 7.2 px per character): fancy with the label
  // "Options"; plain without label; fancy without child and label.
  // Success criteria: The label box is Haiku's (6, 0, 14 + 50.4, 9),
  // half-open (6, 0, 65.4, 10); the label is 9 + 3 + 1 = 13 high and sets
  // the top inset. So the fancy box adds 6 × 16: minimum 56 × 36, but at
  // least 65.4 + 3 = 68.4 wide for the label; preferred 86 × 46; maximum
  // 206 × 116. The plain box adds 2 × 2: 52 × 22, 82 × 32, 202 × 102.
  // The empty fancy box is 6 × 6 at least, unlimited at most. The top
  // border of the labeled box is 4.5 down (half the label box).
  // Why it matters: Haiku's preference panels group their controls in
  // boxes sized by these formulas.
  //
  // Given
  widgets::GroupBox fancy("fancy", ViewFlag::will_draw, BorderStyle::fancy,
                          sized_child());
  widgets::GroupBox plain("plain", ViewFlag::will_draw, BorderStyle::plain,
                          sized_child());
  widgets::GroupBox empty(BorderStyle::fancy);

  // When
  fancy.set_label("Options");

  // Then
  EXPECT_EQ(fancy.min_size(), (gfx::Size{68.4F, 36}));
  EXPECT_EQ(fancy.preferred_size(), (gfx::Size{86, 46}));
  EXPECT_EQ(fancy.max_size(), (gfx::Size{206, 116}));
  EXPECT_FLOAT_EQ(fancy.top_border_offset(), 4.5F);
  EXPECT_EQ(fancy.label(), "Options");
  EXPECT_EQ(plain.min_size(), (gfx::Size{52, 22}));
  EXPECT_EQ(plain.preferred_size(), (gfx::Size{82, 32}));
  EXPECT_EQ(plain.max_size(), (gfx::Size{202, 102}));
  EXPECT_EQ(empty.min_size(), (gfx::Size{6, 6}));
  EXPECT_EQ(empty.max_size(),
            (gfx::Size{layout::size_unlimited, layout::size_unlimited}));
  EXPECT_FLOAT_EQ(empty.top_border_offset(), 0);
}

TEST(BoxTest, LayoutPlacesTheChildAndTheLabelView) {
  // What is tested: A fancy box 100 × 50 in a window with the label view
  // a check box "Enable" and a child for a layout of maximum 200 × 100,
  // laid out; a box for a layout and a box at a frame, each with a child
  // at a frame (20, 20, 60, 40).
  // Success criteria: The check box is at (10, 0) at its preferred size;
  // its height, 19, sets the top inset. The child fills the inner frame,
  // as it may grow: (3, 19, 97, 47). A child at a frame is only moved to
  // the inner frame's corner (3, 3), keeping its size; a box at a frame
  // does no layout, as in Haiku, and leaves it where it is.
  // Why it matters: Boxes with a check box as label (enable a group of
  // settings) are common in Haiku's preferences.
  //
  // Given
  Window window({0, 0, 300, 200}, "boxes");
  auto* box = dynamic_cast<widgets::GroupBox*>(
      window.add_child(std::make_unique<widgets::GroupBox>("box")));
  auto check_box =
      std::make_unique<widgets::CheckBox>("enable", "Enable", nullptr);
  const gfx::Size check_size = check_box->preferred_size();
  (void)box->set_label(std::move(check_box));
  View* child = box->add_child(sized_child());
  box->resize_to(100, 50);
  const auto frame_child = [] {
    return std::make_unique<View>(gfx::Rect{20, 20, 60, 40}, "framed child",
                                  follow_left_top, ViewFlag::will_draw);
  };
  auto* laid_out = dynamic_cast<widgets::GroupBox*>(
      window.add_child(std::make_unique<widgets::GroupBox>("laid out")));
  View* moved_child = laid_out->add_child(frame_child());
  auto* framed = dynamic_cast<widgets::GroupBox*>(window.add_child(
      std::make_unique<widgets::GroupBox>(gfx::Rect{0, 60, 100, 110})));
  View* kept_child = framed->add_child(frame_child());

  // When
  box->layout(true);
  laid_out->layout(true);
  framed->layout(true);

  // Then
  EXPECT_EQ(check_size.h, 19);
  EXPECT_EQ(box->label_view()->frame(),
            (gfx::Rect{10, 0, 10 + check_size.w, 19}));
  EXPECT_EQ(box->inner_frame(), (gfx::Rect{3, 19, 97, 47}));
  EXPECT_EQ(child->frame(), (gfx::Rect{3, 19, 97, 47}));
  EXPECT_EQ(moved_child->frame(), (gfx::Rect{3, 3, 43, 23}));
  EXPECT_EQ(kept_child->frame(), (gfx::Rect{20, 20, 60, 40}));
}

TEST(BoxTest, TheLabelViewStaysOutOfTheLayout) {
  // What is tested: A box with a check box as label view gets a group
  // layout with one view; then the label is replaced by a string.
  // Success criteria: The layout has one item, the label view is not in
  // it but still the first child. The label string removes and destroys
  // the label view: one child left.
  // Why it matters: In Haiku the label view landed in the layout and
  // counted for its size; here it is only ever placed by the box.
  //
  // Given
  widgets::GroupBox box("box");
  (void)box.set_label(
      std::make_unique<widgets::CheckBox>("enable", "Enable", nullptr));
  View* label_view = box.label_view();

  // When
  box.set_layout(
      std::make_unique<layout::GroupLayout>(layout::Orientation::vertical));
  box.add_child(sized_child());

  // Then
  EXPECT_EQ(box.get_layout()->count_items(), 1);
  EXPECT_EQ(box.child_at(0), label_view);
  EXPECT_EQ(box.count_children(), 2);
  box.set_label("Text");
  EXPECT_EQ(box.label_view(), nullptr);
  EXPECT_EQ(box.count_children(), 1);
}

// What the scroll tests ask a running window: the value of the scroll bar
// "bar" and the top left corner of the bounds of the view "target".
constexpr std::uint32_t msg_ask = four_char_code("ASK ");

class ScrollWindow : public Window {
 public:
  ScrollWindow() : Window({0, 0, 300, 200}, "scrolling") {}

  void message_received(Message* message) override {
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    auto* bar = dynamic_cast<widgets::ScrollBar*>(find_view("bar"));
    (void)reply.add_float("value", bar->value());
    (void)reply.add_point("scroll", {find_view("target")->bounds().x0,
                                     find_view("target")->bounds().y0});
    (void)message->send_reply(reply);
  }
};

Message event(std::uint32_t what, gfx::Point where, std::int32_t buttons = 0,
              ModifierFlags modifiers = {}) {
  Message message(what);
  (void)message.add_point("where", where);
  (void)message.add_int32("buttons", buttons);
  (void)message.add_int32("modifiers",
                          static_cast<std::int32_t>(modifiers.raw()));
  return message;
}

Message wheel(float delta_y, ModifierFlags modifiers = {}) {
  Message message(msg_mouse_wheel_changed);
  (void)message.add_float("be:wheel_delta_x", 0);
  (void)message.add_float("be:wheel_delta_y", delta_y);
  (void)message.add_int32("modifiers",
                          static_cast<std::int32_t>(modifiers.raw()));
  return message;
}

float ask_value(const Messenger& window) {
  Message reply;
  EXPECT_TRUE(window.send_message(Message(msg_ask), &reply).has_value());
  return reply.get_float("value", -1);
}

TEST(ScrollBarTest, SizesFollowHaikusFormula) {
  // What is tested: The sizes of a vertical and a horizontal scroll bar
  // with Haiku's default settings and the placeholder font (size 12).
  // Success criteria: Across, the look's scroll bar width 14 plus 1 = 15
  // pixels; along, two arrows of 14 and two minimal thumbs of 15 plus 1 =
  // 59 at least, unlimited at most.
  // Why it matters: Scroll views and layouts place scroll bars by these
  // sizes.
  //
  // Given
  widgets::ScrollBar vertical("vertical", nullptr, 0, 100,
                              layout::Orientation::vertical);
  widgets::ScrollBar horizontal("horizontal", nullptr, 0, 100,
                                layout::Orientation::horizontal);

  // When / Then
  EXPECT_EQ(widgets::get_scroll_bar_info(), widgets::ScrollBarInfo{});
  EXPECT_EQ(vertical.min_size(), (gfx::Size{15, 59}));
  EXPECT_EQ(vertical.preferred_size(), (gfx::Size{15, 59}));
  EXPECT_EQ(vertical.max_size(), (gfx::Size{15, layout::size_unlimited}));
  EXPECT_EQ(horizontal.min_size(), (gfx::Size{59, 15}));
  EXPECT_EQ(horizontal.max_size(), (gfx::Size{layout::size_unlimited, 15}));
  EXPECT_FALSE(widgets::set_scroll_bar_info({.min_knob_size = 8}).has_value());
}

TEST(ScrollBarTest, ValueAndTargetFollowEachOther) {
  // What is tested: A vertical scroll bar from 0 to 1000 with a target
  // view: set_value() beyond the range and fractional; the target scrolled
  // itself beyond the range; set_range() below the value; set_steps().
  // Success criteria: The value is kept within the range and rounded:
  // 2000 is 1000, -5 is 0, 10.4 is 10; the target's bounds follow every
  // value. scroll_to(0, 2000) on the target stops at 1000 and moves the
  // bar too. A range 0 .. 300 pulls value and target back to 300. Steps
  // are rounded. Without a target, the view's own scroll bar is nullptr.
  // Why it matters: The bar and its target are one piece of state; Haiku
  // keeps them in sync from both sides.
  //
  // Given
  View target({0, 0, 100, 100}, "target", follow_left_top, ViewFlag::will_draw);
  widgets::ScrollBar bar({0, 0, 15, 100}, "bar", &target, 0, 1000,
                         layout::Orientation::vertical);

  // When / Then
  EXPECT_EQ(target.scroll_bar(layout::Orientation::vertical), &bar);
  EXPECT_EQ(target.scroll_bar(layout::Orientation::horizontal), nullptr);
  bar.set_value(2000);
  EXPECT_FLOAT_EQ(bar.value(), 1000);
  EXPECT_FLOAT_EQ(target.bounds().y0, 1000);
  bar.set_value(-5);
  EXPECT_FLOAT_EQ(bar.value(), 0);
  bar.set_value(10.4F);
  EXPECT_FLOAT_EQ(bar.value(), 10);
  EXPECT_FLOAT_EQ(target.bounds().y0, 10);
  target.scroll_to({0, 2000});
  EXPECT_FLOAT_EQ(target.bounds().y0, 1000);
  EXPECT_FLOAT_EQ(bar.value(), 1000);
  bar.set_range(0, 300);
  EXPECT_FLOAT_EQ(bar.value(), 300);
  EXPECT_FLOAT_EQ(target.bounds().y0, 300);
  bar.set_steps(2.4F, 20.6F);
  float small = 0;
  float large = 0;
  bar.get_steps(&small, &large);
  EXPECT_FLOAT_EQ(small, 2);
  EXPECT_FLOAT_EQ(large, 21);
  bar.set_target(static_cast<View*>(nullptr));
  EXPECT_EQ(target.scroll_bar(layout::Orientation::vertical), nullptr);
}

TEST(ScrollBarTest, ClicksAndDragsChangeTheValue) {
  // What is tested: A vertical scroll bar 15 × 100 from 0 to 1000 in a
  // running window: a click on the down arrow, on it with Shift, below
  // the thumb, three on the up arrow with Shift, a drag of the thumb by
  // 14 pixels, a click with the secondary button.
  // Success criteria: Haiku's geometry: inside the border the buttons are
  // 13 high; the thumb is 15 high (the minimal knob) at y 15 for 0. An
  // arrow adds the small step 1, with Shift the large step 10, the empty
  // area the large step; the up arrow goes back down to 0, not below.
  // Dragging the thumb from 20 to 34 puts its top at
  // 29: (29 - 12) / 56 · 1001 = 304. The secondary button at y 26 centers
  // the thumb there: (26 - 7 - 12) / 56 · 1001 = 125.
  // Why it matters: This is how users scroll; the numbers are Haiku's.
  //
  // Given
  auto owned = std::make_unique<ScrollWindow>();
  View* target = owned->add_child(
      std::make_unique<View>(gfx::Rect{20, 0, 120, 100}, "target",
                             follow_left_top, ViewFlag::will_draw));
  owned->add_child(std::make_unique<widgets::ScrollBar>(
      gfx::Rect{0, 0, 15, 100}, "bar", target, 0.0F, 1000.0F,
      layout::Orientation::vertical));
  const Messenger window = *Looper::run(std::move(owned));
  const auto send = [&](const Message& message) {
    EXPECT_TRUE(window.send_message(message).has_value());
  };

  // When / Then
  send(event(msg_mouse_down, {7, 92}, 1));
  send(event(msg_mouse_up, {7, 92}));
  EXPECT_FLOAT_EQ(ask_value(window), 1);
  send(event(msg_mouse_down, {7, 92}, 1, Modifier::shift));
  send(event(msg_mouse_up, {7, 92}));
  EXPECT_FLOAT_EQ(ask_value(window), 11);
  send(event(msg_mouse_down, {7, 60}, 1));
  send(event(msg_mouse_up, {7, 60}));
  EXPECT_FLOAT_EQ(ask_value(window), 21);
  for (int i = 0; i < 3; i++) {
    send(event(msg_mouse_down, {7, 5}, 1, Modifier::shift));
    send(event(msg_mouse_up, {7, 5}));
  }
  EXPECT_FLOAT_EQ(ask_value(window), 0);
  send(event(msg_mouse_down, {7, 20}, 1));
  send(event(msg_mouse_moved, {7, 34}, 1));
  send(event(msg_mouse_up, {7, 34}));
  EXPECT_FLOAT_EQ(ask_value(window), 304);
  send(event(msg_mouse_down, {7, 26}, 2));
  send(event(msg_mouse_up, {7, 26}));
  EXPECT_FLOAT_EQ(ask_value(window), 125);
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
}

TEST(ScrollBarTest, DoubleArrowsSitAtBothEnds) {
  // What is tested: With double arrows in the scroll bar settings, a
  // horizontal scroll bar 200 × 15 from 0 to 100 in a running window:
  // clicks on the second arrow from the left, the second from the right,
  // the last one and the first one. A second bar of 90 × 15, too short
  // for double arrows, clicked where the second arrow from the right
  // would be.
  // Success criteria: Inside the border the buttons are 13 wide: at the
  // left (1 .. 14) left and (14 .. 27) right, at the right (172 .. 185)
  // left and (185 .. 198) right. The clicks give 1, 0, 1, 0. The short
  // bar (90 is not more than 4 · 16 + 2 · 15 = 94) has single arrows:
  // the click at 66 (the left arrow at 62 .. 75 with double arrows) hits
  // the empty area right of the thumb and pages by the large step 10.
  // Why it matters: Haiku users can turn on double arrows; clicks must
  // hit what the scroll bar draws.
  //
  // Given
  const widgets::ScrollBarInfo saved = widgets::get_scroll_bar_info();
  widgets::ScrollBarInfo info = saved;
  info.double_arrows = true;
  ASSERT_TRUE(widgets::set_scroll_bar_info(info).has_value());
  auto owned = std::make_unique<ScrollWindow>();
  View* target = owned->add_child(
      std::make_unique<View>(gfx::Rect{0, 20, 200, 120}, "target",
                             follow_left_top, ViewFlag::will_draw));
  owned->add_child(std::make_unique<widgets::ScrollBar>(
      gfx::Rect{0, 0, 200, 15}, "bar", target, 0.0F, 100.0F,
      layout::Orientation::horizontal));
  const Messenger window = *Looper::run(std::move(owned));
  auto short_owned = std::make_unique<ScrollWindow>();
  View* short_target = short_owned->add_child(
      std::make_unique<View>(gfx::Rect{0, 20, 90, 120}, "target",
                             follow_left_top, ViewFlag::will_draw));
  short_owned->add_child(std::make_unique<widgets::ScrollBar>(
      gfx::Rect{0, 0, 90, 15}, "bar", short_target, 0.0F, 100.0F,
      layout::Orientation::horizontal));
  const Messenger short_window = *Looper::run(std::move(short_owned));
  ASSERT_TRUE(widgets::set_scroll_bar_info(saved).has_value());
  const auto click = [](const Messenger& to, float x) {
    EXPECT_TRUE(to.send_message(event(msg_mouse_down, {x, 7}, 1)).has_value());
    EXPECT_TRUE(to.send_message(event(msg_mouse_up, {x, 7})).has_value());
    return ask_value(to);
  };

  // When
  std::vector<float> values;
  for (const float x : {20.0F, 178.0F, 190.0F, 7.0F}) {
    values.push_back(click(window, x));
  }
  const float paged = click(short_window, 66);

  // Then
  EXPECT_EQ(values, (std::vector<float>{1, 0, 1, 0}));
  EXPECT_FLOAT_EQ(paged, 10);
  for (const Messenger& running : {window, short_window}) {
    ASSERT_TRUE(running.send_message(msg_quit_requested).has_value());
    ASSERT_TRUE(running.wait_for_looper_quit(5s).has_value());
  }
}

TEST(ScrollBarTest, AHeldArrowRepeatsAfterTheDelay) {
  // What is tested: The down arrow of a scroll bar in a running window
  // held with a ManualClock as the default clock, the time advanced by
  // 299 ms, then to 400 ms, then released and advanced again.
  // Success criteria: The press steps once (1). Until 300 ms nothing more
  // happens; from 300 ms on every 25 ms one step: at 400 ms 1 + 5 = 6.
  // After the release the value stays.
  // Why it matters: Holding an arrow scrolls on, after Haiku's delay of
  // 300 ms and at its pace; the clock makes it testable (M22).
  //
  // Given
  ManualClock clock;
  Clock::set_default(&clock);
  auto owned = std::make_unique<ScrollWindow>();
  View* target = owned->add_child(
      std::make_unique<View>(gfx::Rect{20, 0, 120, 100}, "target",
                             follow_left_top, ViewFlag::will_draw));
  owned->add_child(std::make_unique<widgets::ScrollBar>(
      gfx::Rect{0, 0, 15, 100}, "bar", target, 0.0F, 1000.0F,
      layout::Orientation::vertical));
  const Messenger window = *Looper::run(std::move(owned));

  // When
  ASSERT_TRUE(
      window.send_message(event(msg_mouse_down, {7, 92}, 1)).has_value());
  const float pressed = ask_value(window);
  clock.advance(299ms);
  const float before_delay = ask_value(window);
  clock.advance(101ms);
  const float held = ask_value(window);
  ASSERT_TRUE(window.send_message(event(msg_mouse_up, {7, 92})).has_value());
  (void)ask_value(window);
  clock.advance(100ms);
  const float released = ask_value(window);
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  Clock::set_default(nullptr);

  // Then
  EXPECT_FLOAT_EQ(pressed, 1);
  EXPECT_FLOAT_EQ(before_delay, 1);
  EXPECT_FLOAT_EQ(held, 6);
  EXPECT_FLOAT_EQ(released, 6);
}

TEST(ScrollBarTest, TheWheelScrollsTheViewUnderTheMouse) {
  // What is tested: The mouse wheel in a running window over a target
  // with a vertical scroll bar (small step 1, large step 10), with and
  // without Shift; over a child of the target that has no scroll bar;
  // over the scroll bar itself.
  // Success criteria: Two wheel steps scroll by 2 · 3 small steps = 6,
  // with Shift by 2 large steps = 20. The child passes the wheel on to
  // its parent, the target: another 6. The bar itself scrolls by 6 once
  // (Haiku passed it on to the parents as well).
  // Why it matters: The wheel is the most common way to scroll.
  //
  // Given
  auto owned = std::make_unique<ScrollWindow>();
  View* target = owned->add_child(
      std::make_unique<View>(gfx::Rect{20, 0, 120, 100}, "target",
                             follow_left_top, ViewFlag::will_draw));
  target->add_child(std::make_unique<View>(gfx::Rect{50, 50, 90, 90}, "child",
                                           follow_left_top,
                                           ViewFlag::will_draw));
  owned->add_child(std::make_unique<widgets::ScrollBar>(
      gfx::Rect{0, 0, 15, 100}, "bar", target, 0.0F, 1000.0F,
      layout::Orientation::vertical));
  const Messenger window = *Looper::run(std::move(owned));
  const auto send = [&](const Message& message) {
    EXPECT_TRUE(window.send_message(message).has_value());
  };

  // When / Then
  send(event(msg_mouse_moved, {30, 10}));
  send(wheel(2));
  EXPECT_FLOAT_EQ(ask_value(window), 6);
  send(wheel(2, Modifier::shift));
  EXPECT_FLOAT_EQ(ask_value(window), 26);
  send(event(msg_mouse_moved, {80, 60}));
  send(wheel(2));
  EXPECT_FLOAT_EQ(ask_value(window), 32);
  send(event(msg_mouse_moved, {7, 50}));
  send(wheel(2));
  Message reply;
  ASSERT_TRUE(window.send_message(Message(msg_ask), &reply).has_value());
  EXPECT_FLOAT_EQ(reply.get_float("value", -1), 38);
  EXPECT_EQ(reply.get_point("scroll", {}), (gfx::Point{0, 38}));
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
}

TEST(ScrollViewTest, AtAFrameItSurroundsTheTarget) {
  // What is tested: A scroll view with both bars and a fancy border
  // around a target at (0, 0, 200, 100).
  // Success criteria: Haiku's frame: the target plus the bars (14 each)
  // plus 2 of border on each side: (-2, -2, 216, 116); the target is
  // moved inside the border to (2, 2, 202, 102); the horizontal bar runs
  // below it from x 1 to 203, overlapping the frame on the left and the
  // vertical bar by a pixel, (1, 102, 203, 117); the vertical bar
  // (202, 1, 217, 103). Both bars scroll the target.
  // Why it matters: Programs without layout place scroll views from the
  // frames of their targets.
  //
  // Given
  auto owned = std::make_unique<View>(gfx::Rect{0, 0, 200, 100}, "target",
                                      follow_left_top, ViewFlag::will_draw);
  View* target = owned.get();

  // When
  const widgets::ScrollView scroll_view("scroll", std::move(owned),
                                        follow_left_top, {}, true, true);

  // Then
  EXPECT_EQ(scroll_view.frame(), (gfx::Rect{-2, -2, 216, 116}));
  EXPECT_EQ(scroll_view.target(), target);
  EXPECT_EQ(target->frame(), (gfx::Rect{2, 2, 202, 102}));
  widgets::ScrollBar* horizontal =
      scroll_view.scroll_bar(layout::Orientation::horizontal);
  widgets::ScrollBar* vertical =
      scroll_view.scroll_bar(layout::Orientation::vertical);
  ASSERT_NE(horizontal, nullptr);
  ASSERT_NE(vertical, nullptr);
  EXPECT_EQ(horizontal->frame(), (gfx::Rect{1, 102, 203, 117}));
  EXPECT_EQ(vertical->frame(), (gfx::Rect{202, 1, 217, 103}));
  EXPECT_EQ(horizontal->target(), target);
  EXPECT_EQ(target->scroll_bar(layout::Orientation::vertical), vertical);
}

TEST(ScrollViewTest, ANewBorderGivesTheFramesOfThatBorder) {
  // What is tested: Scroll views at a frame around a target at (0, 0,
  // 200, 100), with both bars, only the vertical one and only the
  // horizontal one: each made with one border style (plain, fancy, none)
  // and then given another with set_border().
  // Success criteria: Afterwards the scroll view, its target and its bars
  // have exactly the frames of a scroll view made with the new border
  // style from the start; border() reports it.
  // Why it matters: Haiku moves and resizes the scroll view and its bars
  // by the border's difference, with a gap of a pixel where a border
  // meets a bar; done wrong, the target slides under a bar.
  //
  // Given
  const auto styles = std::to_array<BorderStyle>(
      {BorderStyle::plain, BorderStyle::fancy, BorderStyle::none});
  const auto bar_sets = std::to_array<std::pair<bool, bool>>(
      {{true, true}, {false, true}, {true, false}});
  const auto make = [](BorderStyle border, std::pair<bool, bool> bars) {
    auto target = std::make_unique<View>(gfx::Rect{0, 0, 200, 100}, "target",
                                         follow_left_top, ViewFlag::will_draw);
    return std::make_unique<widgets::ScrollView>(
        "scroll", std::move(target), follow_left_top, ViewFlags{}, bars.first,
        bars.second, border);
  };
  const auto frames = [](const widgets::ScrollView& view) {
    std::vector<gfx::Rect> all{view.frame(), view.target()->frame()};
    for (const layout::Orientation orientation :
         {layout::Orientation::horizontal, layout::Orientation::vertical}) {
      if (const widgets::ScrollBar* bar = view.scroll_bar(orientation)) {
        all.push_back(bar->frame());
      }
    }
    return all;
  };

  // When / Then
  for (const std::pair<bool, bool>& bars : bar_sets) {
    for (const BorderStyle from : styles) {
      for (const BorderStyle to : styles) {
        std::unique_ptr<widgets::ScrollView> changed = make(from, bars);
        changed->set_border(to);
        SCOPED_TRACE(testing::Message() << "bars " << bars.first << bars.second
                                        << " from " << static_cast<int>(from)
                                        << " to " << static_cast<int>(to));
        EXPECT_EQ(changed->border(), to);
        EXPECT_EQ(frames(*changed), frames(*make(to, bars)));
      }
    }
  }
}

TEST(ScrollViewTest, InALayoutItSetsUpItsBars) {
  // What is tested: A scroll view for a layout with both bars around a
  // target of minimum 50 × 20 and preferred 400 × 300, resized to
  // 200 × 100 and laid out; then given a new target.
  // Success criteria: Minimum: the target's plus the bars, but at least
  // the vertical bar's 59, plus the border: 68 × 63. Laid out, the target
  // fills (2, 2, 184, 84), the bars run along it. The bars get ranges
  // from the target's preferred size: 399 - 199 = 200 wide and 299 - 99 =
  // 200 high, proportions 199 / 399 and 99 / 299, small steps 12 · 1.33 =
  // 16, large steps a page (199, 99). The new target takes the old one's
  // place and gives it back.
  // Why it matters: Text views and lists in layouts rely on the scroll
  // view to size them and to set up their bars.
  //
  // Given
  Window window({0, 0, 300, 200}, "scrolling");
  auto target = sized_child();
  target->set_explicit_preferred_size({400, 300});
  target->set_explicit_max_size(
      {layout::size_unlimited, layout::size_unlimited});
  View* first = target.get();
  auto* scroll_view = dynamic_cast<widgets::ScrollView*>(
      window.add_child(std::make_unique<widgets::ScrollView>(
          "scroll", std::move(target), ViewFlags{}, true, true)));

  // When
  const gfx::Size min = scroll_view->min_size();
  scroll_view->resize_to(200, 100);
  scroll_view->layout(true);

  // Then
  EXPECT_EQ(min, (gfx::Size{68, 63}));
  EXPECT_EQ(first->frame(), (gfx::Rect{2, 2, 184, 84}));
  widgets::ScrollBar* horizontal =
      scroll_view->scroll_bar(layout::Orientation::horizontal);
  widgets::ScrollBar* vertical =
      scroll_view->scroll_bar(layout::Orientation::vertical);
  EXPECT_EQ(horizontal->frame(), (gfx::Rect{1, 84, 185, 99}));
  EXPECT_EQ(vertical->frame(), (gfx::Rect{184, 1, 199, 85}));
  float min0 = -1;
  float max0 = -1;
  horizontal->get_range(&min0, &max0);
  EXPECT_FLOAT_EQ(max0, 200);
  vertical->get_range(&min0, &max0);
  EXPECT_FLOAT_EQ(max0, 200);
  EXPECT_FLOAT_EQ(horizontal->proportion(), 199.0F / 399.0F);
  EXPECT_FLOAT_EQ(vertical->proportion(), 99.0F / 299.0F);
  float small = 0;
  float large = 0;
  vertical->get_steps(&small, &large);
  EXPECT_FLOAT_EQ(small, 16);
  EXPECT_FLOAT_EQ(large, 99);

  std::unique_ptr<View> old = scroll_view->set_target(sized_child());
  EXPECT_EQ(old.get(), first);
  EXPECT_EQ(scroll_view->child_at(0), scroll_view->target());
  EXPECT_EQ(scroll_view->target()->frame(), (gfx::Rect{2, 2, 184, 84}));
  EXPECT_EQ(vertical->target(), scroll_view->target());
  EXPECT_EQ(old->scroll_bar(layout::Orientation::vertical), nullptr);
}

// A pane for split views: minimum \a min_width × 20, preferred
// (\a min_width + 50) × 30, unlimited maximum.
std::unique_ptr<View> pane(std::string_view name, float min_width) {
  auto pane = std::make_unique<View>(name);
  pane->set_explicit_min_size({min_width, 20});
  pane->set_explicit_preferred_size({min_width + 50, 30});
  pane->set_explicit_max_size({layout::size_unlimited, layout::size_unlimited});
  return pane;
}

TEST(SplitViewTest, ItemsShareTheRoomByWeight) {
  // What is tested: A horizontal split view with panes of minimum width
  // 50 and 30 (default spacing 11, splitter 6), its sizes and its layout
  // at 300 × 100; a vertical one with the same panes.
  // Success criteria: Between the panes are the splitter and a spacing on
  // both sides: 28. Minimum 50 + 30 + 28 = 108 × 20; preferred as wide as
  // the minimum, as in Haiku (its SimpleLayouter ignores the preferred
  // sizes), 30 high; unlimited maximum. With weights 1 : 1 the 272 pixels
  // left are halved: (0, 0, 136, 100) and (164, 0, 300, 100). The vertical
  // one adds the heights: 50 × 68.
  // Why it matters: Split views divide windows like Haiku's Debugger and
  // Tracker's panels.
  //
  // Given
  Window window({0, 0, 400, 200}, "split");
  auto* split = dynamic_cast<layout::SplitView*>(window.add_child(
      std::make_unique<layout::SplitView>(layout::Orientation::horizontal)));
  layout::LayoutItem* first = split->add_child(pane("a", 50), 1.0F);
  layout::LayoutItem* second = split->add_child(pane("b", 30), 1.0F);
  layout::SplitView vertical(layout::Orientation::vertical);
  vertical.add_child(pane("a", 50), 1.0F);
  vertical.add_child(pane("b", 30), 1.0F);

  // When
  split->resize_to(300, 100);
  split->layout(true);

  // Then
  EXPECT_FLOAT_EQ(split->spacing(), 11);
  EXPECT_EQ(split->count_items(), 2);
  EXPECT_EQ(split->min_size(), (gfx::Size{108, 20}));
  EXPECT_EQ(split->preferred_size(), (gfx::Size{108, 30}));
  EXPECT_EQ(split->max_size(),
            (gfx::Size{layout::size_unlimited, layout::size_unlimited}));
  EXPECT_EQ(first->view()->frame(), (gfx::Rect{0, 0, 136, 100}));
  EXPECT_EQ(second->view()->frame(), (gfx::Rect{164, 0, 300, 100}));
  EXPECT_EQ(vertical.min_size(), (gfx::Size{50, 68}));
  EXPECT_EQ(split->set_layout(std::make_unique<layout::GroupLayout>(
                layout::Orientation::vertical)),
            nullptr);
}

TEST(SplitViewTest, DraggingMovesAndCollapses) {
  // What is tested: The splitter of the split view of the previous test
  // (at x 147 .. 153) dragged by 30 to the right and released; then
  // dragged far to the left, once with the first pane collapsible, once
  // not.
  // Success criteria: The first pane grows to 166, the second shrinks to
  // 106 (from 194); on release the weights become the widths and a new
  // layout keeps the sizes. Dragged far left, the collapsible first pane
  // collapses (smaller than half its minimum): it is hidden, the second
  // pane starts after splitter and one spacing at 17 and is 283 wide. Not
  // collapsible, the first pane keeps its minimum 50 and the second gets
  // the rest from 78; then collapsible again, the splitter at 61 .. 67
  // dragged left collapses it.
  // Why it matters: Dragging and collapsing are what split views are for;
  // Haiku's rules decide where the panes end up.
  //
  // Given
  Window window({0, 0, 400, 200}, "split");
  auto* split = dynamic_cast<layout::SplitView*>(window.add_child(
      std::make_unique<layout::SplitView>(layout::Orientation::horizontal)));
  View* a = split->add_child(pane("a", 50), 1.0F)->view();
  View* b = split->add_child(pane("b", 30), 1.0F)->view();
  split->resize_to(300, 100);
  split->layout(true);

  // When
  split->mouse_down({150, 50});
  split->mouse_moved({180, 50}, MouseTransit::inside, nullptr);
  split->mouse_up({180, 50});
  split->layout(true);
  const gfx::Rect a_dragged = a->frame();
  const gfx::Rect b_dragged = b->frame();
  const float weight0 = split->item_weight(0);
  const float weight1 = split->item_weight(1);
  split->set_collapsible(0, false);
  split->mouse_down({180, 50});
  split->mouse_moved({10, 50}, MouseTransit::inside, nullptr);
  split->mouse_up({10, 50});
  split->layout(true);
  const gfx::Rect a_rigid = a->frame();
  const gfx::Rect b_rigid = b->frame();
  split->set_collapsible(0, true);
  split->mouse_down({64, 50});
  split->mouse_moved({10, 50}, MouseTransit::inside, nullptr);
  split->mouse_up({10, 50});
  split->layout(true);

  // Then
  EXPECT_EQ(a_dragged, (gfx::Rect{0, 0, 166, 100}));
  EXPECT_EQ(b_dragged, (gfx::Rect{194, 0, 300, 100}));
  EXPECT_FLOAT_EQ(weight0, 166);
  EXPECT_FLOAT_EQ(weight1, 106);
  EXPECT_EQ(a_rigid, (gfx::Rect{0, 0, 50, 100}));
  EXPECT_EQ(b_rigid, (gfx::Rect{78, 0, 300, 100}));
  EXPECT_TRUE(split->is_item_collapsed(0));
  EXPECT_TRUE(a->is_hidden());
  EXPECT_EQ(b->frame(), (gfx::Rect{17, 0, 300, 100}));
}

TEST(SplitViewTest, TheOtherPaneCollapsesAndMaximaHold) {
  // What is tested: The split view of 300 × 100 with panes of minimum
  // width 50 and 30: the splitter dragged far right and released, then
  // dragged back to the middle; the first pane given a maximum width of
  // 100 and the splitter dragged right again.
  // Success criteria: Dragged far right, the second pane (smaller than
  // half its minimum) collapses: it is hidden and the first pane takes
  // all but the splitter and a spacing, 283. Dragged back, the second
  // pane is shown again beside the first. With its maximum, the first
  // pane stops at 100 and the second takes the rest after the splitter
  // and both spacings, from 128.
  // Why it matters: Haiku's splitter rules cover collapsing either side
  // and the panes' maxima; a split view must never break them.
  //
  // Given
  Window window({0, 0, 400, 200}, "split");
  auto* split = dynamic_cast<layout::SplitView*>(window.add_child(
      std::make_unique<layout::SplitView>(layout::Orientation::horizontal)));
  View* a = split->add_child(pane("a", 50), 1.0F)->view();
  View* b = split->add_child(pane("b", 30), 1.0F)->view();
  split->resize_to(300, 100);
  split->layout(true);
  const auto drag = [&](float from, float to) {
    split->mouse_down({from, 50});
    split->mouse_moved({to, 50}, MouseTransit::inside, nullptr);
    split->mouse_up({to, 50});
    split->layout(true);
  };

  // When
  drag(150, 298);
  const bool collapsed = split->is_item_collapsed(1);
  const bool hidden = b->is_hidden();
  const gfx::Rect a_alone = a->frame();
  // the splitter after the first pane's spacing (at 294 .. 300)
  drag(a_alone.x1 + 11 + 3, 150);
  const bool collapsed_again = split->is_item_collapsed(1);
  const bool shown = !b->is_hidden();
  a->set_explicit_max_size({100, layout::size_unlimited});
  split->layout(true);
  drag(a->frame().x1 + 14, 250);
  const gfx::Rect a_limited = a->frame();
  const gfx::Rect b_rest = b->frame();

  // Then
  EXPECT_TRUE(collapsed);
  EXPECT_TRUE(hidden);
  EXPECT_EQ(a_alone, (gfx::Rect{0, 0, 283, 100}));
  EXPECT_FALSE(collapsed_again);
  EXPECT_TRUE(shown);
  EXPECT_LT(a->frame().x1, b->frame().x0);
  EXPECT_EQ(a_limited, (gfx::Rect{0, 0, 100, 100}));
  EXPECT_EQ(b_rest, (gfx::Rect{128, 0, 300, 100}));
}

TEST(SplitViewTest, SettersChangeTheSizes) {
  // What is tested: A horizontal split view with panes of minimum width
  // 50 and 30: set_spacing(5), set_splitter_size(10), set_insets(4),
  // set_item_collapsed(0) and back, set_orientation(Vertical).
  // Success criteria: The minimum width is the panes' minima plus the
  // splitter, two spacings and the insets: 50 + 30 + 10 + 10 + 8 = 108
  // with the new values; a collapsed pane is hidden and shown again when
  // uncollapsed; vertical, the minimum adds the heights (20 + 20 + 10 +
  // 10 + 8) and takes the widest pane plus the insets (58).
  // Why it matters: Applications tune split views; the layout follows
  // at once.
  //
  // Given
  layout::SplitView split(layout::Orientation::horizontal);
  View* a = split.add_child(pane("a", 50), 1.0F)->view();
  (void)split.add_child(pane("b", 30), 1.0F);

  // When
  split.set_spacing(5);
  split.set_splitter_size(10);
  split.set_insets(4);
  const gfx::Size horizontal = split.min_size();
  split.set_item_collapsed(0, true);
  const bool hidden = a->is_hidden();
  split.set_item_collapsed(0, false);
  const bool shown = !a->is_hidden();
  split.set_orientation(layout::Orientation::vertical);
  const gfx::Size vertical = split.min_size();

  // Then
  EXPECT_FLOAT_EQ(split.spacing(), 5);
  EXPECT_FLOAT_EQ(split.splitter_size(), 10);
  EXPECT_EQ(horizontal, (gfx::Size{108, 28}));
  EXPECT_TRUE(hidden);
  EXPECT_TRUE(shown);
  EXPECT_EQ(split.orientation(), layout::Orientation::vertical);
  EXPECT_EQ(vertical, (gfx::Size{58, 68}));
}

// A pane as Pane("remover", 50) with frame events that removes \a victim
// from its split view when its size first changes, and keeps it in removed.
class RemovingPane : public View {
 public:
  RemovingPane() : View("remover", ViewFlag::frame_events) {
    set_explicit_min_size({50, 20});
    set_explicit_preferred_size({100, 30});
    set_explicit_max_size({layout::size_unlimited, layout::size_unlimited});
  }

  void frame_resized(float /* newWidth*/, float /* newHeight*/) override {
    if (victim != nullptr) {
      removed = parent()->remove_child(victim);
      victim = nullptr;
    }
  }

  View* victim = nullptr;
  std::unique_ptr<View> removed;
};

TEST(SplitViewTest, AFrameHookThatRemovesAPaneLaysOutAnew) {
  // What is tested: A horizontal split view of 300 × 100 with three panes
  // of minimum width 50, 30 and 30: the first removes the third when its
  // size first changes; laid out.
  // Success criteria: Two panes are left, the third is out of the split
  // view, and the layout is done anew for the two, as for a split view
  // of two panes: (0, 0, 136, 100) and (164, 0, 300, 100).
  // Why it matters: frame_resized() is called during the layout; the loop
  // kept the old item count and used the dropped layout (a null
  // dereference).
  //
  // Given
  Window window({0, 0, 400, 200}, "split");
  auto* split = dynamic_cast<layout::SplitView*>(window.add_child(
      std::make_unique<layout::SplitView>(layout::Orientation::horizontal)));
  auto* remover = dynamic_cast<RemovingPane*>(
      split->add_child(std::make_unique<RemovingPane>(), 1.0F)->view());
  View* b = split->add_child(pane("b", 30), 1.0F)->view();
  View* c = split->add_child(pane("c", 30), 1.0F)->view();
  remover->victim = c;
  split->resize_to(300, 100);

  // When
  split->layout(true);

  // Then
  EXPECT_EQ(split->count_items(), 2);
  EXPECT_EQ(remover->removed.get(), c);
  EXPECT_EQ(c->parent(), nullptr);
  EXPECT_EQ(remover->frame(), (gfx::Rect{0, 0, 136, 100}));
  EXPECT_EQ(b->frame(), (gfx::Rect{164, 0, 300, 100}));
}

TEST(SplitViewTest, RemovingAPaneEndsTheDrag) {
  // What is tested: The split view of 300 × 100 with panes of minimum
  // width 50 and 30: the splitter (at x 147 .. 153) pressed, the second
  // pane removed, the mouse moved by 30 and released; laid out again.
  // Success criteria: The move changes nothing: the first pane keeps its
  // frame (0, 0, 136, 100). Laid out again, it fills the split view.
  // Why it matters: The drag kept the splitter's index; the move then
  // used the removed pane as the splitter's neighbor (a null
  // dereference).
  //
  // Given
  Window window({0, 0, 400, 200}, "split");
  auto* split = dynamic_cast<layout::SplitView*>(window.add_child(
      std::make_unique<layout::SplitView>(layout::Orientation::horizontal)));
  View* a = split->add_child(pane("a", 50), 1.0F)->view();
  View* b = split->add_child(pane("b", 30), 1.0F)->view();
  split->resize_to(300, 100);
  split->layout(true);

  // When
  split->mouse_down({150, 50});
  const std::unique_ptr<View> removed = split->remove_child(b);
  split->mouse_moved({180, 50}, MouseTransit::inside, nullptr);
  const gfx::Rect moved = a->frame();
  split->mouse_up({180, 50});
  split->layout(true);

  // Then
  EXPECT_EQ(removed.get(), b);
  EXPECT_EQ(split->count_items(), 1);
  EXPECT_EQ(moved, (gfx::Rect{0, 0, 136, 100}));
  EXPECT_EQ(a->frame(), (gfx::Rect{0, 0, 300, 100}));
}

TEST(SplitViewTest, TheBuilderNestsSplitViews) {
  // What is tested: layout::builder::Group with add_split(), into which a
  // view, a nested group with a view and a nested split view are added,
  // the first not collapsible, insets 5.
  // Success criteria: The window's group has the split view as its only
  // item; the split view has three items, the second a group layout with
  // one view, the third a split view with one item; item 0 is not
  // collapsible, item 1 is; the insets are 5.
  // Why it matters: Haiku's applications build split views with the
  // builder (Split, add_split()).
  //
  // Given
  Window window({0, 0, 400, 200}, "split");
  layout::SplitView* split = nullptr;
  layout::SplitView* inner = nullptr;

  // When
  layout::builder::Group<>(&window, layout::Orientation::vertical)
      .add_split(layout::Orientation::horizontal)
      .get_split_view(&split)
      .add(pane("list", 50))
      .add_group(layout::Orientation::vertical)
      .add(pane("details", 30))
      .end()
      .add_split(layout::Orientation::vertical, 0.0F)
      .get_split_view(&inner)
      .add(pane("preview", 20))
      .end()
      .set_collapsible(0, false)
      .set_insets(5)
      .end();

  // Then
  ASSERT_NE(split, nullptr);
  EXPECT_EQ(window.get_layout()->count_items(), 1);
  EXPECT_EQ(split->count_items(), 3);
  EXPECT_EQ(split->parent(), window.child_at(0)->parent());
  EXPECT_EQ(inner->count_items(), 1);
  EXPECT_EQ(inner->parent(), split);
  EXPECT_FALSE(split->is_collapsible(0));
  EXPECT_TRUE(split->is_collapsible(1));
  float left = 0;
  split->get_insets(&left, nullptr, nullptr, nullptr);
  EXPECT_FLOAT_EQ(left, 5);
}

// Whether \a actual is \a expected up to float rounding.
::testing::AssertionResult rect_near(const gfx::Rect& actual,
                                     const gfx::Rect& expected) {
  const auto near = [](float a, float b) { return std::abs(a - b) < 1e-3F; };
  if (near(actual.x0, expected.x0) && near(actual.y0, expected.y0) &&
      near(actual.x1, expected.x1) && near(actual.y1, expected.y1)) {
    return ::testing::AssertionSuccess();
  }
  return ::testing::AssertionFailure()
         << "(" << actual.x0 << ", " << actual.y0 << ", " << actual.x1 << ", "
         << actual.y1 << ")";
}

// A page for tab views named \a name: minimum \a min, preferred 50 more
// in both directions, unlimited maximum.
std::unique_ptr<View> page(std::string_view name, gfx::Size min) {
  auto page = std::make_unique<View>(name);
  page->set_explicit_min_size(min);
  page->set_explicit_preferred_size({min.w + 50, min.h + 30});
  page->set_explicit_max_size({layout::size_unlimited, layout::size_unlimited});
  return page;
}

TEST(TabViewTest, GeometryIsHaikus) {
  // What is tested: A tab view for a layout in a window with the pages
  // "General" (minimum 100 × 50) and "Advanced" (80 × 60), tabs as wide
  // as the widest label, with the placeholder font; laid out at
  // 300 × 200.
  // Success criteria: The tabs are ceil(12 + 1.3 · 6) = 20 high (Haiku's
  // measure: 21 rows). Padding ceil(6 · 3.3) = 20, so each tab is
  // 57.6 + 20 = 77.6 wide, starting at the window spacing 11; Haiku's
  // inclusive frames share a pixel: (11, 0, 89.6, 21) and (88.6, 0,
  // 167.2, 21). The layout insets are 3 and 3 + 20 - 1 = 22 at the top:
  // minimum 106 × 85, preferred 156 × 115; the container fills (3, 22,
  // 297, 197). In the window the first tab is selected at once.
  // Why it matters: Preference windows are tab views; their tabs must be
  // where Haiku draws them and where clicks hit them.
  //
  // Given
  Window window({0, 0, 400, 300}, "tabs");
  auto* tabs = dynamic_cast<widgets::TabView*>(
      window.add_child(std::make_unique<widgets::TabView>("tabs")));

  // When
  tabs->add_tab(page("General", {100, 50}));
  tabs->add_tab(page("Advanced", {80, 60}));
  tabs->resize_to(300, 200);
  tabs->layout(true);

  // Then
  EXPECT_FLOAT_EQ(tabs->tab_height(), 20);
  EXPECT_TRUE(rect_near(tabs->tab_frame(0), {11, 0, 89.6F, 21}));
  EXPECT_TRUE(rect_near(tabs->tab_frame(1), {88.6F, 0, 167.2F, 21}));
  EXPECT_EQ(tabs->tab_frame(2), gfx::Rect{});
  EXPECT_EQ(tabs->min_size(), (gfx::Size{106, 85}));
  EXPECT_EQ(tabs->preferred_size(), (gfx::Size{156, 115}));
  EXPECT_EQ(tabs->container_view()->frame(), (gfx::Rect{3, 22, 297, 197}));
  EXPECT_EQ(tabs->selection(), 0);
  EXPECT_EQ(tabs->tab_at(1)->label(), "Advanced");
}

TEST(TabViewTest, TabsSitOnEverySideInEveryWidth) {
  // What is tested: The tab view of the previous test at 300 × 200:
  // tab_frame() of both tabs for tab widths as usual, as wide as their
  // labels and as the widest; each on the top, the bottom, the left and
  // the right side.
  // Success criteria: As usual, a tab is five paddings wide (100),
  // starting at the window spacing 11; from the label, it is the label
  // plus a padding (20) and the second starts after the first; the
  // widest makes both as wide as "General" plus a padding (77.6). At the
  // bottom the tabs end at the bounds' bottom, at the left and right they
  // run downwards with the tab height as their width. Frames are Haiku's
  // inclusive ones, one pixel more each way.
  // Why it matters: Haiku's tab views put their tabs on any side; clicks
  // and drawing take these frames.
  //
  // Given
  Window window({0, 0, 400, 300}, "tabs");
  auto* tabs = dynamic_cast<widgets::TabView*>(
      window.add_child(std::make_unique<widgets::TabView>("tabs")));
  tabs->add_tab(page("General", {100, 50}));
  tabs->add_tab(page("Advanced", {80, 60}));
  tabs->resize_to(300, 200);
  tabs->layout(true);
  const float general = text::TextSystem::get_default().string_width(
      "General", text::FontRole::plain);
  const float advanced = text::TextSystem::get_default().string_width(
      "Advanced", text::FontRole::plain);
  // a tab from \a start to \a end along its side
  const auto on_side = [](widgets::TabSide side, float start, float end) {
    switch (side) {
      case widgets::TabSide::top:
        return gfx::Rect{start, 0, end + 1, 21};
      case widgets::TabSide::bottom:
        return gfx::Rect{start, 179, end + 1, 200};
      case widgets::TabSide::left:
        return gfx::Rect{0, start, 21, end + 1};
      case widgets::TabSide::right:
        return gfx::Rect{279, start, 300, end + 1};
    }
    return gfx::Rect{};
  };

  // When / Then
  for (const widgets::TabSide side :
       {widgets::TabSide::top, widgets::TabSide::bottom, widgets::TabSide::left,
        widgets::TabSide::right}) {
    tabs->set_tab_side(side);
    EXPECT_EQ(tabs->tab_side(), side);
    tabs->set_tab_width(ButtonWidth::as_usual);
    EXPECT_TRUE(rect_near(tabs->tab_frame(0), on_side(side, 11, 111)));
    EXPECT_TRUE(rect_near(tabs->tab_frame(1), on_side(side, 111, 211)));
    tabs->set_tab_width(ButtonWidth::from_label);
    EXPECT_EQ(tabs->tab_width(), ButtonWidth::from_label);
    EXPECT_TRUE(
        rect_near(tabs->tab_frame(0), on_side(side, 11, 11 + general + 20)));
    EXPECT_TRUE(rect_near(
        tabs->tab_frame(1),
        on_side(side, 11 + general + 20, 11 + general + 20 + advanced + 20)));
    tabs->set_tab_width(ButtonWidth::from_widest);
    const float widest = std::max(general, advanced) + 20;
    EXPECT_TRUE(rect_near(tabs->tab_frame(0), on_side(side, 11, 11 + widest)));
    EXPECT_TRUE(rect_near(tabs->tab_frame(1),
                          on_side(side, 11 + widest, 11 + (2 * widest))));
  }
  EXPECT_EQ(tabs->tab_frame(-1), gfx::Rect{});
}

TEST(TabViewTest, ClicksAndKeysSelectPages) {
  // What is tested: The tab view of the previous test: Select(1), a
  // click on the first tab, the right arrow, Enter, the left arrow and
  // Space; then the second tab's view replaced by set_view().
  // Success criteria: Only the selected page is shown (the other one is
  // a hidden card). The click selects the first tab; the arrow moves the
  // focus tab to the second (wrapping), Enter selects it; the left arrow
  // and Space go back to the first. The new view takes the second card,
  // is shown once the tab is selected, and is laid out like the others
  // (Haiku left it out of the card layout).
  // Why it matters: Tabs are switched with the mouse and the keyboard.
  //
  // Given
  Window window({0, 0, 400, 300}, "tabs");
  auto* tabs = dynamic_cast<widgets::TabView*>(
      window.add_child(std::make_unique<widgets::TabView>("tabs")));
  tabs->add_tab(page("General", {100, 50}));
  tabs->add_tab(page("Advanced", {80, 60}));
  View* first = tabs->view_for_tab(0);
  View* second = tabs->view_for_tab(1);
  tabs->resize_to(300, 200);
  tabs->layout(true);

  // When / Then
  tabs->select(1);
  EXPECT_TRUE(first->is_hidden());
  EXPECT_FALSE(second->is_hidden());
  EXPECT_EQ(tabs->focus_tab(), 1);
  tabs->mouse_down({20, 10});
  EXPECT_EQ(tabs->selection(), 0);
  EXPECT_FALSE(first->is_hidden());
  tabs->key_down(std::string(1, keys::right_arrow));
  EXPECT_EQ(tabs->focus_tab(), 1);
  EXPECT_EQ(tabs->selection(), 0);
  tabs->key_down(std::string(1, keys::enter));
  EXPECT_EQ(tabs->selection(), 1);
  tabs->key_down(std::string(1, keys::left_arrow));
  tabs->key_down(" ");
  EXPECT_EQ(tabs->selection(), 0);

  (void)tabs->tab_at(1)->set_view(page("Expert", {80, 60}));
  View* expert = tabs->view_for_tab(1);
  EXPECT_EQ(tabs->tab_at(1)->label(), "Expert");
  EXPECT_EQ(expert->parent(), tabs->container_view());
  tabs->select(1);
  tabs->layout(true);
  EXPECT_FALSE(expert->is_hidden());
  EXPECT_EQ(expert->frame(), (gfx::Rect{0, 0, 294, 175}));
}

TEST(TabViewTest, AtAFrameTheTabOwnsItsHiddenPage) {
  // What is tested: A tab view at (0, 0, 300, 200) outside a window with
  // two pages; Select(0), Select(1); remove_tab() of both tabs; another
  // tab added and selected.
  // Success criteria: Without a window nothing is selected at first.
  // The container is Haiku's (3, 23, 297, 197). The selected page is the
  // container's only child; the other page belongs to its tab. remove_tab()
  // gives the tab back with its view; after the last one there is no
  // selection, so a new tab can be selected again (Haiku kept the old
  // selection and refused).
  // Why it matters: Programs without layout use tab views at frames;
  // the pages must not leak or be destroyed twice.
  //
  // Given
  widgets::TabView tabs({0, 0, 300, 200}, "tabs");
  tabs.add_tab(std::make_unique<View>(gfx::Rect{0, 0, 50, 50}, "One",
                                      follow_left_top, ViewFlag::will_draw));
  tabs.add_tab(std::make_unique<View>(gfx::Rect{0, 0, 50, 50}, "Two",
                                      follow_left_top, ViewFlag::will_draw));
  View* one = tabs.view_for_tab(0);
  View* two = tabs.view_for_tab(1);

  // When / Then
  EXPECT_EQ(tabs.selection(), -1);
  EXPECT_EQ(tabs.container_view()->frame(), (gfx::Rect{3, 23, 297, 197}));
  EXPECT_EQ(tabs.tab_frame(0), (gfx::Rect{11, 0, 112, 21}));
  tabs.select(0);
  EXPECT_EQ(one->parent(), tabs.container_view());
  EXPECT_EQ(two->parent(), nullptr);
  tabs.select(1);
  EXPECT_EQ(one->parent(), nullptr);
  EXPECT_EQ(two->parent(), tabs.container_view());
  EXPECT_EQ(tabs.container_view()->count_children(), 1);

  std::unique_ptr<widgets::Tab> removed = tabs.remove_tab(1);
  ASSERT_NE(removed, nullptr);
  EXPECT_EQ(removed->view(), two);
  EXPECT_EQ(two->parent(), nullptr);
  EXPECT_EQ(tabs.selection(), 0);
  EXPECT_EQ(one->parent(), tabs.container_view());
  (void)tabs.remove_tab(0);
  EXPECT_EQ(tabs.selection(), -1);
  EXPECT_EQ(tabs.count_tabs(), 0);
  tabs.add_tab(std::make_unique<View>(gfx::Rect{0, 0, 50, 50}, "Three",
                                      follow_left_top, ViewFlag::will_draw));
  tabs.select(0);
  EXPECT_EQ(tabs.selection(), 0);
  EXPECT_EQ(tabs.view_for_tab(0)->parent(), tabs.container_view());
}

}  // namespace
