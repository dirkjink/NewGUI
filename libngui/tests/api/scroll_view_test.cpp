/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// ScrollView (Haiku's BScrollView) beyond its frames (container_test.cpp):
// without a target, its sizes, borders on some sides, a layout of its own,
// a highlighted border, a new look and assistive technology.

#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/card_layout.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/list_view.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/scroll_view.hpp>
#include <libngui/widgets/string_item.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

std::mutex& frames_lock() {
  static std::mutex value;
  return value;
}
// The flags of the scroll view frames drawn.
std::vector<look::ControlStateFlags>& frames_drawn() {
  static std::vector<look::ControlStateFlags> value;
  return value;
}

// A look that records the flags of the scroll view frames it draws; with
// \a Overlay its scroll bars lie over the content.
template <bool Overlay>
class FrameLook : public StubLook {
 public:
  look::LookInfo info() const override {
    return {.id = Overlay ? "frames-overlay" : "frames",
            .display_name = "Frames",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  bool scroll_bars_overlay() const override { return Overlay; }

  void draw_scroll_view_frame(look::DrawContext& /*context*/, gfx::Rect& rect,
                              gfx::Rect /*vertical*/, gfx::Rect /*horizontal*/,
                              const gfx::Color& /*base*/,
                              BorderStyle /*border*/,
                              look::ControlStateFlags flags,
                              look::BorderFlags /*borders*/) const override {
    const std::scoped_lock lock(frames_lock());
    frames_drawn().push_back(flags);
    rect.inset_by(1, 1);
  }
};

// Registers the looks "frames" and "frames-overlay".
void register_frame_looks() {
  static const bool registered =
      look::LookRegistry::get_default().add(
          "frames",
          [] { return std::make_shared<const FrameLook<false>>(); }) &&
      look::LookRegistry::get_default().add("frames-overlay", [] {
        return std::make_shared<const FrameLook<true>>();
      });
  (void)registered;
}

// The flags of the frame \a view asks the look to draw, recorded anew;
// nullopt if it draws none.
std::optional<look::ControlStateFlags> frame_flags(View& view) {
  {
    const std::scoped_lock lock(frames_lock());
    frames_drawn().clear();
  }
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  view.invalidate();
  (void)view.record_tree(
      {.caps = caps, .palette = palette, .text = text, .scale = 1});
  const std::scoped_lock lock(frames_lock());
  if (frames_drawn().empty()) {
    return std::nullopt;
  }
  return frames_drawn().front();
}

// A target for a layout: minimum 50 x 20, preferred 400 x 300, unlimited.
std::unique_ptr<View> layout_target() {
  auto target = std::make_unique<View>("target");
  target->set_explicit_min_size({50, 20});
  target->set_explicit_preferred_size({400, 300});
  target->set_explicit_max_size(
      {layout::size_unlimited, layout::size_unlimited});
  return target;
}

TEST(ScrollViewTest, WithoutATargetItLeavesRoomForOne) {
  // What is tested: Scroll views at a frame without a target: one with both
  //   bars and a fancy border, one with only the vertical bar and a plain
  //   border; their sizes (get_preferred_size() also with one place only)
  //   and bars; then a target given to the first, and nothing given to the
  //   second twice.
  // Success criteria: Without a target the view is laid out for one of
  //   17 x 17, widened to the bars' minimum lengths (59): the first is 63 x
  //   63 with its horizontal bar along the bottom (-1, 47, 48, 62) and its
  //   vertical one along the right (47, -1, 62, 48). Its minimum and
  //   preferred sizes are 63 x 63, its maximum unlimited. The second, with
  //   room for 33 x 33 preferred, is 33 x 61 at least and 49 x 61
  //   preferred. A target given later fills the room inside the border up
  //   to the bars (2, 2, 47, 47); with
  //   no target to replace, giving none changes nothing.
  // Why it matters: Haiku's scroll view may be made before its target, as
  //   an empty frame with bars.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ScrollView both("both", nullptr, follow_left_top, ViewFlags{}, true,
                           true, BorderStyle::fancy);
  widgets::ScrollView vertical("vertical", nullptr, follow_left_top,
                               ViewFlags{}, false, true, BorderStyle::plain);

  // When
  float width = -1;
  float height = -1;
  both.get_preferred_size(&width, &height);
  float only_width = -1;
  vertical.get_preferred_size(&only_width, nullptr);
  float only_height = -1;
  vertical.get_preferred_size(nullptr, &only_height);
  const gfx::Size min = both.min_size();
  const gfx::Size max = both.max_size();
  const gfx::Size vertical_min = vertical.min_size();
  const gfx::Rect horizontal_bar =
      both.scroll_bar(layout::Orientation::horizontal)->frame();
  const gfx::Rect vertical_bar =
      both.scroll_bar(layout::Orientation::vertical)->frame();
  const gfx::Rect frame = both.frame();
  const std::unique_ptr<View> none = both.set_target(std::make_unique<View>(
      gfx::Rect{0, 0, 10, 10}, "target", follow_left_top, ViewFlags{}));
  const gfx::Rect target = both.target()->frame();
  const std::unique_ptr<View> still_none = vertical.set_target(nullptr);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(frame, (gfx::Rect{-2, -2, 61, 61}));
  EXPECT_EQ(horizontal_bar, (gfx::Rect{-1, 47, 48, 62}));
  EXPECT_EQ(vertical_bar, (gfx::Rect{47, -1, 62, 48}));
  EXPECT_EQ(width, 63);
  EXPECT_EQ(height, 63);
  EXPECT_EQ(min, (gfx::Size{63, 63}));
  EXPECT_EQ(max.w, layout::size_unlimited);
  EXPECT_EQ(max.h, layout::size_unlimited);
  EXPECT_EQ(vertical_min, (gfx::Size{33, 61}));
  EXPECT_EQ(only_width, 49);
  EXPECT_EQ(only_height, 61);
  EXPECT_EQ(none, nullptr);
  EXPECT_EQ(target, (gfx::Rect{2, 2, 47, 47}));
  EXPECT_EQ(still_none, nullptr);
  EXPECT_EQ(vertical.target(), nullptr);
}

TEST(ScrollViewTest, ANarrowTargetIsWidenedForItsBar) {
  // What is tested: Scroll views at a frame around a target 20 x 100: with a
  //   horizontal bar and a fancy border; with both bars and no border. Then
  //   a new target for the second, and its old one taken away.
  // Success criteria: The horizontal bar needs 59 pixels, so the first is
  //   made wide enough for it (63 with the border) and 118 high. The second
  //   is widened as well and, without a border, has no gap at the bars: 60
  //   x 115; its new target fills the room beside the bars, 45 x 100.
  //   Taking the target
  //   away gives it back and leaves the bars without one.
  // Why it matters: Haiku widens a scroll view so that its bars keep
  //   their arrows and thumb, and leaves no gap where there is no border.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  const auto target = [] {
    return std::make_unique<View>(gfx::Rect{0, 0, 20, 100}, "target",
                                  follow_left_top, ViewFlags{});
  };
  const widgets::ScrollView horizontal("horizontal", target(), follow_left_top,
                                       ViewFlags{}, true, false,
                                       BorderStyle::fancy);
  widgets::ScrollView borderless("borderless", target(), follow_left_top,
                                 ViewFlags{}, true, true, BorderStyle::none);

