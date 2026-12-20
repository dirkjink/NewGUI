/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// ScrollBar (Haiku's BScrollBar): its settings, value, range, steps and
// proportion, its target, its sizes, the mouse on its arrows, thumb and empty
// area, the repeat of a held button, the wheel, assistive technology and what
// it asks the look to draw.

#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include "support/scoped_look.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/range.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// A part of a scroll bar the look was asked to draw.
struct Part {
  std::string kind;  // "border", "up", "down", "left", "right", "thumb", "gap"
  gfx::Rect rect;
  look::ControlStateFlags flags;
  bool down;
  float opacity = 1;
};

std::mutex& parts_lock() {
  static std::mutex value;
  return value;
}
std::vector<Part>& parts() {
  static std::vector<Part> value;
  return value;
}

void add_part(Part part) {
  const std::scoped_lock lock(parts_lock());
  parts().push_back(std::move(part));
}

// A look that records the parts of the scroll bars it draws, with or
// without arrow buttons.
template <bool Arrows>
class BarLook : public StubLook {
 public:
  look::LookInfo info() const override {
    return {.id = Arrows ? "bar-arrows" : "bar-no-arrows",
            .display_name = "Bars",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  bool has_scroll_bar_arrows() const override { return Arrows; }

  void draw_scroll_bar_border(
      look::DrawContext& /*context*/, gfx::Rect rect,
      const gfx::Color& /*base*/, look::ControlStateFlags flags,
      layout::Orientation /*orientation*/) const override {
    add_part({.kind = "border", .rect = rect, .flags = flags, .down = false});
  }

  void draw_scroll_bar_button(look::DrawContext& /*context*/, gfx::Rect rect,
                              const gfx::Color& /*base*/,
                              const gfx::Color& /*text*/,
                              look::ControlStateFlags flags,
                              look::ArrowDirection direction,
                              layout::Orientation /*orientation*/,
                              bool down) const override {
    const char* kind = "up";
    switch (direction) {
      case look::ArrowDirection::down:
        kind = "down";
        break;
      case look::ArrowDirection::left:
        kind = "left";
        break;
      case look::ArrowDirection::right:
        kind = "right";
        break;
      default:
        break;
    }
    add_part({.kind = kind, .rect = rect, .flags = flags, .down = down});
  }

  void draw_scroll_bar_background(
      look::DrawContext& /*context*/, gfx::Rect& rect1, gfx::Rect& rect2,
      const gfx::Color& /*base*/, look::ControlStateFlags flags,
      layout::Orientation /*orientation*/) const override {
    add_part({.kind = "gap", .rect = rect1, .flags = flags, .down = false});
    add_part({.kind = "gap", .rect = rect2, .flags = flags, .down = false});
  }

  void draw_scroll_bar_thumb(look::DrawContext& /*context*/, gfx::Rect& rect,
                             const gfx::Color& /*base*/,
                             look::ControlStateFlags flags,
                             layout::Orientation /*orientation*/,
                             look::KnobStyle /*knob_style*/) const override {
    add_part({.kind = "thumb", .rect = rect, .flags = flags, .down = false});
  }

  void draw_overlay_scroll_bar(look::DrawContext& /*context*/,
                               gfx::Rect /*bar*/, gfx::Rect thumb,
                               const gfx::Color& /*base*/,
                               look::ControlStateFlags flags,
                               layout::Orientation /*orientation*/,
                               float opacity) const override {
    add_part({.kind = "overlay",
              .rect = thumb,
              .flags = flags,
              .down = false,
              .opacity = opacity});
  }
};

// \a window in the look with or without arrows.
void use_bar_look(Window& window, bool arrows) {
  static const bool registered =
      look::LookRegistry::get_default().add(
          "bar-arrows",
          [] { return std::make_shared<const BarLook<true>>(); }) &&
      look::LookRegistry::get_default().add("bar-no-arrows", [] {
        return std::make_shared<const BarLook<false>>();
      });
  (void)registered;
  ASSERT_TRUE(window.set_control_look(arrows ? "bar-arrows" : "bar-no-arrows")
                  .has_value());
}

// The parts \a bar asks the look to draw, recorded anew.
std::vector<Part> record(widgets::ScrollBar& bar) {
  {
    const std::scoped_lock lock(parts_lock());
    parts().clear();
  }
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  bar.invalidate();
  (void)bar.record_tree(
      {.caps = caps, .palette = palette, .text = text, .scale = 1});
  const std::scoped_lock lock(parts_lock());
  return parts();
}

// How much of the overlay scroll bar \a bar is drawn: 0 if not at all.
float opacity(widgets::ScrollBar& bar) {
  const std::vector<Part> drawn = record(bar);
  return drawn.empty() ? 0.0F : drawn.front().opacity;
}

// The kinds of \a drawn, in order, an arrow pressed marked with "*".
std::string kinds(const std::vector<Part>& drawn) {
  std::string result;
  for (const Part& part : drawn) {
    if (!result.empty()) {
      result += " ";
    }
    result += part.kind + (part.down ? "*" : "");
  }
  return result;
}

// The first part of \a kind in \a drawn, or one of the kind "missing".
Part part_of(const std::vector<Part>& drawn, const std::string& kind) {
  for (const Part& part : drawn) {
    if (part.kind == kind) {
      return part;
    }
  }
  return {.kind = "missing",
          .rect = gfx::Rect{0, 0, 0, 0},
          .flags = {},
          .down = false};
}

// The scroll bar settings for the test's lifetime, changed by \a change.
class ScopedInfo {
 public:
  template <typename Change>
  explicit ScopedInfo(Change change) : saved_(widgets::get_scroll_bar_info()) {
    widgets::ScrollBarInfo info = saved_;
    change(info);
    EXPECT_TRUE(widgets::set_scroll_bar_info(info).has_value());
  }

  ~ScopedInfo() { (void)widgets::set_scroll_bar_info(saved_); }
  ScopedInfo(const ScopedInfo&) = delete;
  ScopedInfo& operator=(const ScopedInfo&) = delete;
  ScopedInfo(ScopedInfo&&) = delete;
  ScopedInfo& operator=(ScopedInfo&&) = delete;

 private:
  widgets::ScrollBarInfo saved_;
};

// Sends the mouse event \a what at \a where with \a buttons and \a modifiers
// to \a window, as the platform does.
void send_mouse(const WindowRef& window, std::uint32_t what, gfx::Point where,
                std::int32_t buttons, ModifierFlags modifiers = {}) {
  platform::HeadlessWindow* platform = window.platform_window();
  ASSERT_NE(platform, nullptr);
  Message message(what);
  (void)message.add_int64("when", Clock::get_default().now().count());
  const gfx::Point offset = platform->frame_layout().content_offset;
  (void)message.add_point("where", {where.x + offset.x, where.y + offset.y});
  (void)message.add_int32("buttons", buttons);
  (void)message.add_int32("modifiers",
                          static_cast<std::int32_t>(modifiers.raw()));
  if (what == msg_mouse_down) {
    (void)message.add_int32("clicks", 1);
  }
  EXPECT_TRUE(platform->send(message).has_value());
}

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
  EXPECT_TRUE(defaults == widgets::ScrollBarInfo{});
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

TEST(ScrollBarTest, StepsAndProportionAreKeptInShape) {
  // What is tested: A horizontal scroll bar from 0 to 100 in a window with
  //   the look "bar-arrows": set_steps() with 1.4 and 20.6, the same again,
  //   get_steps() with one place only; set_proportion() to -1, 2, 0.5 and
  //   0.5 again; the thumb drawn with a proportion of 0 (from the large
  //   step), of 0.5 and of 1; set_orientation() to the same and the other
  //   orientation; set_border_highlighted() twice.
  // Success criteria: Steps are rounded (1, 21) and the same steps change
  //   nothing. Proportions are kept within 0 .. 1. Without a proportion the
  //   thumb is as long as the large step's share of twice the range (about
  //   a tenth of the bar); with 0.5 half the room between the arrows; with
  //   1 the whole room and the bar disabled. The orientation follows. A
  //   highlighted border draws the bar focused.
  // Why it matters: Haiku's steps are whole pixels, and its thumb shows the
  //   visible share of the target, from the page size when it is not known.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window window({0, 0, 300, 100}, "steps");
  use_bar_look(window, true);
  auto* bar = dynamic_cast<widgets::ScrollBar*>(
      window.add_child(std::make_unique<widgets::ScrollBar>(
          gfx::Rect{0, 0, 215, 15}, "bar", nullptr, 0.0F, 100.0F,
          layout::Orientation::horizontal)));
  const auto steps = [bar] {
    float small = -1;
    float large = -1;
    bar->get_steps(&small, &large);
    return std::pair{small, large};
  };
  const auto thumb_width = [bar] {
    return part_of(record(*bar), "thumb").rect.width();
  };

  // When
  bar->set_steps(1.4F, 20.6F);
  const auto rounded = steps();
  bar->set_steps(1.0F, 21.0F);
  const auto same = steps();
  float only_large = -1;
  bar->get_steps(nullptr, &only_large);
  float only_small = -1;
  bar->get_steps(&only_small, nullptr);
  const float from_large_step = thumb_width();
  bar->set_proportion(-1.0F);
  const float negative = bar->proportion();
  bar->set_proportion(2.0F);
  const float beyond = bar->proportion();
  const std::vector<Part> whole = record(*bar);
  bar->set_proportion(0.5F);
  bar->set_proportion(0.5F);
  const float half = bar->proportion();
  const float half_width = thumb_width();
  bar->set_orientation(layout::Orientation::horizontal);
  const layout::Orientation kept = bar->orientation();
  bar->set_border_highlighted(true);
  bar->set_border_highlighted(true);
  const std::vector<Part> highlighted = record(*bar);
  bar->set_orientation(layout::Orientation::vertical);
  const layout::Orientation turned = bar->orientation();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(rounded, (std::pair{1.0F, 21.0F}));
  EXPECT_EQ(same, (std::pair{1.0F, 21.0F}));
  EXPECT_EQ(only_large, 21);
  EXPECT_EQ(only_small, 1);
  // the room between the arrows: 215 - 2 (border) - 2 × 14 (arrows) - 1
  const float room = 215 - 2 - (2 * 14) - 1;
  EXPECT_NEAR(from_large_step, room * 21 / 200, 1.0F);
  EXPECT_EQ(negative, 0);
  EXPECT_EQ(beyond, 1);
  const Part whole_thumb = part_of(whole, "thumb");
  EXPECT_EQ(whole_thumb.kind, "thumb");
  EXPECT_NEAR(whole_thumb.rect.width(), room, 1.0F);
  EXPECT_TRUE(whole_thumb.flags.has(look::ControlState::disabled));
  EXPECT_EQ(half, 0.5F);
  EXPECT_NEAR(half_width, room / 2, 1.0F);
  EXPECT_EQ(kept, layout::Orientation::horizontal);
  EXPECT_EQ(turned, layout::Orientation::vertical);
  const Part border = part_of(highlighted, "border");
  EXPECT_EQ(border.kind, "border");
  EXPECT_TRUE(border.flags.has(look::ControlState::focused));
  EXPECT_FALSE(border.flags.has(look::ControlState::disabled));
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

TEST(ScrollBarTest, ItsSizeLeavesRoomForArrowsAndThumb) {
  // What is tested: get_preferred_size() (also with one place only),
  //   preferred_size(), min_size() and max_size() of a vertical and a
  //   horizontal scroll bar in the look "bar-arrows" (5 pixel wide bars)
  //   and in the look "bar-no-arrows".
  // Success criteria: Across, a bar is the look's width and one; along,
  //   it needs two arrows of 14 pixels and two smallest thumbs (15), and
  //   one pixel: 59; without arrows 31. Along, it may grow without limit.
  // Why it matters: Layouts size scroll bars by these; without arrows a bar
  //   may be shorter.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window with_arrows({0, 0, 300, 300}, "arrows");
  use_bar_look(with_arrows, true);
  Window without_arrows({0, 0, 300, 300}, "none");
  use_bar_look(without_arrows, false);
  const auto add = [](Window& window, layout::Orientation orientation) {
    return dynamic_cast<widgets::ScrollBar*>(
        window.add_child(std::make_unique<widgets::ScrollBar>(
            "bar", nullptr, 0.0F, 100.0F, orientation)));
  };
  widgets::ScrollBar* vertical =
      add(with_arrows, layout::Orientation::vertical);
  widgets::ScrollBar* horizontal =
      add(with_arrows, layout::Orientation::horizontal);
  widgets::ScrollBar* short_vertical =
      add(without_arrows, layout::Orientation::vertical);
  widgets::ScrollBar* short_horizontal =
      add(without_arrows, layout::Orientation::horizontal);

  // When
  float width = -1;
  float height = -1;
  vertical->get_preferred_size(&width, &height);
  float only_width = -1;
  vertical->get_preferred_size(&only_width, nullptr);
  float only_height = -1;
  horizontal->get_preferred_size(nullptr, &only_height);
  float horizontal_width = -1;
  horizontal->get_preferred_size(&horizontal_width, nullptr);
  vertical->get_preferred_size(nullptr, nullptr);
  const gfx::Size vertical_min = vertical->min_size();
  const gfx::Size vertical_max = vertical->max_size();
  const gfx::Size horizontal_preferred = horizontal->preferred_size();
  const gfx::Size horizontal_max = horizontal->max_size();
  const gfx::Size short_vertical_min = short_vertical->min_size();
  const gfx::Size short_horizontal_min = short_horizontal->min_size();
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(width, 6);
  EXPECT_EQ(height, 59);
  EXPECT_EQ(only_width, 6);
  EXPECT_EQ(only_height, 6);
  EXPECT_EQ(horizontal_width, 59);
  EXPECT_EQ(vertical_min, (gfx::Size{15, 59}));
  EXPECT_EQ(vertical_max.w, 6);
  EXPECT_EQ(vertical_max.h, layout::size_unlimited);
  EXPECT_EQ(horizontal_preferred, (gfx::Size{59, 6}));
  EXPECT_EQ(horizontal_max.w, layout::size_unlimited);
  EXPECT_EQ(horizontal_max.h, 6);
  EXPECT_EQ(short_vertical_min, (gfx::Size{15, 31}));
  EXPECT_EQ(short_horizontal_min, (gfx::Size{31, 15}));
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

// An application with the window "Bars": a vertical scroll bar "v" of
// 15 x 200 at 0, 0 and a horizontal one "h" of 200 x 15 at 20, 0, both from 0
// to 100 with steps 1 and 10 and a proportion of 0.25, with Haiku's single or
// double arrows. The window is active.
//
// With single arrows the vertical bar's arrows are at y 1 to 14 and 185 to
// 198, its thumb 43 pixels long; at the value v it starts at
// y = 15 + floor(v × 1.27).
class RunningBars {
 public:
  explicit RunningBars(bool double_arrows = false)
      : saved_(widgets::get_scroll_bar_info()),
        app_("application/x-vnd.ngui-scroll-bar-test"),
        driver_(app_) {
    text::TextSystem::set_default(&text_);
    widgets::ScrollBarInfo info = saved_;
    info.double_arrows = double_arrows;
    info.style = widgets::ScrollBarStyle::legacy;
    EXPECT_TRUE(widgets::set_scroll_bar_info(info).has_value());
    auto owned = std::make_unique<Window>(gfx::Rect{100, 100, 400, 400}, "Bars",
                                          WindowLook::titled);
    for (const auto& [name, frame, orientation] :
         {std::tuple{"v", gfx::Rect{0, 0, 15, 200},
                     layout::Orientation::vertical},
          std::tuple{"h", gfx::Rect{20, 0, 220, 15},
                     layout::Orientation::horizontal}}) {
      auto* bar = dynamic_cast<widgets::ScrollBar*>(
          owned->add_child(std::make_unique<widgets::ScrollBar>(
              frame, name, nullptr, 0.0F, 100.0F, orientation)));
      bar->set_steps(1.0F, 10.0F);
      bar->set_proportion(0.25F);
    }
    owned->show();
    window_messenger_ = *Looper::run(std::move(owned));
    EXPECT_TRUE(driver_.wait_for_idle().has_value());
    window_ = driver_.window("Bars");
    window_.platform_window()->activate();
    EXPECT_TRUE(driver_.wait_for_idle().has_value());
  }

  ~RunningBars() {
    (void)window_messenger_.send_message(msg_quit_requested);
    (void)window_messenger_.wait_for_looper_quit(5s);
    (void)widgets::set_scroll_bar_info(saved_);
    text::TextSystem::set_default(nullptr);
  }
  RunningBars(const RunningBars&) = delete;
  RunningBars& operator=(const RunningBars&) = delete;
  RunningBars(RunningBars&&) = delete;
  RunningBars& operator=(RunningBars&&) = delete;

  Driver& driver() { return driver_; }
  Application& application() { return app_; }
  const WindowRef& window() const { return window_; }
  const Messenger& messenger() const { return window_messenger_; }
  ViewRef bar(const char* name) const {
    return window_.find<widgets::ScrollBar>(name);
  }

  // The value of the bar \a name, after the application is idle.
  float value(const char* name) {
    EXPECT_TRUE(driver_.wait_for_idle().has_value());
    return bar(name)
        .with<widgets::ScrollBar>(
            [](widgets::ScrollBar& found) { return found.value(); })
        .value_or(-1.0F);
  }

  // Sets the value of the bar \a name.
  void set_value(const char* name, float value) const {
    (void)bar(name).with<widgets::ScrollBar>(
        [value](widgets::ScrollBar& found) {
          found.set_value(value);
          return true;
        });
  }

  // Presses at \a where with \a buttons and \a modifiers.
  void press(gfx::Point where, std::int32_t buttons = 1,
             ModifierFlags modifiers = {}) {
    send_mouse(window_, msg_mouse_down, where, buttons, modifiers);
    EXPECT_TRUE(driver_.wait_for_idle().has_value());
  }

  // Moves the mouse to \a where with \a buttons held.
  void move(gfx::Point where, std::int32_t buttons = 1) {
    send_mouse(window_, msg_mouse_moved, where, buttons);
    EXPECT_TRUE(driver_.wait_for_idle().has_value());
  }

  // Releases at \a where.
  void release(gfx::Point where) {
    send_mouse(window_, msg_mouse_up, where, 0);
    EXPECT_TRUE(driver_.wait_for_idle().has_value());
  }

  // Presses and releases at \a where.
  void click(gfx::Point where, std::int32_t buttons = 1,
             ModifierFlags modifiers = {}) {
    press(where, buttons, modifiers);
    release(where);
  }

  // Moves the clock on by \a steps of 25 ms, the repeat's interval.
  void tick(int steps = 1) {
    for (int i = 0; i < steps; i++) {
      EXPECT_TRUE(driver_.advance(25ms).has_value());
    }
  }

 private:
  TestEnvironment environment_;
  FixedTextSystem text_;
  widgets::ScrollBarInfo saved_;
  Application app_;
  Driver driver_;
  Messenger window_messenger_;
  WindowRef window_;
};

TEST(ScrollBarTest, ArrowsAndTheEmptyAreaStepTheValue) {
  // What is tested: In the window "Bars" (single arrows): clicks on the
  //   vertical bar's lower arrow, the same with Shift, its upper arrow, the
  //   empty area below the thumb and above it; on the horizontal bar's
  //   right arrow, the empty area right of its thumb and left of it.
  // Success criteria: The arrows step by the small step (0 → 1, → 0 after
  //   a large step), Shift by the large step (1 → 11); the empty area by
  //   the large step toward the click (10 → 20 → 10). Horizontally the
  //   same: 0 → 1 → 11 → 1.
  // Why it matters: Haiku's scroll bars step like this, and a page at a
  //   time with Shift or in the empty area.
  //
  // Given
  RunningBars bars;

  // When
  bars.click({7, 190});
  const float down = bars.value("v");
  bars.click({7, 190}, 1, Modifier::shift);
  const float shifted = bars.value("v");
  bars.click({7, 5});
  const float up = bars.value("v");
  bars.click({7, 150});
  const float below = bars.value("v");
  bars.click({7, 20});
  const float above = bars.value("v");
  bars.click({210, 7});
  const float right = bars.value("h");
  bars.click({170, 7});
  const float right_of_thumb = bars.value("h");
  bars.click({40, 7});
  const float left_of_thumb = bars.value("h");

  // Then
  EXPECT_EQ(down, 1);
  EXPECT_EQ(shifted, 11);
  EXPECT_EQ(up, 10);
  EXPECT_EQ(below, 20);
  EXPECT_EQ(above, 10);
  EXPECT_EQ(right, 1);
  EXPECT_EQ(right_of_thumb, 11);
  EXPECT_EQ(left_of_thumb, 1);
}

TEST(ScrollBarTest, TheThumbFollowsTheMouse) {
  // What is tested: In the window "Bars": the vertical bar at 10 (thumb at
  //   y 27 to 69), its thumb pressed at y 40, moved to y 104 and released;
  //   a click with the secondary button at y 150; on the horizontal bar a
  //   click with the secondary button at x 100 of the bar.
  // Success criteria: The thumb keeps the point where it was pressed under
  //   the mouse: 64 pixels of the 128 it can move give 62 (Haiku counts
  //   the range one more). The secondary button puts the middle of the
  //   thumb under the mouse: 92 vertically, 53 horizontally.
  // Why it matters: Dragging the thumb scrolls directly; Haiku's secondary
  //   click jumps there.
  //
  // Given
  RunningBars bars;
  bars.set_value("v", 10.0F);

  // When
  bars.press({7, 40});
  bars.move({7, 104});
  const float dragged = bars.value("v");
  bars.release({7, 104});
  bars.click({7, 150}, 2);
  const float jumped = bars.value("v");
  bars.click({120, 7}, 2);
  const float jumped_across = bars.value("h");

  // Then
  EXPECT_EQ(dragged, 62);
  EXPECT_EQ(jumped, 92);
  EXPECT_EQ(jumped_across, 53);
}

TEST(ScrollBarTest, AHeldArrowRepeatsWhileTheMouseIsOnIt) {
  // What is tested: In the window "Bars": the vertical bar's lower arrow
  //   pressed and held: 275 ms, then four times 25 ms; the mouse moved off
  //   the arrow for 50 ms, back onto it for 25 ms; released, 50 ms more.
  // Success criteria: The press steps at once (1); the repeat starts 300 ms
  //   after it and steps every 25 ms (5 after 375 ms). Off the arrow it
  //   pauses, back on it goes on (6); after the release it stops.
  // Why it matters: Holding an arrow scrolls on, as in Haiku, but only
  //   while the mouse stays on it.
  //
  // Given
  RunningBars bars;

  // When
  bars.press({7, 190});
  const float pressed = bars.value("v");
  ASSERT_TRUE(bars.driver().advance(275ms).has_value());
  const float waiting = bars.value("v");
  bars.tick(4);
  const float repeated = bars.value("v");
  bars.move({7, 100});
  bars.tick(2);
  const float paused = bars.value("v");
  bars.move({7, 190});
  bars.tick();
  const float resumed = bars.value("v");
  bars.release({7, 190});
  bars.tick(2);
  const float stopped = bars.value("v");

  // Then
  EXPECT_EQ(pressed, 1);
  EXPECT_EQ(waiting, 1);
  EXPECT_EQ(repeated, 5);
  EXPECT_EQ(paused, 5);
  EXPECT_EQ(resumed, 6);
  EXPECT_EQ(stopped, 6);
}

TEST(ScrollBarTest, AHeldArrowStopsWhenTheWindowIsDeactivated) {
  // What is tested: In the window "Bars": the vertical bar's lower arrow
  //   pressed and held for 375 ms; the window deactivated without a release,
  //   100 ms more; the window activated again, 100 ms more.
  // Success criteria: The repeat has stepped to 5 when the window loses the
  //   activation and stops there, also once the window is active again.
  // Why it matters: A bar works only in an active window, and whether the
  //   release still reaches a window that lost the activation is up to the
  //   platform. The repeat went on in the background until a release came.
  //
  // Given
  RunningBars bars;

  // When
  bars.press({7, 190});
  ASSERT_TRUE(bars.driver().advance(275ms).has_value());
  bars.tick(4);
  const float repeated = bars.value("v");
  bars.driver().platform().deactivate_all();
  ASSERT_TRUE(bars.driver().wait_for_idle().has_value());
  bars.tick(4);
  const float inactive = bars.value("v");
  bars.window().platform_window()->activate();
  ASSERT_TRUE(bars.driver().wait_for_idle().has_value());
  bars.tick(4);
  const float active_again = bars.value("v");
  bars.release({7, 190});

  // Then
  EXPECT_EQ(repeated, 5);
  EXPECT_EQ(inactive, 5);
  EXPECT_EQ(active_again, 5);
}

TEST(ScrollBarTest, AHeldEmptyAreaPagesTowardTheMouse) {
  // What is tested: In the window "Bars": the vertical bar's empty area
  //   pressed at y 150 and held for 300 ms and 10 × 25 ms; the mouse moved
  //   above the thumb, 10 × 25 ms more; released. Then at 50 the empty area
  //   pressed above the thumb, the mouse moved to y 150, 10 × 25 ms.
  // Success criteria: Paging stops when the thumb's middle would pass the
  //   mouse (at 90 of 92 under y 150); moved above it, paging turns around
  //   and goes down to 0. Pressed above, it pages up (40) and, the mouse
  //   moved below, turns around to 90.
  // Why it matters: Haiku pages toward the mouse while the empty area is
  //   held, and follows the mouse when it moves to the other side.
  //
  // Given
  RunningBars bars;

  // When
  bars.press({7, 150});
  ASSERT_TRUE(bars.driver().advance(300ms).has_value());
  bars.tick(10);
  const float paged = bars.value("v");
  bars.move({7, 20});
  bars.tick(10);
  const float turned = bars.value("v");
  bars.release({7, 20});
  bars.set_value("v", 50.0F);
  bars.press({7, 20});
  const float up = bars.value("v");
  bars.move({7, 150});
  ASSERT_TRUE(bars.driver().advance(300ms).has_value());
  bars.tick(10);
  const float turned_down = bars.value("v");
  bars.release({7, 150});

  // Then
  EXPECT_EQ(paged, 90);
  EXPECT_EQ(turned, 0);
  EXPECT_EQ(up, 40);
  EXPECT_EQ(turned_down, 90);
}

TEST(ScrollBarTest, DoubleArrowsStepBothWaysAtEachEnd) {
  // What is tested: In the window "Bars" with double arrows: on each bar
  //   the four arrows clicked, from the outer one at the start to the outer
  //   one at the end; each arrow pressed, the mouse moved off it and back
  //   while held, then released; the vertical thumb at 0 dragged by 50
  //   pixels.
  // Success criteria: The outer arrows step as single arrows do; the inner
  //   arrow at the start steps forward and the inner one at the end back:
  //   0 → 0 → 1 → 0 → 1 on both bars. Pressing each arrow steps once; the
  //   arrow is found again under the mouse after it moved off. The thumb
  //   moves between the inner arrows (49, the thumb moving 109 pixels).
  // Why it matters: Haiku's double arrows put a forward and a back arrow at
  //   both ends.
  //
  // Given
  RunningBars bars(true);
  const std::vector<gfx::Point> vertical = {
      {7, 5}, {7, 20}, {7, 180}, {7, 195}};
  const std::vector<gfx::Point> horizontal = {
      {25, 7}, {40, 7}, {200, 7}, {215, 7}};

  // When
  std::vector<float> vertical_values;
  for (const gfx::Point where : vertical) {
    bars.click(where);
    vertical_values.push_back(bars.value("v"));
  }
  std::vector<float> horizontal_values;
  for (const gfx::Point where : horizontal) {
    bars.click(where);
    horizontal_values.push_back(bars.value("h"));
  }
  bars.set_value("v", 50.0F);
  bars.set_value("h", 50.0F);
  for (const gfx::Point where : vertical) {
    bars.press(where);
    bars.move({where.x, 100});
    bars.move(where);
    bars.release(where);
  }
  for (const gfx::Point where : horizontal) {
    bars.press(where);
    bars.move({120, where.y});
    bars.move(where);
    bars.release(where);
  }
  bars.set_value("v", 0.0F);
  bars.press({7, 40});
  bars.move({7, 90});
  const float dragged = bars.value("v");
  bars.release({7, 90});

  // Then
  EXPECT_EQ(vertical_values, (std::vector<float>{0, 1, 0, 1}));
  EXPECT_EQ(horizontal_values, (std::vector<float>{0, 1, 0, 1}));
  EXPECT_EQ(bars.value("h"), 50);
  EXPECT_EQ(dragged, 49);
}

TEST(ScrollBarTest, TheWheelScrollsAndAnInactiveBarIgnoresTheMouse) {
  // What is tested: In the window "Bars": the wheel turned over the
  //   vertical bar by 2 down, by 1 sideways only, by 2 sideways and 1 down
  //   and by nothing; its "Frame" asked by scripting; the window
  //   deactivated and the lower arrow clicked; activated again, the bar's
  //   range made 0 .. 0 and the arrow clicked.
  // Success criteria: The wheel scrolls three small steps per notch (6),
  //   sideways only as down (9), down when both turn (12), nothing for
  //   nothing. Scripting reaches the view's properties. An inactive window's
  //   bar
  //   and a bar without a range ignore clicks.
  // Why it matters: The wheel over a scroll bar scrolls it as over its
  //   target; a bar of a window in the background is disabled, as Haiku's.
  //
  // Given
  RunningBars bars;
  const ViewRef vertical = bars.bar("v");

  // When
  ASSERT_TRUE(bars.driver().scroll(vertical, 0, 2).has_value());
  const float wheeled = bars.value("v");
  ASSERT_TRUE(bars.driver().scroll(vertical, 1, 0).has_value());
  const float sideways = bars.value("v");
  ASSERT_TRUE(bars.driver().scroll(vertical, 2, 1).has_value());
  const float both = bars.value("v");
  ASSERT_TRUE(bars.driver().scroll(vertical, 0, 0).has_value());
  const float still = bars.value("v");
  Message ask(msg_get_property);
  (void)ask.add_specifier("Frame");
  (void)ask.add_specifier("View", "v");
  (void)ask.add_specifier("Window", "Bars");
  Message frame;
  ASSERT_TRUE(
      Messenger(&bars.application()).send_message(ask, &frame, 5s).has_value());
  bars.driver().platform().deactivate_all();
  bars.click({7, 190});
  bars.move({7, 100}, 0);
  const float inactive = bars.value("v");
  bars.window().platform_window()->activate();
  (void)vertical.with<widgets::ScrollBar>([](widgets::ScrollBar& bar) {
    bar.set_range(0.0F, 0.0F);
    return true;
  });
  bars.click({7, 190});
  const float without_range = bars.value("v");

  // Then
  EXPECT_EQ(wheeled, 6);
  EXPECT_EQ(sideways, 9);
  EXPECT_EQ(both, 12);
  EXPECT_EQ(still, 12);
  EXPECT_EQ(frame.get_rect("result", {0, 0, 0, 0}), (gfx::Rect{0, 0, 15, 200}));
  EXPECT_EQ(inactive, 12);
  EXPECT_EQ(without_range, 0);
}

TEST(ScrollBarTest, ANewLookGivesOrTakesTheArrows) {
  // What is tested: The window "Bars" told that the application's look
  //   changed while it has the look "bar-no-arrows", then the look
  //   "bar-arrows"; the vertical bar's thumb at 0 each time, and a click at
  //   y 5; without arrows also a click at y 150 and the thumb dragged by 50
  //   pixels.
  // Success criteria: Without arrows the thumb starts right after the
  //   border (y 1) and a click at y 5 is on the thumb (the value stays 0);
  //   y 150 is in the empty area (a page, 10), and the thumb moves along the
  //   whole bar (43,
  //   the thumb moving 149 pixels);
  //   with arrows it starts after the upper arrow (y 15) and the click is
  //   on the arrow.
  // Why it matters: A look may leave out the arrows (18.13); a scroll bar
  //   takes the new look's geometry at once.
  //
  // Given
  RunningBars bars;
  const ViewRef vertical = bars.bar("v");
  const auto thumb_top = [&vertical] {
    return vertical
        .with<widgets::ScrollBar>([](widgets::ScrollBar& bar) {
          return part_of(record(bar), "thumb").rect.y0;
        })
        .value_or(-2.0F);
  };
  const auto relook = [&bars](const char* id) {
    (void)bars.bar("v").run(
        [id](View& view) { (void)view.window()->set_control_look(id); });
    EXPECT_TRUE(
        bars.messenger().send_message(Message(msg_look_changed)).has_value());
    EXPECT_TRUE(bars.driver().wait_for_idle().has_value());
  };
  {
    Window registering({0, 0, 10, 10}, "registering");
    use_bar_look(registering, true);
  }

  // When
  relook("bar-no-arrows");
  const float without = thumb_top();
  bars.click({7, 5});
  const float on_thumb = bars.value("v");
  bars.click({7, 150});
  const float paged = bars.value("v");
  bars.press({7, 20});
  bars.move({7, 70});
  const float dragged = bars.value("v");
  bars.release({7, 70});
  bars.set_value("v", 0.0F);
  relook("bar-arrows");
  const float with = thumb_top();
  bars.set_value("v", 5.0F);
  bars.click({7, 5});
  const float on_arrow = bars.value("v");

  // Then
  EXPECT_EQ(without, 1);
  EXPECT_EQ(on_thumb, 0);
  EXPECT_EQ(paged, 10);
  EXPECT_EQ(dragged, 43);
  EXPECT_EQ(with, 15);
  EXPECT_EQ(on_arrow, 4);
}

TEST(ScrollBarTest, TheLookDrawsArrowsGapsAndThumb) {
  // What is tested: What a vertical and a horizontal scroll bar ask the look
  //   "bar-arrows" to draw with single arrows, with double arrows, with
  //   double arrows but too short for them, and in the look "bar-no-arrows";
  //   with the lower arrow pressed; disabled by an inactive window.
  // Success criteria: A border, the arrows (up and down, or left and right;
  //   double: up, down, up, down), the gaps on both sides of the thumb and
  //   the thumb, in that order; too short a bar has single arrows, the look
  //   without arrows none. The pressed arrow is drawn down and activated.
  //   An inactive bar is drawn disabled.
  // Why it matters: The look draws what the scroll bar tells it; the
  //   arrows must match where the bar takes clicks.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Window with_arrows({0, 0, 300, 300}, "arrows");
  use_bar_look(with_arrows, true);
  Window without_arrows({0, 0, 300, 300}, "none");
  use_bar_look(without_arrows, false);
  const auto add = [](Window& window, gfx::Rect frame,
                      layout::Orientation orientation) {
    auto* bar = dynamic_cast<widgets::ScrollBar*>(
        window.add_child(std::make_unique<widgets::ScrollBar>(
            frame, "bar", nullptr, 0.0F, 100.0F, orientation)));
    bar->set_proportion(0.25F);
    return bar;
  };
  widgets::ScrollBar* vertical =
      add(with_arrows, gfx::Rect{0, 0, 15, 200}, layout::Orientation::vertical);
  widgets::ScrollBar* horizontal = add(with_arrows, gfx::Rect{0, 0, 200, 15},
                                       layout::Orientation::horizontal);
  widgets::ScrollBar* bare = add(without_arrows, gfx::Rect{0, 0, 15, 200},
                                 layout::Orientation::vertical);
  widgets::ScrollBar* doubled = nullptr;
  widgets::ScrollBar* doubled_across = nullptr;
  widgets::ScrollBar* too_short = nullptr;
  {
    const ScopedInfo scoped(
        [](widgets::ScrollBarInfo& info) { info.double_arrows = true; });
    doubled = add(with_arrows, gfx::Rect{0, 0, 15, 200},
                  layout::Orientation::vertical);
    doubled_across = add(with_arrows, gfx::Rect{0, 0, 200, 15},
                         layout::Orientation::horizontal);
    too_short = add(with_arrows, gfx::Rect{0, 0, 15, 80},
                    layout::Orientation::vertical);
  }

  // When
  const std::string single = kinds(record(*vertical));
  const std::string across = kinds(record(*horizontal));
  const std::string none = kinds(record(*bare));
  const std::string twice = kinds(record(*doubled));
  const std::string twice_across = kinds(record(*doubled_across));
  const std::string short_one = kinds(record(*too_short));
  vertical->mouse_down({7, 190});
  const std::vector<Part> pressed = record(*vertical);
  vertical->mouse_up({7, 190});
  vertical->window_activated(false);
  const std::vector<Part> inactive = record(*vertical);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(single, "border up down gap gap thumb");
  EXPECT_EQ(across, "border left right gap gap thumb");
  EXPECT_EQ(none, "border gap gap thumb");
  EXPECT_EQ(twice, "border up down up down gap gap thumb");
  EXPECT_EQ(twice_across, "border left right left right gap gap thumb");
  EXPECT_EQ(short_one, "border up down gap gap thumb");
  EXPECT_EQ(kinds(pressed), "border up down* gap gap thumb");
  ASSERT_EQ(pressed.size(), 6U);
  EXPECT_TRUE(pressed[2].flags.has(look::ControlState::activated));
  EXPECT_FALSE(pressed[1].flags.has(look::ControlState::activated));
  const Part inactive_thumb = part_of(inactive, "thumb");
  EXPECT_EQ(inactive_thumb.kind, "thumb");
  EXPECT_TRUE(inactive_thumb.flags.has(look::ControlState::disabled));
}

TEST(ScrollBarTest, ABarOutsideAWindowStepsWithoutRepeating) {
  // What is tested: A vertical scroll bar 15 x 200 from 0 to 100 outside a
  //   window: its lower arrow pressed twice without a release, released;
  //   the mouse moved over it with the range 0 .. 0; with a proportion of 1
  //   its thumb pressed and dragged; steps of 0 and the arrow pressed; the
  //   steps changed while a proportion is set. A bar made with a thumb that
  //   does not show the proportion (ScrollBarInfo::proportional false), drawn.
  // Success criteria: Each press steps once (2); without a window there is
  //   no repeat, and the mouse moving over or dragging on a bar that cannot
  //   scroll changes nothing. With steps of 0 the arrow does nothing. Changing
  //   the steps keeps a set proportion. The thumb of the other bar has the
  //   smallest size (15 pixels) whatever the proportion.
  // Why it matters: Scroll bars may be used before they are in a window;
  //   Haiku's fixed-size thumb is a setting.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  widgets::ScrollBar bar({0, 0, 15, 200}, "bar", nullptr, 0.0F, 100.0F,
                         layout::Orientation::vertical);
  bar.set_steps(1.0F, 10.0F);
  bar.set_proportion(0.5F);

  // When
  bar.mouse_down({7, 190});
  bar.mouse_down({7, 190});
  bar.mouse_up({7, 190});
  const float stepped = bar.value();
  bar.set_range(0.0F, 0.0F);
  bar.mouse_moved({7, 100}, MouseTransit::inside, nullptr);
  bar.set_range(0.0F, 100.0F);
  bar.set_value(2.0F);
  bar.set_proportion(1.0F);
  bar.mouse_down({7, 100});
  bar.mouse_moved({7, 150}, MouseTransit::inside, nullptr);
  bar.mouse_up({7, 150});
  const float unscrollable = bar.value();
  bar.set_proportion(0.5F);
  bar.set_steps(0.0F, 0.0F);
  bar.mouse_down({7, 190});
  bar.mouse_up({7, 190});
  const float no_step = bar.value();
  bar.set_steps(2.0F, 20.0F);
  const float proportion = bar.proportion();
  Part fixed_thumb = part_of({}, "thumb");
  {
    const ScopedInfo scoped(
        [](widgets::ScrollBarInfo& info) { info.proportional = false; });
    Window window({0, 0, 300, 300}, "fixed");
    use_bar_look(window, true);
    auto* fixed = dynamic_cast<widgets::ScrollBar*>(
        window.add_child(std::make_unique<widgets::ScrollBar>(
            gfx::Rect{0, 0, 15, 200}, "fixed", nullptr, 0.0F, 100.0F,
            layout::Orientation::vertical)));
    fixed->set_proportion(0.5F);
    fixed_thumb = part_of(record(*fixed), "thumb");
  }
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(stepped, 2);
  EXPECT_EQ(unscrollable, 2);
  EXPECT_EQ(no_step, 2);
  EXPECT_EQ(proportion, 0.5F);
  EXPECT_EQ(fixed_thumb.kind, "thumb");
  EXPECT_EQ(fixed_thumb.rect.height(), 15);
}

TEST(ScrollBarTest, AnOverlayBarShowsWhileItIsUsed) {
  // What is tested: Overlay scroll bars (ScrollBarInfo::style overlay) on a
  //   manual clock: one outside a window, scrolled and drawn 1.1 s later
  //   (into its fade); one in a window of the look "bar-arrows" with a
  //   proportion of 1, scrolled; one pressed on its thumb 5 s after it
  //   scrolled; the mouse moving over it from outside, inside but beyond
  //   its bounds, and leaving.
  // Success criteria: The bar outside a window fades as any (60 %). A bar
  //   that cannot scroll draws nothing, even while shown. A pressed bar is
  //   drawn fully, however long ago it scrolled. The mouse beyond the bounds
  //   counts as outside: no hover.
  // Why it matters: Overlay scroll bars appear while the user works with
  //   them and stay out of the way otherwise.
  //
  // Given
  ManualClock clock;
  Clock::set_default(&clock);
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  const ScopedInfo scoped([](widgets::ScrollBarInfo& info) {
    info.style = widgets::ScrollBarStyle::overlay;
  });
  Window window({0, 0, 300, 300}, "overlay");
  use_bar_look(window, true);
  const ScopedLook look("bar-arrows");
  widgets::ScrollBar loose({0, 0, 15, 200}, "loose", nullptr, 0.0F, 100.0F,
                           layout::Orientation::vertical);
  loose.set_proportion(0.25F);
  const auto add = [&window](float proportion) {
    auto* bar = dynamic_cast<widgets::ScrollBar*>(
        window.add_child(std::make_unique<widgets::ScrollBar>(
            gfx::Rect{0, 0, 15, 200}, "bar", nullptr, 0.0F, 100.0F,
            layout::Orientation::vertical)));
    bar->set_proportion(proportion);
    return bar;
  };
  widgets::ScrollBar* full = add(1.0F);
  widgets::ScrollBar* pressed = add(0.25F);

  // When
  loose.set_value(10.0F);
  clock.advance(1100ms);
  const float faded = opacity(loose);
  full->set_value(10.0F);
  const std::vector<Part> full_drawn = record(*full);
  pressed->set_value(10.0F);
  clock.advance(5s);
  pressed->mouse_down({7, 30});
  const float while_pressed = opacity(*pressed);
  pressed->mouse_up({7, 30});
  pressed->mouse_moved({7, 100}, MouseTransit::outside, nullptr);
  pressed->mouse_moved({70, 100}, MouseTransit::inside, nullptr);
  const float beyond = opacity(*pressed);
  pressed->mouse_moved({7, 100}, MouseTransit::entered, nullptr);
  const float on_it = opacity(*pressed);
  text::TextSystem::set_default(nullptr);
  Clock::set_default(nullptr);

  // Then
  EXPECT_NEAR(faded, 0.6F, 0.01F);
  EXPECT_TRUE(full_drawn.empty());
  EXPECT_EQ(while_pressed, 1);
  EXPECT_EQ(beyond, 0);
  EXPECT_EQ(on_it, 1);
}

}  // namespace
