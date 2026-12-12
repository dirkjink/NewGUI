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

#include <libngui/widgets/scroll_bar.hpp>

#include <chrono>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/clock.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/column_list_view.hpp>
#include <libngui/widgets/scroll_view.hpp>
#include <libngui/window.hpp>

#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// An overlay scroll bar the look drew: its opacity and flags.
struct Drawn {
  float opacity;
  look::ControlStateFlags flags;
};
std::vector<Drawn> gDrawn;

// A look whose scroll bars lie over the content; it records them into
// gDrawn.
class OverlayLook : public StubLook {
 public:
  look::LookInfo info() const override {
    return {"overlay", "Overlay", 1, look::ConformanceLevel::c1, {}};
  }

  bool scroll_bars_overlay() const override { return true; }

  void draw_overlay_scroll_bar(look::DrawContext&, gfx::Rect, gfx::Rect,
                               const gfx::Color&, look::ControlStateFlags flags,
                               BOrientation, float opacity) const override {
    gDrawn.push_back({opacity, flags});
  }
};

// \a window in the look "overlay".
void UseOverlayLook(BWindow& window) {
  static const bool registered = look::LookRegistry::get_default().add(
      "overlay", [] { return std::make_shared<const OverlayLook>(); });
  (void)registered;
  ASSERT_TRUE(window.SetControlLook("overlay").has_value());
}

// \a bar recorded anew with the current palette.
void Record(widgets::ScrollBar& bar) {
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  const look::Palette palette = look::Palette::current();
  bar.Invalidate();
  (void)bar.RecordTree({caps, palette, text, 1});
}

// The scroll bar settings for the test's lifetime with \a style.
class ScopedStyle {
 public:
  explicit ScopedStyle(widgets::ScrollBarStyle style)
      : fSaved(widgets::get_scroll_bar_info()) {
    widgets::ScrollBarInfo info = fSaved;
    info.style = style;
    EXPECT_TRUE(widgets::set_scroll_bar_info(info).has_value());
  }

  ~ScopedStyle() { (void)widgets::set_scroll_bar_info(fSaved); }

 private:
  widgets::ScrollBarInfo fSaved;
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
  BWindow overlayWindow({0, 0, 300, 100}, "overlay");
  UseOverlayLook(overlayWindow);
  BWindow plainWindow({0, 0, 300, 100}, "plain");
  const auto add = [](BWindow& window, widgets::ScrollBarStyle style) {
    const ScopedStyle scoped(style);
    return static_cast<widgets::ScrollBar*>(
        window.AddChild(std::make_unique<widgets::ScrollBar>(
            gfx::Rect{0, 0, 200, 15}, "bar", nullptr, 0.0f, 100.0f,
            BOrientation::Horizontal)));
  };

  // When
  const widgets::ScrollBar* fromLook =
      add(overlayWindow, widgets::ScrollBarStyle::from_look);
  const widgets::ScrollBar* legacy =
      add(overlayWindow, widgets::ScrollBarStyle::legacy);
  const widgets::ScrollBar* overlay =
      add(overlayWindow, widgets::ScrollBarStyle::overlay);
  const widgets::ScrollBar* plainFromLook =
      add(plainWindow, widgets::ScrollBarStyle::from_look);
  const widgets::ScrollBar* plainOverlay =
      add(plainWindow, widgets::ScrollBarStyle::overlay);

  // Then
  EXPECT_TRUE(fromLook->is_overlay());
  EXPECT_FALSE(legacy->is_overlay());
  EXPECT_TRUE(overlay->is_overlay());
  EXPECT_FALSE(plainFromLook->is_overlay());
  EXPECT_TRUE(plainOverlay->is_overlay());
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
  Clock::set_default(&clock);
  BWindow window({0, 0, 300, 100}, "fade");
  UseOverlayLook(window);
  auto* bar = static_cast<widgets::ScrollBar*>(
      window.AddChild(std::make_unique<widgets::ScrollBar>(
          gfx::Rect{0, 0, 200, 15}, "bar", nullptr, 0.0f, 100.0f,
          BOrientation::Horizontal)));
  bar->set_proportion(0.25f);
  gDrawn.clear();

  // When / Then
  Record(*bar);
  EXPECT_TRUE(gDrawn.empty());

  bar->set_value(10.0f);
  Record(*bar);
  ASSERT_EQ(gDrawn.size(), 1u);
  EXPECT_EQ(gDrawn.back().opacity, 1);

  clock.advance(1100ms);
  Record(*bar);
  ASSERT_EQ(gDrawn.size(), 2u);
  EXPECT_NEAR(gDrawn.back().opacity, 0.6f, 0.01f);

  clock.advance(200ms);
  Record(*bar);
  EXPECT_EQ(gDrawn.size(), 2u);

  bar->MouseMoved({50, 5}, BMouseTransit::Entered, nullptr);
  clock.advance(5s);
  Record(*bar);
  ASSERT_EQ(gDrawn.size(), 3u);
  EXPECT_EQ(gDrawn.back().opacity, 1);
  EXPECT_TRUE(gDrawn.back().flags.has(look::ControlState::hover));

