/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// ScrollBar (Haiku's BScrollBar): its settings, value, range, steps and
// proportion, its target, its sizes, the mouse on its arrows, thumb and empty
// area, the repeat of a held button, the wheel, assistive technology and what
// it asks the look to draw.

#include "support/fixed_text_system.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/range.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <array>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

TEST(ScrollBarTest, TheSettingsAreCheckedAndShared) {
  // What is tested: set_scroll_bar_info() with a smallest thumb of 8, 51, 9
  //   and 50 pixels, then get_scroll_bar_info().
  // Success criteria: 8 and 51 are invalid_argument and leave the settings
  //   as they were; 9 and 50 are taken, and get_scroll_bar_info() gives the
  //   last one back.
  // Why it matters: Haiku's control_scrollbar() limits the thumb to 9 .. 50
  //   pixels; a thumb outside them would not fit or not be seen.
  //
  // Given
  const widgets::ScrollBarInfo saved = widgets::get_scroll_bar_info();
  widgets::ScrollBarInfo info = saved;

  // When
  info.min_knob_size = 8;
  const auto too_small = widgets::set_scroll_bar_info(info);
  info.min_knob_size = 51;
  const auto too_large = widgets::set_scroll_bar_info(info);
  const widgets::ScrollBarInfo unchanged = widgets::get_scroll_bar_info();
  info.min_knob_size = 9;
  const auto smallest = widgets::set_scroll_bar_info(info);
  info.min_knob_size = 50;
  info.double_arrows = !saved.double_arrows;
  const auto largest = widgets::set_scroll_bar_info(info);
  const widgets::ScrollBarInfo taken = widgets::get_scroll_bar_info();
  (void)widgets::set_scroll_bar_info(saved);

  // Then
  ASSERT_FALSE(too_small.has_value());
  EXPECT_EQ(too_small.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(too_large.has_value());
  EXPECT_EQ(too_large.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(unchanged, saved);
  EXPECT_TRUE(smallest.has_value());
  EXPECT_TRUE(largest.has_value());
  EXPECT_EQ(taken, info);
}

TEST(ScrollBarTest, SettingsDifferInAnyOfTheirFields) {
  // What is tested: Haiku's default settings compared with themselves and
  //   with copies that differ in one field each: proportional, double
  //   arrows, knob, smallest thumb and style.
  // Success criteria: The defaults equal themselves; each copy differs.
  // Why it matters: Bars made from now on follow the settings only when a
  //   change is seen as one.
  //
  // Given
  const widgets::ScrollBarInfo defaults;
  auto changed = [&defaults](auto change) {
    widgets::ScrollBarInfo info = defaults;
    change(info);
    return info;
  };

  // When
  const auto copies = std::to_array<widgets::ScrollBarInfo>(
      {changed([](widgets::ScrollBarInfo& info) { info.proportional = false; }),
       changed([](widgets::ScrollBarInfo& info) { info.double_arrows = true; }),
       changed([](widgets::ScrollBarInfo& info) {
         info.knob = look::KnobStyle::dots;
       }),
       changed([](widgets::ScrollBarInfo& info) { info.min_knob_size = 20; }),
       changed([](widgets::ScrollBarInfo& info) {
         info.style = widgets::ScrollBarStyle::overlay;
       })});

  // Then
  EXPECT_EQ(defaults, widgets::ScrollBarInfo{});
  for (const widgets::ScrollBarInfo& copy : copies) {
    EXPECT_FALSE(copy == defaults);
    EXPECT_TRUE(copy != defaults);
  }
}

TEST(ScrollBarTest, AResizingModeAndFlagsCanBeGiven) {
  // What is tested: A vertical and a horizontal bar made as before; a
  // vertical bar given follow_left_top and ViewFlag::navigable; a bar for a
  // layout given ViewFlag::navigable.
  // Success criteria: By default the vertical bar follows the right side
  // over the whole height and the horizontal one the bottom over the whole
  // width; the given mode is taken; the given flag is added to those the
  // bar needs (will_draw, frame_events).
  // Why it matters: ScrollBar took neither, which every other view takes
  // (API consistency analysis 2026-12-16T15-02-14, finding 82).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  const widgets::ScrollBar vertical({0, 0, 15, 200}, "vertical", nullptr, 0,
                                    100, layout::Orientation::vertical);
  const widgets::ScrollBar horizontal({0, 0, 200, 15}, "horizontal", nullptr, 0,
                                      100, layout::Orientation::horizontal);
  const widgets::ScrollBar given({0, 0, 15, 200}, "given", nullptr, 0, 100,
                                 layout::Orientation::vertical, follow_left_top,
                                 ViewFlag::navigable);
  const widgets::ScrollBar layouted("layouted", nullptr, 0, 100,
                                    layout::Orientation::vertical,
                                    ViewFlag::navigable);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(vertical.resizing_mode(),
            (ResizingMode{.horizontal = HorizontalFollow::right,
                          .vertical = VerticalFollow::top_bottom}));
  EXPECT_EQ(horizontal.resizing_mode(),
            (ResizingMode{.horizontal = HorizontalFollow::left_right,
                          .vertical = VerticalFollow::bottom}));
  EXPECT_FALSE(vertical.flags().has(ViewFlag::navigable));
  EXPECT_EQ(given.resizing_mode(), follow_left_top);
  EXPECT_TRUE(given.flags().has(ViewFlag::navigable));
  EXPECT_TRUE(given.flags().has(ViewFlag::will_draw));
  EXPECT_TRUE(given.flags().has(ViewFlag::frame_events));
  EXPECT_TRUE(layouted.flags().has(ViewFlag::navigable));
  EXPECT_TRUE(layouted.flags().has(ViewFlag::frame_events));
}

TEST(ScrollBarTest, TheValueStaysWithinTheRange) {
  // What is tested: A vertical scroll bar from 0 to 100 outside a window:
  //   set_value() to 42.4, 150, -5 and NaN; set_range() to 50 .. 20, to
  //   ranges with NaN or an infinity, to 10 .. 60 with the value inside
  //   and to 70 .. 80 with the value below; the same range again;
  //   range() after it. Bars made from minus to plus
  //   infinity (then set to infinity), from 50 to 20 and from 10.4 to 59.6.
  // Success criteria: Values are rounded (42) and kept within the range
  //   (100, 0); NaN is ignored. A range with the minimum above the maximum,
  //   NaN or an infinity becomes 0 .. 0 and moves the value to 0. A range
  //   around the value keeps it, one above moves it to its minimum (70).
  //   The constructors keep the range as set_range() does (ADR-141): minus to
  //   plus infinity and 50 .. 20 become 0 .. 0, 10.4 .. 59.6 becomes 10 .. 60
  //   with the value at 10, within it.
  // Why it matters: The value scrolls the target; a value outside the range
  //   or not a number would scroll it to nowhere.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ScrollBar bar({0, 0, 15, 200}, "bar", nullptr, 0.0F, 100.0F,
                         layout::Orientation::vertical);
  constexpr float infinity = std::numeric_limits<float>::infinity();
  constexpr float nan = std::numeric_limits<float>::quiet_NaN();
  const auto range = [&bar] {
    const float min = bar.range().min;
    const float max = bar.range().max;
    return std::pair{min, max};
  };

  // When
  bar.set_value(42.4F);
  const float rounded = bar.value();
  bar.set_value(150.0F);
  const float above = bar.value();
  bar.set_value(-5.0F);
  const float below = bar.value();
  bar.set_value(30.0F);
  bar.set_value(nan);
  const float not_a_number = bar.value();
  bar.set_range(50.0F, 20.0F);
  const auto inverted = range();
  const float moved = bar.value();
  std::vector<std::pair<float, float>> broken;
  for (const auto& [min, max] : std::vector<std::pair<float, float>>{
           {nan, 5.0F}, {0.0F, nan}, {-infinity, 5.0F}, {0.0F, infinity}}) {
    bar.set_range(1.0F, 2.0F);
    bar.set_range(min, max);
    broken.push_back(range());
  }
  bar.set_range(10.0F, 60.0F);
  bar.set_value(30.0F);
  bar.set_range(10.4F, 59.6F);
  const auto same = range();
  const float kept = bar.value();
  bar.set_range(70.0F, 80.0F);
  const float raised = bar.value();
  const widgets::Range<float> raised_range = bar.range();
  widgets::ScrollBar unbounded({0, 0, 15, 200}, "unbounded", nullptr, -infinity,
                               infinity, layout::Orientation::vertical);
  unbounded.set_value(infinity);
  const float infinite = unbounded.value();
  const auto unbounded_range = [&unbounded] {
    const float min = unbounded.range().min;
    const float max = unbounded.range().max;
    return std::pair{min, max};
  }();
  const widgets::ScrollBar reversed("reversed", nullptr, 50.0F, 20.0F,
                                    layout::Orientation::vertical);
  const float reversed_min = reversed.range().min;
  const float reversed_max = reversed.range().max;
  const widgets::ScrollBar fractional("fractional", nullptr, 10.4F, 59.6F,
                                      layout::Orientation::vertical);
  const float fractional_min = fractional.range().min;
  const float fractional_max = fractional.range().max;
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(rounded, 42);
  EXPECT_EQ(above, 100);
  EXPECT_EQ(below, 0);
  EXPECT_EQ(not_a_number, 30);
  EXPECT_EQ(inverted, (std::pair{0.0F, 0.0F}));
  EXPECT_EQ(moved, 0);
  for (const auto& found : broken) {
    EXPECT_EQ(found, (std::pair{0.0F, 0.0F}));
  }
  EXPECT_EQ(same, (std::pair{10.0F, 60.0F}));
  EXPECT_EQ(kept, 30);
  EXPECT_EQ(raised, 70);
  EXPECT_EQ(raised_range, (widgets::Range<float>{.min = 70, .max = 80}));
  EXPECT_EQ(infinite, 0);
  EXPECT_EQ(unbounded_range, (std::pair{0.0F, 0.0F}));
  EXPECT_EQ(reversed_min, 0);
  EXPECT_EQ(reversed_max, 0);
  EXPECT_EQ(reversed.value(), 0);
  EXPECT_EQ(fractional_min, 10);
  EXPECT_EQ(fractional_max, 60);
  EXPECT_EQ(fractional.value(), 10);
}