  // When
  const gfx::Rect widened = horizontal.frame();
  const gfx::Rect bare = borderless.frame();
  const std::unique_ptr<View> old = borderless.set_target(target());
  const gfx::Rect replaced = borderless.target()->frame();
  const std::unique_ptr<View> taken = borderless.set_target(nullptr);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(widened.width(), 63);
  EXPECT_EQ(widened.height(), 118);
  EXPECT_EQ(bare.width(), 60);
  EXPECT_EQ(bare.height(), 115);
  ASSERT_NE(old, nullptr);
  EXPECT_EQ(replaced, (gfx::Rect{0, 0, 45, 100}));
  EXPECT_NE(taken, nullptr);
  EXPECT_EQ(borderless.target(), nullptr);
  EXPECT_EQ(borderless.scroll_bar(layout::Orientation::vertical)->target(),
            nullptr);
}

TEST(ScrollViewTest, InALayoutItsBordersAndLayoutMayChange) {
  // What is tested: Scroll views for a layout with both bars around a
  //   target of minimum 50 x 20 and preferred 400 x 300: one resized to
  //   200 x 100 and laid out, then with only the left and top border
  //   (twice), then only the right and bottom one, then a plain border, then no
  //   border; its maximum and preferred size. One for a layout with a card
  //   layout of its own. One at a frame given borders on some sides.
  //   resize_to_preferred() of a scroll view outside and in a window.
  // Success criteria: With the left and top border only, the target starts
  //   at 2, 2 and reaches 184 x 84 (the bars at the right and bottom); with
  //   the right and bottom one only it starts at 0, 0;
  //   with a plain border it starts at 1, 1; without a border at 0, 0 and
  //   ends at the bars (185 x 85). Its preferred size is the target's plus
  //   the bars and borders, its maximum unlimited. With a layout of its
  //   own the scroll view leaves the target to it (the empty card layout
  //   leaves it where it was). A scroll view at a frame keeps all
  //   borders. Only in a window does resize_to_preferred() resize it.
  // Why it matters: Layouts may leave out sides of the border where the
  //   scroll view meets the window's edge, as Haiku's do.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 400, 300}, "layout");
  auto* scroll_view = dynamic_cast<widgets::ScrollView*>(
      window.add_child(std::make_unique<widgets::ScrollView>(
          "scroll", layout_target(), ViewFlags{}, true, true)));
  View* target = scroll_view->target();
  scroll_view->resize_to(200, 100);
  scroll_view->layout(true);
  widgets::ScrollView carded("carded", layout_target(), ViewFlags{}, true,
                             true);
  widgets::ScrollView at_frame(
      "frame",
      std::make_unique<View>(gfx::Rect{0, 0, 50, 50}, "target", follow_left_top,
                             ViewFlags{}),
      follow_left_top, ViewFlags{}, true, true);
  widgets::ScrollView loose("loose", layout_target(), ViewFlags{}, true, true);
  loose.resize_to(10, 10);

  // When
  const look::BorderFlags left_top = look::Border::left | look::Border::top;
  scroll_view->set_borders(left_top);
  scroll_view->set_borders(left_top);
  const look::BorderFlags borders = scroll_view->borders();
  const gfx::Rect two_sides = target->frame();
  scroll_view->set_borders(look::Border::right | look::Border::bottom);
  const gfx::Rect other_sides = target->frame();
  scroll_view->set_borders(look::all_borders);
  scroll_view->set_border(BorderStyle::plain);
  const gfx::Rect plain = target->frame();
  scroll_view->set_border(BorderStyle::none);
  const gfx::Rect none = target->frame();
  const gfx::Size preferred = scroll_view->preferred_size();
  const gfx::Size max = scroll_view->max_size();
  (void)carded.set_layout(std::make_unique<layout::CardLayout>());
  carded.resize_to(200, 100);
  const gfx::Rect before_card = carded.target()->frame();
  carded.layout(true);
  const gfx::Rect in_card = carded.target()->frame();
  at_frame.set_borders(left_top);
  const look::BorderFlags kept = at_frame.borders();
  loose.resize_to_preferred();
  const gfx::Rect loose_frame = loose.frame();
  scroll_view->resize_to_preferred();
  const gfx::Rect resized = scroll_view->frame();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(borders, left_top);
  EXPECT_EQ(two_sides, (gfx::Rect{2, 2, 186, 86}));
  EXPECT_EQ(other_sides, (gfx::Rect{0, 0, 184, 84}));
  EXPECT_EQ(plain.x0, 1);
  EXPECT_EQ(plain.y0, 1);
  EXPECT_EQ(none, (gfx::Rect{0, 0, 185, 85}));
  EXPECT_EQ(preferred, (gfx::Size{415, 315}));
  EXPECT_EQ(max.w, layout::size_unlimited);
  EXPECT_EQ(max.h, layout::size_unlimited);
  EXPECT_EQ(in_card, before_card);
  EXPECT_NE(in_card, (gfx::Rect{2, 2, 184, 84}));
  EXPECT_EQ(kept, look::all_borders);
  EXPECT_EQ(loose_frame.width(), 10);
  EXPECT_EQ(resized.width(), 415);
  EXPECT_EQ(resized.height(), 315);
}

