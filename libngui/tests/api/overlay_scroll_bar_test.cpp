/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Scroll bars over their content (specification 18.15): the look's style
// (ControlLook::scroll_bars_overlay()) or the application's
// (ScrollBarInfo::style); shown while they scroll or the mouse is on them,
// then fading out (draw_overlay_scroll_bar()); a scroll view lays them over
// its target.

#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/clock.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/scroll_bar.hpp>
#include <libngui/widgets/scroll_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <memory>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// An overlay scroll bar the look drew: its opacity and flags.
struct Drawn {
  float opacity;
  look::ControlStateFlags flags;
};
std::vector<Drawn>& drawn() {
  static std::vector<Drawn> value;
  return value;
}

// A look whose scroll bars lie over the content; it records them into
// drawn.
class OverlayLook : public StubLook {
 public:
  look::LookInfo info() const override {
    return {.id = "overlay",
            .display_name = "Overlay",
            .version = 1,
            .required = look::ConformanceLevel::c1,
            .extended_caps = {}};
  }

  bool scroll_bars_overlay() const override { return true; }

  void draw_overlay_scroll_bar(look::DrawContext& /*context*/,
                               gfx::Rect /*bar*/, gfx::Rect /*thumb*/,
                               const gfx::Color& /*base*/,
                               look::ControlStateFlags flags,
                               layout::Orientation /*orientation*/,
                               float opacity) const override {
    drawn().push_back({opacity, flags});
  }
};

// \a window in the look "overlay".
void use_overlay_look(Window& window) {
  static const bool registered =
      look::LookRegistry::get_default()
          .add("overlay", [] { return std::make_shared<const OverlayLook>(); })
          .has_value();
  (void)registered;
  ASSERT_TRUE(window.set_control_look("overlay").has_value());
}

// \a bar recorded anew with the current palette.
void record(widgets::ScrollBar& bar) {
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  bar.invalidate();
  (void)bar.record_tree(
      {.caps = caps, .palette = palette, .text = text, .scale = 1});
}

// The scroll bar settings for the test's lifetime with \a style.
class ScopedStyle {
 public:
  explicit ScopedStyle(widgets::ScrollBarStyle style)
      : saved_(widgets::get_scroll_bar_info()) {
    widgets::ScrollBarInfo info = saved_;
    info.style = style;
    EXPECT_TRUE(widgets::set_scroll_bar_info(info).has_value());
  }

  ~ScopedStyle() { (void)widgets::set_scroll_bar_info(saved_); }
  ScopedStyle(const ScopedStyle&) = delete;
  ScopedStyle& operator=(const ScopedStyle&) = delete;
  ScopedStyle(ScopedStyle&&) = delete;
  ScopedStyle& operator=(ScopedStyle&&) = delete;

 private:
  widgets::ScrollBarInfo saved_;
};

TEST(OverlayScrollBarTest, TheStyleIsTheLooksOrTheApplications) {
  // What is tested: Scroll bars in a window whose look lies them over the
  //   content, made with the settings' style from_look (the default),
  //   legacy and overlay; and one in a window of the default look made
  //   with overlay.
  // Success criteria: from_look and overlay lie over the content, legacy
  //   not; with the default look only overlay does.
  // Why it matters: The look decides how scroll bars are by default, as
  //   macOS's do; an application may still want them always beside the
  //   content, or over it with any look.
  //
  // Given
  Window overlay_window({0, 0, 300, 100}, "overlay");
  use_overlay_look(overlay_window);
  Window plain_window({0, 0, 300, 100}, "plain");
  const auto add = [](Window& window, widgets::ScrollBarStyle style) {
    const ScopedStyle scoped(style);
    return dynamic_cast<widgets::ScrollBar*>(
        window.add_child(std::make_unique<widgets::ScrollBar>(
            gfx::Rect{0, 0, 200, 15}, "bar", nullptr, 0.0F, 100.0F,
            layout::Orientation::horizontal)));
  };

  // When
  const widgets::ScrollBar* from_look =
      add(overlay_window, widgets::ScrollBarStyle::from_look);
  const widgets::ScrollBar* legacy =
      add(overlay_window, widgets::ScrollBarStyle::legacy);
  const widgets::ScrollBar* overlay =
      add(overlay_window, widgets::ScrollBarStyle::overlay);
  const widgets::ScrollBar* plain_from_look =
      add(plain_window, widgets::ScrollBarStyle::from_look);
  const widgets::ScrollBar* plain_overlay =
      add(plain_window, widgets::ScrollBarStyle::overlay);

  // Then
  EXPECT_TRUE(from_look->is_overlay());
  EXPECT_FALSE(legacy->is_overlay());
  EXPECT_TRUE(overlay->is_overlay());
  EXPECT_FALSE(plain_from_look->is_overlay());
  EXPECT_TRUE(plain_overlay->is_overlay());
}