TEST(ScrollBarTest, TheTargetScrollsWithTheValue) {
  // What is tested: A vertical and a horizontal scroll bar for a target
  //   view in a window; both set to 30; the vertical one given another
  //   target, by pointer and by the name of a view in the window and of one
  //   that is not there; a bar outside a window given a target by name; the
  //   vertical bar destroyed.
  // Success criteria: Each bar scrolls the target along its direction (to
  //   0/30 and then 30/30) and is the target's scroll bar of that
  //   direction. A new target takes the bar from the old one; an unknown
  //   name keeps the target; outside a window a name finds nothing. A
  //   destroyed bar leaves its target without a scroll bar.
  // Why it matters: Scroll bars move their target view; the target asks
  //   them for its range (ListView::fixup_scroll_bar()).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 300, 300}, "target");
  View* target = window.add_child(std::make_unique<View>(
      gfx::Rect{0, 0, 100, 100}, "target", follow_left_top, ViewFlags{}));
  View* other = window.add_child(std::make_unique<View>(
      gfx::Rect{0, 100, 100, 200}, "other", follow_left_top, ViewFlags{}));
  auto* vertical = dynamic_cast<widgets::ScrollBar*>(
      window.add_child(std::make_unique<widgets::ScrollBar>(
          gfx::Rect{100, 0, 115, 100}, "vertical", target, 0.0F, 100.0F,
          layout::Orientation::vertical)));
  auto* horizontal = dynamic_cast<widgets::ScrollBar*>(
      window.add_child(std::make_unique<widgets::ScrollBar>(
          gfx::Rect{0, 100, 100, 115}, "horizontal", target, 0.0F, 100.0F,
          layout::Orientation::horizontal)));
  widgets::ScrollBar loose({0, 0, 15, 100}, "loose", nullptr, 0.0F, 100.0F,
                           layout::Orientation::vertical);

  // When
  vertical->set_value(30.0F);
  const gfx::Rect scrolled_down = target->bounds();
  horizontal->set_value(30.0F);
  const gfx::Rect scrolled_right = target->bounds();
  const bool bars_known =
      target->scroll_bar(layout::Orientation::vertical) == vertical &&
      target->scroll_bar(layout::Orientation::horizontal) == horizontal;
  vertical->set_target(other);
  const bool moved_to_other =
      target->scroll_bar(layout::Orientation::vertical) == nullptr &&
      other->scroll_bar(layout::Orientation::vertical) == vertical;
  vertical->set_target("target");
  const View* by_name = vertical->target();
  vertical->set_target("nowhere");
  const View* unknown = vertical->target();
  loose.set_target("target");
  const View* outside = loose.target();
  std::unique_ptr<View> removed = vertical->remove_self();
  removed.reset();
  const widgets::ScrollBar* left =
      target->scroll_bar(layout::Orientation::vertical);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(scrolled_down.y0, 30);
  EXPECT_EQ(scrolled_down.x0, 0);
  EXPECT_EQ(scrolled_right.x0, 30);
  EXPECT_EQ(scrolled_right.y0, 30);
  EXPECT_TRUE(bars_known);
  EXPECT_TRUE(moved_to_other);
  EXPECT_EQ(by_name, target);
  EXPECT_EQ(unknown, target);
  EXPECT_EQ(outside, nullptr);
  EXPECT_EQ(left, nullptr);
}