  bar->MouseMoved({50, 50}, BMouseTransit::Exited, nullptr);
  clock.advance(1300ms);
  Record(*bar);
  EXPECT_EQ(gDrawn.size(), 3u);

  Clock::set_default(nullptr);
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
  BWindow overlayWindow({0, 0, 300, 200}, "overlay");
  UseOverlayLook(overlayWindow);
  BWindow plainWindow({0, 0, 300, 200}, "plain");
  const auto add = [](BWindow& window) {
    auto target = std::make_unique<BView>(gfx::Rect{0, 0, 180, 130}, "target",
                                          kFollowAll, BViewFlag::WillDraw);
    return static_cast<widgets::ScrollView*>(
        window.AddChild(std::make_unique<widgets::ScrollView>(
            "scroll", std::move(target), kFollowLeftTop, BViewFlags{}, true,
            true, BBorderStyle::Fancy)));
  };

  // When
  widgets::ScrollView* overlay = add(overlayWindow);
  widgets::ScrollView* plain = add(plainWindow);

  // Then
  const BView* target = overlay->FindView("target");
  const widgets::ScrollBar* vertical =
      overlay->ScrollBar(BOrientation::Vertical);
  const widgets::ScrollBar* horizontal =
      overlay->ScrollBar(BOrientation::Horizontal);
  ASSERT_NE(target, nullptr);
  const gfx::Rect bounds = overlay->Bounds();
  EXPECT_EQ(target->Frame().x1, bounds.x1 - 2);
  EXPECT_EQ(target->Frame().y1, bounds.y1 - 2);
  EXPECT_LT(vertical->Frame().x0, target->Frame().x1);
  EXPECT_LT(horizontal->Frame().y0, target->Frame().y1);
  EXPECT_EQ(overlay->ChildAt(0), target);
  const BView* plainTarget = plain->FindView("target");
  EXPECT_LE(plainTarget->Frame().x1,
            plain->ScrollBar(BOrientation::Vertical)->Frame().x0);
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
  //   end before both bars.
  // Why it matters: A column list lays out its bars itself, not through
  //   ScrollView; it kept their room, so the last column ended a bar's
  //   width before the edge on a look with overlay bars (macOS look's
  //   desktop test, 2026-12-04).
  //
  // Given
  BWindow overlayWindow({0, 0, 500, 200}, "overlay");
  UseOverlayLook(overlayWindow);
  BWindow plainWindow({0, 0, 300, 200}, "plain");
  const auto add = [](BWindow& window, float x) {
    return static_cast<widgets::ColumnListView*>(
        window.AddChild(std::make_unique<widgets::ColumnListView>(
            gfx::Rect{x, 0, x + 200, 150}, "list", kFollowLeftTop, BViewFlags{},
            BBorderStyle::Plain)));
  };

  // When
  widgets::ColumnListView* overlay = add(overlayWindow, 0);
  widgets::ColumnListView* withStatus = add(overlayWindow, 250);
  withStatus->add_status_view(std::make_unique<BView>(
      gfx::Rect{0, 0, 60, 10}, "status", kFollowLeftTop, BViewFlags{}));
  widgets::ColumnListView* plain = add(plainWindow, 0);
  widgets::ColumnListView* legacy = nullptr;
  {
    const ScopedStyle scoped(widgets::ScrollBarStyle::legacy);
    legacy = add(overlayWindow, 0);
  }

  // Then
  const auto parts = [](widgets::ColumnListView* list) {
    struct {
      BView* rows;
      BView* vertical;
      BView* horizontal;
    } found{list->scroll_view(), list->FindView("vertical"),
            list->FindView("horizontal")};
    return found;
  };
  const auto over = parts(overlay);
  ASSERT_NE(over.vertical, nullptr);
  ASSERT_NE(over.horizontal, nullptr);
  const float border = 1;
  EXPECT_EQ(over.rows->Frame().x1, overlay->Bounds().x1 - border);
  EXPECT_EQ(over.rows->Frame().y1, overlay->Bounds().y1 - border);
  EXPECT_LT(over.vertical->Frame().x0, over.rows->Frame().x1);
  EXPECT_LT(over.horizontal->Frame().y0, over.rows->Frame().y1);
  EXPECT_EQ(overlay->ChildAt(0), over.rows);
  const float barWidth = overlay->Look().scroll_bar_width(
      text::TextSystem::get_default(), BOrientation::Vertical);
  EXPECT_EQ(overlay->MinSize().w, legacy->MinSize().w - barWidth);

  const auto status = parts(withStatus);
  EXPECT_EQ(status.rows->Frame().x1, withStatus->Bounds().x1 - border);
  EXPECT_LE(status.rows->Frame().y1, status.horizontal->Frame().y0);

  const auto beside = parts(plain);
  EXPECT_LE(beside.rows->Frame().x1, beside.vertical->Frame().x0);
  EXPECT_LE(beside.rows->Frame().y1, beside.horizontal->Frame().y0);
}

}  // namespace
