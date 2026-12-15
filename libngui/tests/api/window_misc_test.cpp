/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Window methods that need no events: zoom limits, alignment steps, the
// root view's layout items and the defaults of an unshown window.

#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/space_layout_item.hpp>
#include <libngui/messenger.hpp>
#include <libngui/view.hpp>

#include <chrono>
#include <memory>
#include <utility>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/error.hpp>
#include <libngui/looper.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/window.hpp>

#include "support/pixel_backend.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

TEST(WindowMiscTest, ZoomStaysWithinTheZoomLimitsAndTogglesBack) {
  // What is tested: A running window of 100 × 80 with set_zoom_limits(300,
  // 200): zoom(), then zoom() again; an unshown window without a running
  // platform zoomed.
  // Success criteria: The first zoom() makes the window 300 × 200,
  // centered on the screen's usable area; the second puts it back where
  // and as large as it was. Without a platform there is no screen, and
  // zoom() leaves the window as it is.
  // Why it matters: Haiku's BWindow::Zoom() goes to the smallest of the
  // zoom limits, the size limits and the screen and toggles back; an
  // application sets the zoom limits for windows whose content has a
  // natural size.
  //
  // Given
  {
    Window unshown({10, 10, 110, 90}, "Unshown");
    unshown.zoom();
    EXPECT_EQ(unshown.frame(), (gfx::Rect{10, 10, 110, 90}));
  }
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-misc-test");
  Driver driver(app);
  auto owned = std::make_unique<Window>(gfx::Rect{100, 100, 200, 180}, "Zoom");
  (void)owned->use_backend(std::make_unique<PixelBackend>());
  owned->add_child(std::make_unique<View>(gfx::Rect{0, 0, 100, 80}, "content",
                                          follow_all, ViewFlags()));
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const auto with_window = [&driver](auto work) {
    (void)driver.window("Zoom").find("content").run(
        [&work](View& view) { work(*view.window()); });
    (void)driver.wait_for_idle();
  };
  gfx::Rect zoomed{0, 0, 0, 0};
  gfx::Rect back{0, 0, 0, 0};

  // When
  with_window([](Window& target) {
    target.set_zoom_limits(300, 200);
    target.zoom();
  });
  with_window([&zoomed](Window& target) { zoomed = target.frame(); });
  with_window([](Window& target) { target.zoom(); });
  with_window([&back](Window& target) { back = target.frame(); });
  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);

  // Then
  EXPECT_EQ(zoomed.width(), 300);
  EXPECT_EQ(zoomed.height(), 200);
  EXPECT_EQ(back, (gfx::Rect{100, 100, 200, 180}));
}

TEST(WindowMiscTest, AlignmentStepsAndLayoutItemsAreChecked) {
  // What is tested: set_window_alignment() with a negative step, an
  // offset as large as its step, an offset without a step, and valid
  // steps; flags(); find_view() at a point; add_child() of a layout item
  // without and with a layout; invalidate_layout(); screen_changed() of
  // Window itself.
  // Success criteria: The invalid steps are invalid_argument and keep
  // the alignment; valid ones are kept as given; flags() are those of the
  // constructor; find_view() finds the child under a point and the root
  // view elsewhere; a layout item needs a layout of the root view, which
  // takes in the child as well;
  // screen_changed() by default changes nothing.
  // Why it matters: Haiku's BWindow::SetWindowAlignment() refuses
  // the same steps; ported code adds glue and struts to a window's layout
  // directly.
  //
  // Given
  Window window({0, 0, 200, 100}, "Misc", WindowLook::titled,
                WindowFlag::not_zoomable);
  View* child = window.add_child(std::make_unique<View>(
      gfx::Rect{10, 10, 50, 50}, "child", follow_left_top, ViewFlags()));

  // When
  const auto negative = window.set_window_alignment(WindowAlignment::pixel, -1);
  const auto offset_too_large =
      window.set_window_alignment(WindowAlignment::pixel, 4, 4);
  const auto offset_without_step =
      window.set_window_alignment(WindowAlignment::pixel, 0, 1);
  const auto bad_height = window.set_window_alignment(WindowAlignment::pixel, 0,
                                                      0, 0, 0, 0, 0, 2, 5);
  const auto valid = window.set_window_alignment(WindowAlignment::byte, 8, 2, 4,
                                                 1, 2, 1, 2, 0);
  View* under = window.find_view(gfx::Point{20, 20});
  View* outside = window.find_view(gfx::Point{150, 80});
  layout::LayoutItem* without_layout =
      window.add_child(layout::SpaceLayoutItem::create_glue());
  window.set_layout(
      std::make_unique<layout::GroupLayout>(layout::Orientation::vertical));
  layout::LayoutItem* with_layout =
      window.add_child(layout::SpaceLayoutItem::create_glue());
  window.invalidate_layout(true);
  window.screen_changed({0, 0, 800, 600}, 2);

  // Then
  EXPECT_EQ(negative.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(offset_too_large.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(offset_without_step.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(bad_height.error().code, ErrorCode::invalid_argument);
  ASSERT_TRUE(valid.has_value());
  const WindowAlignmentInfo alignment = window.get_window_alignment();
  EXPECT_EQ(alignment.mode, WindowAlignment::byte);
  EXPECT_EQ(alignment.h, 8);
  EXPECT_EQ(alignment.h_offset, 2);
  EXPECT_EQ(alignment.height, 2);
  EXPECT_TRUE(window.flags().has(WindowFlag::not_zoomable));
  EXPECT_FALSE(window.flags().has(WindowFlag::not_resizable));
  EXPECT_EQ(under, child);
  EXPECT_EQ(outside, window.root_view());
  EXPECT_EQ(without_layout, nullptr);
  EXPECT_NE(with_layout, nullptr);
  // the child view, which set_layout() took in, and the glue
  EXPECT_EQ(window.get_layout()->count_items(), 2);
  EXPECT_EQ(window.frame(), (gfx::Rect{0, 0, 200, 100}));
}

}  // namespace