TEST(ScrollBarTest, ASecondBarOfAnOrientationTakesTheTargetOver) {
  // What is tested: A view with a vertical scroll bar; a second vertical
  //   bar given the same view as its target; then the first bar destroyed,
  //   the view destroyed and the second bar destroyed.
  // Success criteria: The second bar is the view's vertical scroll bar and
  //   the first bar has no target any more. Destroying the first bar leaves
  //   the second one registered; the destroyed view leaves the second bar
  //   without a target.
  // Why it matters: A view has one scroll bar per orientation. The first
  //   bar kept its target and, when it left, cleared the registration of
  //   the second bar, which the view then no longer told of its end: the
  //   second bar wrote into the destroyed view.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  auto target = std::make_unique<View>(gfx::Rect{0, 0, 100, 100}, "target",
                                       follow_left_top, ViewFlags{});
  auto first = std::make_unique<widgets::ScrollBar>(
      gfx::Rect{100, 0, 115, 100}, "first", target.get(), 0.0F, 100.0F,
      layout::Orientation::vertical);
  auto second = std::make_unique<widgets::ScrollBar>(
      gfx::Rect{115, 0, 130, 100}, "second", nullptr, 0.0F, 100.0F,
      layout::Orientation::vertical);

  // When
  second->set_target(target.get());
  const View* target_of_first = first->target();
  const bool second_registered =
      target->scroll_bar(layout::Orientation::vertical) == second.get();
  first.reset();
  const bool still_registered =
      target->scroll_bar(layout::Orientation::vertical) == second.get();
  target.reset();
  const View* target_of_second = second->target();
  second.reset();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(target_of_first, nullptr);
  EXPECT_TRUE(second_registered);
  EXPECT_TRUE(still_registered);
  EXPECT_EQ(target_of_second, nullptr);
}