TEST(ScrollViewTest, AFocusedListHighlightsTheBorder) {
  // What is tested: In a running application, a list in a scroll view with
  //   a fancy border and both bars, in a window of the look "frames": the
  //   frame drawn; the list clicked (it takes the focus); the frame drawn;
  //   the window deactivated, the frame drawn; set_border_highlighted() on
  //   a scroll view with a plain border, twice the same on the fancy one.
  // Success criteria: The frame is drawn focused only while the list has
  //   the focus and the window is active; is_border_highlighted() follows
  //   the focus. A plain border cannot be highlighted (not_supported), the
  //   same highlighting again is no error.
  // Why it matters: Haiku shows which scrolled list or text has the
  //   keyboard by the scroll view's border.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  register_frame_looks();
  Application app("application/x-vnd.ngui-scroll-view-test");
  Driver driver(app);
  auto owned = std::make_unique<Window>(gfx::Rect{100, 100, 400, 300}, "Lists",
                                        WindowLook::titled);
  ASSERT_TRUE(owned->set_control_look("frames").has_value());
  auto list =
      std::make_unique<widgets::ListView>(gfx::Rect{0, 0, 150, 100}, "list");
  for (const char* label : {"one", "two", "three"}) {
    list->add_item(std::make_unique<widgets::StringItem>(label));
  }
  (void)owned->add_child(std::make_unique<widgets::ScrollView>(
      "scroll", std::move(list), follow_left_top, ViewFlags{}, true, true,
      BorderStyle::fancy));
  (void)owned->add_child(std::make_unique<widgets::ScrollView>(
      "plain", nullptr, follow_left_top, ViewFlags{}, false, true,
      BorderStyle::plain));
  owned->show();
  const Messenger window_messenger = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const WindowRef window = driver.window("Lists");
  const ViewRef scroll = window.find<widgets::ScrollView>("scroll");
  const ViewRef plain = window.find<widgets::ScrollView>("plain");
  const auto drawn = [&scroll] {
    return scroll
        .with<widgets::ScrollView>([](widgets::ScrollView& view) {
          const std::optional<look::ControlStateFlags> flags =
              frame_flags(view);
          return flags.has_value() && flags->has(look::ControlState::focused);
        })
        .value_or(false);
  };
  const auto highlighted = [&scroll] {
    return scroll
        .with<widgets::ScrollView>([](widgets::ScrollView& view) {
          return view.is_border_highlighted();
        })
        .value_or(false);
  };

  // When
  const bool before = drawn();
  ASSERT_TRUE(driver.click(window.find<widgets::ListView>("list")).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const bool focused = drawn();
  const bool is_highlighted = highlighted();
  driver.platform().deactivate_all();
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const bool inactive = drawn();
  const auto refused =
      plain
          .with<widgets::ScrollView>([](widgets::ScrollView& view) {
            return view.set_border_highlighted(true);
          })
          .value_or(std::expected<void, Error>());
  const auto again =
      scroll
          .with<widgets::ScrollView>([](widgets::ScrollView& view) {
            return view.set_border_highlighted(true);
          })
          .value_or(std::expected<void, Error>());
  ASSERT_TRUE(window_messenger.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window_messenger.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_FALSE(before);
  EXPECT_TRUE(focused);
  EXPECT_TRUE(is_highlighted);
  EXPECT_FALSE(inactive);
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::not_supported);
  EXPECT_TRUE(again.has_value());
}

TEST(ScrollViewTest, ANewLookLaysTheBarsOverOrBeside) {
  // What is tested: In a running application, a scroll view for a layout
  //   with both bars, one with only the horizontal bar and one without a
  //   target, in a window of the look "frames"; the window's look
  //   made "frames-overlay" and the application's look change announced;
  //   then "frames" again; the scroll view's accessible info; "Hidden" set
  //   by scripting.
  // Success criteria: Beside the content the target ends before the
  //   vertical bar; after the change to the overlay look it reaches under
  //   it (and under the horizontal bar of the other one), and after the
  //   change back it ends before it again. Without a target there is
  //   nothing to lay the bars over: they stay in their place. The role is
  //   scroll_view; scripting reaches the view's own properties.
  // Why it matters: A look may change while the application runs; the
  //   scroll view follows it at once (18.15).
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  register_frame_looks();
  Application app("application/x-vnd.ngui-scroll-view-look-test");
  Driver driver(app);
  auto owned = std::make_unique<Window>(gfx::Rect{100, 100, 400, 300}, "Look",
                                        WindowLook::titled);
  ASSERT_TRUE(owned->set_control_look("frames").has_value());
  auto* scroll_view = dynamic_cast<widgets::ScrollView*>(
      owned->add_child(std::make_unique<widgets::ScrollView>(
          "scroll", layout_target(), ViewFlags{}, true, true)));
  scroll_view->resize_to(200, 100);
  auto* across = dynamic_cast<widgets::ScrollView*>(
      owned->add_child(std::make_unique<widgets::ScrollView>(
          "across", layout_target(), ViewFlags{}, true, false)));
  across->resize_to(200, 100);
  (void)owned->add_child(std::make_unique<widgets::ScrollView>(
      "empty", nullptr, follow_left_top, ViewFlags{}, true, true));
  owned->show();
  const Messenger window_messenger = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const ViewRef scroll =
      driver.window("Look").find<widgets::ScrollView>("scroll");
  const auto under_horizontal_bar = [&driver] {
    return driver.window("Look")
        .find<widgets::ScrollView>("across")
        .with<widgets::ScrollView>([](widgets::ScrollView& view) {
          return view.target()->frame().y1 >
                 view.scroll_bar(layout::Orientation::horizontal)->frame().y0;
        })
        .value_or(false);
  };
  const auto empty_first_child = [&driver] {
    return driver.window("Look")
        .find<widgets::ScrollView>("empty")
        .with<widgets::ScrollView>([](widgets::ScrollView& view) {
          return view.child_at(0) ==
                 view.scroll_bar(layout::Orientation::horizontal);
        })
        .value_or(false);
  };
  const auto under_bar = [&scroll] {
    return scroll
        .with<widgets::ScrollView>([](widgets::ScrollView& view) {
          return view.target()->frame().x1 >
                 view.scroll_bar(layout::Orientation::vertical)->frame().x0;
        })
        .value_or(false);
  };
  const auto relook = [&](const char* id) {
    (void)scroll.run(
        [id](View& view) { (void)view.window()->set_control_look(id); });
    EXPECT_TRUE(
        window_messenger.send_message(Message(msg_look_changed)).has_value());
    EXPECT_TRUE(driver.wait_for_idle().has_value());
  };

  // When
  const bool beside = under_bar();
  relook("frames-overlay");
  const bool over = under_bar();
  const bool over_across = under_horizontal_bar();
  const bool empty_unchanged = empty_first_child();
  relook("frames");
  const bool beside_again = under_bar();
  Message hide(msg_set_property);
  (void)hide.add_bool("data", true);
  (void)hide.add_specifier("Hidden");
  (void)hide.add_specifier("View", "empty");
  (void)hide.add_specifier("Window", "Look");
  Message reply;
  ASSERT_TRUE(Messenger(&app).send_message(hide, &reply, 5s).has_value());
  const bool hidden =
      driver.window("Look").find<widgets::ScrollView>("empty").with<View>(
          [](View& view) { return view.is_hidden(); }) == true;
  const auto role =
      scroll.with<widgets::ScrollView>([](widgets::ScrollView& view) {
        accessibility::AccessibleInfo info;
        view.get_accessible_info(&info);
        view.get_accessible_info(nullptr);
        return info.role;
      });
  ASSERT_TRUE(window_messenger.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window_messenger.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_FALSE(beside);
  EXPECT_TRUE(over);
  EXPECT_TRUE(over_across);
  EXPECT_TRUE(empty_unchanged);
  EXPECT_FALSE(beside_again);
  EXPECT_TRUE(hidden);
  EXPECT_EQ(role, accessibility::AccessibleRole::scroll_view);
}

TEST(ScrollViewTest, ScrollViewsWithOneBarOrNoneSetUpWhatTheyHave) {
  // What is tested: Scroll views for a layout around a target of preferred
  //   400 x 300, resized to 200 x 100: one with only the vertical bar, one
  //   with only the horizontal bar around a scroll view aware target, one
  //   without bars and without a target (laid out, then given a target), and
  //   one with only the vertical bar asked to highlight its fancy border; a
  //   scroll view at a frame without a target given a plain border.
  // Success criteria: The vertical bar gets its range from the target
  //   (299 - 99 = 200); a scroll view aware target sets up its bar itself:
  //   the horizontal bar keeps 0 .. 1000. Without bars a target fills the
  //   whole inside of the border. One bar is highlighted as well as two.
  //   Without a target a new border still resizes the scroll view by the
  //   border's difference.
  // Why it matters: Scroll views with one bar are the common case (lists,
  //   text views); their target may set up the bars itself.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 400, 300}, "bars");
  const auto add = [&window](std::unique_ptr<View> target, bool horizontal,
                             bool vertical) {
    auto* view = dynamic_cast<widgets::ScrollView*>(
        window.add_child(std::make_unique<widgets::ScrollView>(
            "scroll", std::move(target), ViewFlags{}, horizontal, vertical)));
    view->resize_to(200, 100);
    view->layout(true);
    return view;
  };
  widgets::ScrollView* vertical = add(layout_target(), false, true);
  std::unique_ptr<View> aware = layout_target();
  aware->set_flags(aware->flags() | ViewFlag::scroll_view_aware |
                   ViewFlag::full_update_on_resize);
  widgets::ScrollView* horizontal = add(std::move(aware), true, false);
  widgets::ScrollView* bare = add(nullptr, false, false);
  widgets::ScrollView empty_frame("empty", nullptr, follow_left_top,
                                  ViewFlags{}, true, true, BorderStyle::fancy);

  // When
  const float max =
      vertical->scroll_bar(layout::Orientation::vertical)->range().max;
  const float aware_max =
      horizontal->scroll_bar(layout::Orientation::horizontal)->range().max;
  (void)bare->set_target(layout_target());
  const gfx::Rect bare_target = bare->target()->frame();
  const auto highlighted = vertical->set_border_highlighted(true);
  const gfx::Rect before = empty_frame.frame();
  empty_frame.set_border(BorderStyle::plain);
  const gfx::Rect after = empty_frame.frame();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(max, 200);
  EXPECT_EQ(aware_max, 1000);
  EXPECT_EQ(bare_target, (gfx::Rect{2, 2, 198, 98}));
  EXPECT_TRUE(highlighted.has_value());
  EXPECT_TRUE(vertical->is_border_highlighted());
  EXPECT_EQ(after.x0, before.x0 + 1);
  EXPECT_EQ(after.width(), before.width() - 2);
}

TEST(ScrollViewTest, ATargetTakenOutAsAChildIsNoLongerTheTarget) {
  // What is tested: Two scroll views for a layout with both bars around a
  //   list each, in a window. The first list is taken out with
  //   remove_self() and destroyed; the scroll view is then asked for its
  //   sizes, laid out, resized and given a new border. The second list is
  //   taken out and kept, its scroll view destroyed, and the list then told
  //   to take and give up the focus.
  // Success criteria: The first scroll view has no target any more, sizes
  //   itself as one without a target and its bars scroll nothing. The list
  //   taken out of the second one has no scroll bars and is no longer the
  //   target of a scroll view, so it does not reach for the destroyed one.
  // Why it matters: remove_child() and remove_self() are open to every
  //   program and tell nobody. The scroll view kept the pointer to the
  //   target that had left and used it in the next layout, and the list
  //   kept the pointer to its scroll view (use-after-free both ways).
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 600, 300}, "taken");
  const auto add = [&window](const char* name) {
    auto list = std::make_unique<widgets::ListView>("list");
    list->add_item(std::make_unique<widgets::StringItem>("one"));
    auto* view = dynamic_cast<widgets::ScrollView*>(
        window.add_child(std::make_unique<widgets::ScrollView>(
            name, std::move(list), ViewFlags{}, true, true)));
    view->resize_to(200, 100);
    view->layout(true);
    return view;
  };
  widgets::ScrollView* first = add("first");
  widgets::ScrollView* second = add("second");
  widgets::ScrollView without("without", nullptr, ViewFlags{}, true, true);

  // When
  std::unique_ptr<View> destroyed = first->target()->remove_self();
  destroyed.reset();
  const View* target = first->target();
  const View* scrolled_vertically =
      first->scroll_bar(layout::Orientation::vertical)->target();
  const View* scrolled_horizontally =
      first->scroll_bar(layout::Orientation::horizontal)->target();
  const gfx::Size min = first->min_size();
  const gfx::Size preferred = first->preferred_size();
  const gfx::Size max = first->max_size();
  first->resize_to(220, 120);
  first->layout(true);
  first->set_border(BorderStyle::plain);

  std::unique_ptr<View> kept = second->target()->remove_self();
  auto* list = dynamic_cast<widgets::ListView*>(kept.get());
  const bool bars_left =
      list != nullptr &&
      list->scroll_bar(layout::Orientation::vertical) == nullptr &&
      list->scroll_bar(layout::Orientation::horizontal) == nullptr;
  std::unique_ptr<View> gone = second->remove_self();
  gone.reset();
  View* added = window.add_child(std::move(kept));
  added->make_focus(true);
  added->make_focus(false);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(target, nullptr);
  EXPECT_EQ(scrolled_vertically, nullptr);
  EXPECT_EQ(scrolled_horizontally, nullptr);
  EXPECT_EQ(min, without.min_size());
  EXPECT_EQ(preferred, without.preferred_size());
  EXPECT_EQ(max, without.max_size());
  EXPECT_TRUE(bars_left);
}

TEST(ScrollViewTest, ATargetWithoutAnExtentShowsWhole) {
  // What is tested: A scroll view for a layout with both bars around a
  //   target whose preferred size is 1 x 1, resized to 1 x 1.
  // Success criteria: Both bars have the proportion 1: all of the target
  //   shows.
  // Why it matters: The proportion is the room divided by the target's
  //   extent, both counted one less than the pixels, so here 0 / 0. The
  //   bars stored that NaN.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 300, 300}, "extent");
  auto target = std::make_unique<View>("target");
  target->set_explicit_min_size({1, 1});
  target->set_explicit_preferred_size({1, 1});
  auto* view = dynamic_cast<widgets::ScrollView*>(
      window.add_child(std::make_unique<widgets::ScrollView>(
          "scroll", std::move(target), ViewFlags{}, true, true,
          BorderStyle::none)));

  // When
  view->resize_to(1, 1);
  const float horizontal =
      view->scroll_bar(layout::Orientation::horizontal)->proportion();
  const float vertical =
      view->scroll_bar(layout::Orientation::vertical)->proportion();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(horizontal, 1);
  EXPECT_EQ(vertical, 1);
}

}  // namespace