TEST(OverlayScrollBarTest, ItShowsWhileItScrollsAndFadesOut) {
  // What is tested: An overlay scroll bar from 0 to 100 with a proportion
  //   of 0.25 on a manual clock, recorded: at first; after it scrolled; a
  //   second later and 100 ms more (into the fade of 250 ms); 200 ms more;
  //   then with the mouse on it 5 s later; and after the mouse left it,
  //   1.3 s later.
  // Success criteria: At first nothing is drawn; after scrolling it is
  //   drawn fully; 1.1 s after, at 60 % (100 of 250 ms faded); 1.3 s after,
  //   not at all. With the mouse on it, fully and with ControlState::hover,
  //   however long; 1.3 s after the mouse left, not at all.
  // Why it matters: macOS shows overlay scroll bars only while the content
  //   scrolls or the mouse is near, so that they do not cover it, and fades
  //   them out instead of letting them vanish.
  //
  // Given
  ManualClock clock;
  const ScopedDefault<Clock> scoped_clock(&clock);
  Window window({0, 0, 300, 100}, "fade");
  use_overlay_look(window);
  auto* bar = dynamic_cast<widgets::ScrollBar*>(
      window.add_child(std::make_unique<widgets::ScrollBar>(
          gfx::Rect{0, 0, 200, 15}, "bar", nullptr, 0.0F, 100.0F,
          layout::Orientation::horizontal)));
  bar->set_proportion(0.25F);
  drawn().clear();

  // When / Then
  record(*bar);
  EXPECT_TRUE(drawn().empty());

  bar->set_value(10.0F);
  record(*bar);
  ASSERT_EQ(drawn().size(), 1U);
  EXPECT_EQ(drawn().back().opacity, 1);

  clock.advance(1100ms);
  record(*bar);
  ASSERT_EQ(drawn().size(), 2U);
  EXPECT_NEAR(drawn().back().opacity, 0.6F, 0.01F);

  clock.advance(200ms);
  record(*bar);
  EXPECT_EQ(drawn().size(), 2U);

  bar->mouse_moved({50, 5}, MouseTransit::entered, nullptr);
  clock.advance(5s);
  record(*bar);
  ASSERT_EQ(drawn().size(), 3U);
  EXPECT_EQ(drawn().back().opacity, 1);
  EXPECT_TRUE(drawn().back().flags.has(look::ControlState::hover));

  bar->mouse_moved({50, 50}, MouseTransit::exited, nullptr);
  clock.advance(1300ms);
  record(*bar);
  EXPECT_EQ(drawn().size(), 3U);
}

TEST(OverlayScrollBarTest, AScrollViewLaysItsBarsOverItsTarget) {
  // What is tested: A scroll view with a fancy border and both bars,
  //   200 x 150 around a target, added to a window whose look lies the
  //   bars over the content; the same in a window of the default look.
  // Success criteria: Over the content the target fills the whole inside
  //   of the border, the bars lie over its right and bottom edge, and they
  //   come after it among the children (drawn over it). Beside the content
  //   the target ends before the bars.
  // Why it matters: Overlay bars take no room of their own; the content
  //   reaches the scroll view's edge and scrolls under them.
  //
  // Given
  Window overlay_window({0, 0, 300, 200}, "overlay");
  use_overlay_look(overlay_window);
  Window plain_window({0, 0, 300, 200}, "plain");
  const auto add = [](Window& window) {
    auto target = std::make_unique<View>(gfx::Rect{0, 0, 180, 130}, "target",
                                         follow_all, ViewFlag::will_draw);
    return dynamic_cast<widgets::ScrollView*>(
        window.add_child(std::make_unique<widgets::ScrollView>(
            "scroll", std::move(target), follow_left_top, ViewFlags{}, true,
            true, BorderStyle::fancy)));
  };

  // When
  widgets::ScrollView* overlay = add(overlay_window);
  widgets::ScrollView* plain = add(plain_window);

  // Then
  const View* target = overlay->find_view("target");
  const widgets::ScrollBar* vertical =
      overlay->scroll_bar(layout::Orientation::vertical);
  const widgets::ScrollBar* horizontal =
      overlay->scroll_bar(layout::Orientation::horizontal);
  ASSERT_NE(target, nullptr);
  const gfx::Rect bounds = overlay->bounds();
  EXPECT_EQ(target->frame().x1, bounds.x1 - 2);
  EXPECT_EQ(target->frame().y1, bounds.y1 - 2);
  EXPECT_LT(vertical->frame().x0, target->frame().x1);
  EXPECT_LT(horizontal->frame().y0, target->frame().y1);
  EXPECT_EQ(overlay->child_at(0), target);
  const View* plain_target = plain->find_view("target");
  EXPECT_LE(plain_target->frame().x1,
            plain->scroll_bar(layout::Orientation::vertical)->frame().x0);
}