TEST(ScrollBarTest, ANewOrientationMovesTheBarToTheTargetsOtherSide) {
  // What is tested: A horizontal scroll bar with a target view, turned
  //   vertical with set_orientation() and set to 30; then the bar destroyed
  //   and the view scrolled.
  // Success criteria: After the turn the bar is the view's vertical scroll
  //   bar and no longer its horizontal one, and its value scrolls the view
  //   down. Once the bar is destroyed the view has no scroll bar and scrolls
  //   freely.
  // Why it matters: The view names its bars by orientation. A turned bar
  //   stayed registered as the horizontal one; destroyed, it cleared the
  //   vertical entry and the view called into the freed bar when scrolled.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  View target(gfx::Rect{0, 0, 100, 100}, "target", follow_left_top,
              ViewFlags{});
  auto bar = std::make_unique<widgets::ScrollBar>(
      gfx::Rect{0, 100, 100, 115}, "bar", &target, 0.0F, 100.0F,
      layout::Orientation::horizontal);

  // When
  bar->set_orientation(layout::Orientation::vertical);
  const bool left_horizontal =
      target.scroll_bar(layout::Orientation::horizontal) == nullptr;
  const bool entered_vertical =
      target.scroll_bar(layout::Orientation::vertical) == bar.get();
  bar->set_value(30.0F);
  const gfx::Rect scrolled = target.bounds();
  bar.reset();
  const bool without_bars =
      target.scroll_bar(layout::Orientation::horizontal) == nullptr &&
      target.scroll_bar(layout::Orientation::vertical) == nullptr;
  target.scroll_to({500, 500});
  const gfx::Rect free = target.bounds();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(left_horizontal);
  EXPECT_TRUE(entered_vertical);
  EXPECT_EQ(scrolled.x0, 0);
  EXPECT_EQ(scrolled.y0, 30);
  EXPECT_TRUE(without_bars);
  EXPECT_EQ(free.x0, 500);
  EXPECT_EQ(free.y0, 500);
}

TEST(ScrollBarTest, NaNLeavesStepsAndProportionAsTheyAre) {
  // What is tested: A scroll bar with the steps 2 and 20 and the proportion
  //   0.5: set_steps() with NaN as the small step, as the large step and
  //   with two infinities; set_proportion() with NaN.
  // Success criteria: A step that is not a finite number keeps its old
  //   value while the other one is taken (2 and 30, then 3 and 30, then
  //   unchanged); the proportion stays 0.5.
  // Why it matters: NaN keeps the old value (ADR-138). It passed every
  //   comparison of the clamps and was stored, and a NaN proportion or step
  //   has no thumb to draw and no way back by a relative change.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ScrollBar bar({0, 0, 15, 200}, "bar", nullptr, 0.0F, 100.0F,
                         layout::Orientation::vertical);
  bar.set_steps(2.0F, 20.0F);
  bar.set_proportion(0.5F);
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float infinity = std::numeric_limits<float>::infinity();
  const auto steps = [&bar] {
    float small = -1;
    float large = -1;
    bar.get_steps(&small, &large);
    return std::pair{small, large};
  };

  // When
  bar.set_steps(nan, 30.0F);
  const auto small_kept = steps();
  bar.set_steps(3.0F, nan);
  const auto large_kept = steps();
  bar.set_steps(infinity, -infinity);
  const auto both_kept = steps();
  bar.set_proportion(nan);
  const float proportion = bar.proportion();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(small_kept, (std::pair{2.0F, 30.0F}));
  EXPECT_EQ(large_kept, (std::pair{3.0F, 30.0F}));
  EXPECT_EQ(both_kept, (std::pair{3.0F, 30.0F}));
  EXPECT_EQ(proportion, 0.5F);
}

TEST(ScrollBarTest, ABarTakenOutOfItsWindowLetsGoOfTheThumb) {
  // What is tested: A vertical scroll bar from 0 to 100 with a proportion
  //   of 0.5 in a window: its thumb pressed, the bar taken out of the window
  //   and added again without a release, then the mouse moved down over it.
  // Success criteria: The value stays 0: the thumb no longer follows the
  //   mouse.
  // Why it matters: The window drops the mouse capture of a view that
  //   leaves, so the release never reaches it. The bar kept the press and
  //   scrolled its target under a mouse that merely passed over it.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 300, 300}, "press");
  auto* bar = dynamic_cast<widgets::ScrollBar*>(
      window.add_child(std::make_unique<widgets::ScrollBar>(
          gfx::Rect{0, 0, 15, 200}, "bar", nullptr, 0.0F, 100.0F,
          layout::Orientation::vertical)));
  bar->set_proportion(0.5F);

  // When
  bar->mouse_down({7, 50});
  std::unique_ptr<View> taken = bar->remove_self();
  (void)window.add_child(std::move(taken));
  bar->mouse_moved({7, 120}, MouseTransit::inside, nullptr);
  const float moved = bar->value();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(moved, 0);
}