TEST(OverlayScrollBarTest, AColumnListLaysItsBarsOverItsRows) {
  // What is tested: Column lists 200 x 150 with a plain border and both
  //   bars, added to a window whose look lies the bars over the content,
  //   without and with a status view (60 wide); the same without a status
  //   view in a window of the default look.
  // Success criteria: Over the content the rows reach the border on the
  //   right, the vertical bar lies over their right edge and comes after
  //   them among the children; without a status view they also reach the
  //   bottom border under the horizontal bar, with one they end above the
  //   bottom row the status view shares with the bar. Its minimal width is
  //   a bar's width less than that of a list in the same window whose bars
  //   lie beside the content (style legacy). Beside the content the rows
  //   end before both bars. All bars are as wide as a ScrollBar wants to
  //   be, one pixel more than the look's scroll_bar_width().
  // Why it matters: A column list lays out its bars itself, not through
  //   ScrollView; it kept their room, so the last column ended a bar's
  //   width before the edge on a look with overlay bars (macOS look's
  //   desktop test, 2026-12-04).
  //
  // Given
  Window overlay_window({0, 0, 500, 200}, "overlay");
  use_overlay_look(overlay_window);
  Window plain_window({0, 0, 300, 200}, "plain");
  const auto add = [](Window& window, float x) {
    return dynamic_cast<widgets::ColumnListView*>(
        window.add_child(std::make_unique<widgets::ColumnListView>(
            gfx::Rect{x, 0, x + 200, 150}, "list", follow_left_top, ViewFlags{},
            BorderStyle::plain)));
  };

  // When
  widgets::ColumnListView* overlay = add(overlay_window, 0);
  widgets::ColumnListView* with_status = add(overlay_window, 250);
  (void)with_status->add_status_view(std::make_unique<View>(
      gfx::Rect{0, 0, 60, 10}, "status", follow_left_top, ViewFlags{}));
  widgets::ColumnListView* plain = add(plain_window, 0);
  widgets::ColumnListView* legacy = nullptr;
  {
    const ScopedStyle scoped(widgets::ScrollBarStyle::legacy);
    legacy = add(overlay_window, 0);
  }

  // Then
  const auto parts = [](widgets::ColumnListView* list) {
    struct {
      View* rows;
      View* vertical;
      View* horizontal;
    } found{.rows = list->scroll_view(),
            .vertical = list->find_view("vertical"),
            .horizontal = list->find_view("horizontal")};
    return found;
  };
  const auto over = parts(overlay);
  ASSERT_NE(over.vertical, nullptr);
  ASSERT_NE(over.horizontal, nullptr);
  const float border = 1;
  EXPECT_EQ(over.rows->frame().x1, overlay->bounds().x1 - border);
  EXPECT_EQ(over.rows->frame().y1, overlay->bounds().y1 - border);
  EXPECT_LT(over.vertical->frame().x0, over.rows->frame().x1);
  EXPECT_LT(over.horizontal->frame().y0, over.rows->frame().y1);
  EXPECT_EQ(overlay->child_at(0), over.rows);
  const float bar_width =
      overlay->look().scroll_bar_width(text::TextSystem::get_default(),
                                       layout::Orientation::vertical) +
      1;
  EXPECT_EQ(over.vertical->frame().width(), bar_width);
  EXPECT_EQ(over.horizontal->frame().height(), bar_width);
  EXPECT_EQ(overlay->min_size().w, legacy->min_size().w - bar_width);

  const auto status = parts(with_status);
  EXPECT_EQ(status.rows->frame().x1, with_status->bounds().x1 - border);
  EXPECT_LE(status.rows->frame().y1, status.horizontal->frame().y0);

  const auto beside = parts(plain);
  float own_width = 0;
  dynamic_cast<widgets::ScrollBar*>(beside.vertical)
      ->get_preferred_size(&own_width, nullptr);
  EXPECT_EQ(beside.vertical->frame().width(), own_width);
  EXPECT_EQ(beside.horizontal->frame().height(), own_width);
  EXPECT_LE(beside.rows->frame().x1, beside.vertical->frame().x0);
  EXPECT_LE(beside.rows->frame().y1, beside.horizontal->frame().y0);
}

}  // namespace