TEST(ScrollBarTest, AssistiveTechnologyStepsTheValue) {
  // What is tested: get_accessible_info() of a scroll bar from 0 to 100 at
  //   40 with steps 5 and 20, and with no place; perform_accessible_action()
  //   with increment, decrement and click.
  // Success criteria: The role is scroll_bar with value 40, minimum 0,
  //   maximum 100, step 5, and increment and decrement as actions.
  //   Increment steps to 45, decrement back to 40; click is not the bar's
  //   (an error, the value unchanged).
  // Why it matters: Screen readers announce and step scroll bars like
  //   sliders.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ScrollBar bar({0, 0, 15, 200}, "bar", nullptr, 0.0F, 100.0F,
                         layout::Orientation::vertical);
  bar.set_steps(5.0F, 20.0F);
  bar.set_value(40.0F);

  // When
  accessibility::AccessibleInfo info;
  bar.get_accessible_info(&info);
  bar.get_accessible_info(nullptr);
  const auto up = bar.perform_accessible_action(
      accessibility::AccessibleAction::increment, Message());
  const float stepped_up = bar.value();
  const auto down = bar.perform_accessible_action(
      accessibility::AccessibleAction::decrement, Message());
  const float stepped_down = bar.value();
  const auto click = bar.perform_accessible_action(
      accessibility::AccessibleAction::click, Message());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(info.role, accessibility::AccessibleRole::scroll_bar);
  EXPECT_EQ(info.numeric_value, 40);
  EXPECT_EQ(info.minimum, 0);
  EXPECT_EQ(info.maximum, 100);
  EXPECT_EQ(info.step, 5);
  EXPECT_TRUE(info.actions.has(accessibility::AccessibleAction::increment));
  EXPECT_TRUE(info.actions.has(accessibility::AccessibleAction::decrement));
  EXPECT_TRUE(up.has_value());
  EXPECT_EQ(stepped_up, 45);
  EXPECT_TRUE(down.has_value());
  EXPECT_EQ(stepped_down, 40);
  EXPECT_FALSE(click.has_value());
  EXPECT_EQ(bar.value(), 40);
}

TEST(ScrollBarTest, TheWheelScrollsInAnInactiveWindowToo) {
  // What is tested: A bar whose window became inactive: a press below the
  // thumb, then a wheel message with one step down.
  // Success criteria: The press does nothing, the wheel scrolls.
  // Why it matters: A desktop sends the wheel to the window under the mouse,
  // active or not, so that a user can scroll one window while typing in
  // another; a press in an inactive window only activates it.
  //
  // Given
  Window window({0, 0, 200, 200}, "inactive");
  auto* bar = dynamic_cast<widgets::ScrollBar*>(
      window.add_child(std::make_unique<widgets::ScrollBar>(
          gfx::Rect{0, 0, 15, 200}, "bar", nullptr, 0.0F, 100.0F,
          layout::Orientation::vertical)));
  bar->set_steps(1.0F, 10.0F);
  bar->set_proportion(0.25F);
  bar->window_activated(false);
  Message wheel(msg_mouse_wheel_changed);
  (void)wheel.add_float("be:wheel_delta_y", 1.0F);

  // When
  bar->mouse_down({7, 150});
  bar->mouse_up({7, 150});
  const float pressed = bar->value();
  bar->message_received(&wheel);

  // Then
  EXPECT_EQ(pressed, 0);
  EXPECT_GT(bar->value(), 0);
}

TEST(ScrollBarTest, ABarFromAnInactiveWindowWorksInAnActiveOne) {
  // What is tested: A bar told that its window became inactive, taken out of
  // it and added to an active window; the area below its thumb pressed.
  // Success criteria: In the inactive window the press does nothing; in the
  // active one it scrolls down by the large step, 10.
  // Why it matters: A window tells its views only when its activation changes:
  // the bar went on ignoring the mouse (defect analysis 2026-12-21T19-00-10,
  // finding 11).
  //
  // Given
  Window inactive({0, 0, 200, 200}, "inactive");
  Window active({0, 0, 200, 200}, "active");
  Message activated(msg_window_activated);
  (void)activated.add_bool("active", true);
  active.dispatch_message(&activated, &active);
  auto* bar = dynamic_cast<widgets::ScrollBar*>(
      inactive.add_child(std::make_unique<widgets::ScrollBar>(
          gfx::Rect{0, 0, 15, 200}, "bar", nullptr, 0.0F, 100.0F,
          layout::Orientation::vertical)));
  bar->set_steps(1.0F, 10.0F);
  bar->set_proportion(0.25F);
  bar->window_activated(false);

  // When
  bar->mouse_down({7, 150});
  bar->mouse_up({7, 150});
  const float ignored = bar->value();
  (void)active.add_child(bar->remove_self());
  bar->mouse_down({7, 150});
  bar->mouse_up({7, 150});

  // Then
  EXPECT_EQ(ignored, 0);
  EXPECT_EQ(bar->value(), 10);
}

}  // namespace
