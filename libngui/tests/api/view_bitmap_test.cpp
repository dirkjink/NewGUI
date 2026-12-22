/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// A view's background (Haiku's SetViewBitmap(), AdoptViewColors(),
// HasDefaultColors(), HasSystemColors()) and left_top().

#include "support/pixel_backend.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/messenger.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// The destinations of the images in the window's last frame, as the dump
// writes them ("[x0 y0 x1 y1]").
std::vector<std::string> image_destinations(const Window& window) {
  std::vector<std::string> destinations;
  if (window.display_list() == nullptr) {
    return destinations;
  }
  const std::string text = gfx::dump_text(*window.display_list());
  for (std::size_t at = text.find(" dst="); at != std::string::npos;
       at = text.find(" dst=", at + 1)) {
    const std::size_t end = text.find(']', at);
    destinations.push_back(text.substr(at + 5, end - at - 4));
  }
  return destinations;
}

TEST(ViewBitmapTest, ABitmapLiesBehindTheView) {
  // What is tested: A view of 100 × 60 with a bitmap of 10 × 10 at
  // {20, 20, 30, 30}: once, tiled across, in a row, in a column; once
  // with the rule right-bottom while the view grows by 50 × 40; the
  // bitmap at its own place (the short set_view_bitmap()); a tile of one
  // pixel over 300 × 300; clear_view_bitmap().
  // Success criteria: One image at the destination; tiled 60 from the
  // view's left top corner; a row of 10 at y 20; a column of 6 at x 20;
  // the destination follows the size to {70, 60, 80, 70}; the short form
  // lies at {0, 0, 10, 10}; the tiny tile stops at 65,536 images; none
  // once cleared.
  // Why it matters: Haiku's views get backgrounds from SetViewBitmap()
  // (Tracker's desktop, About windows); a tiny tile must not make a list
  // without end.
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-view-bitmap-test");
  Driver driver(app);
  auto owned = std::make_unique<Window>(gfx::Rect{100, 100, 400, 400}, "Bitmap",
                                        WindowLook::titled);
  (void)owned->use_backend(std::make_unique<PixelBackend>());
  owned->add_child(std::make_unique<View>(gfx::Rect{0, 0, 100, 60}, "back",
                                          follow_left_top, ViewFlags()));
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  (void)driver.wait_for_idle();
  const gfx::Bitmap bitmap({0, 0, 10, 10}, gfx::ColorSpace::rgba32);
  const gfx::Rect source = {0, 0, 10, 10};
  const gfx::Rect destination = {20, 20, 30, 30};
  const auto images = [&driver](const auto& change) {
    (void)driver.window("Bitmap").find("back").run(
        [&change](View& view) { change(view); });
    (void)driver.wait_for_idle();
    std::vector<std::string> found;
    (void)driver.window("Bitmap").find("back").run([&found](View& view) {
      view.window()->update_if_needed();
      found = image_destinations(*view.window());
    });
    return found;
  };

  // When
  const auto once = images([&](View& view) {
    view.set_view_bitmap(bitmap, source, destination, follow_left_top,
                         ViewBitmapTiling::none);
  });
  const auto both = images(
      [&](View& view) { view.set_view_bitmap(bitmap, source, destination); });
  const auto row = images([&](View& view) {
    view.set_view_bitmap(bitmap, source, destination, follow_left_top,
                         ViewBitmapTiling::horizontal);
  });
  const auto column = images([&](View& view) {
    view.set_view_bitmap(bitmap, source, destination, follow_left_top,
                         ViewBitmapTiling::vertical);
  });
  const auto followed = images([&](View& view) {
    view.set_view_bitmap(bitmap, source, destination,
                         {.horizontal = HorizontalFollow::right,
                          .vertical = VerticalFollow::bottom},
                         ViewBitmapTiling::none);
    view.resize_by(50, 40);
  });
  const auto own = images([&](View& view) {
    view.resize_to(100, 60);
    view.set_view_bitmap(bitmap, follow_left_top, ViewBitmapTiling::none);
  });
  const auto tiny = images([&](View& view) {
    view.resize_to(300, 300);
    view.set_view_bitmap(bitmap, source, {0, 0, 1, 1});
  });
  const auto cleared = images([](View& view) { view.clear_view_bitmap(); });
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(once, std::vector<std::string>{"[20 20 30 30]"});
  ASSERT_EQ(both.size(), 60U);
  EXPECT_EQ(both.front(), "[0 0 10 10]");
  EXPECT_EQ(both.back(), "[90 50 100 60]");
  ASSERT_EQ(row.size(), 10U);
  EXPECT_EQ(row.front(), "[0 20 10 30]");
  ASSERT_EQ(column.size(), 6U);
  EXPECT_EQ(column.front(), "[20 0 30 10]");
  EXPECT_EQ(followed, std::vector<std::string>{"[70 60 80 70]"});
  EXPECT_EQ(own, std::vector<std::string>{"[0 0 10 10]"});
  EXPECT_EQ(tiny.size(), 65536U);
  EXPECT_TRUE(cleared.empty());
}

TEST(ViewBitmapTest, ViewsTellAndAdoptTheirColors) {
  // What is tested: A new view; one with the panel's UI color, then with
  // a tint; a view adopting the colors of the tinted one, of one with a
  // plain color, and of nullptr; left_top() after scroll_to().
  // Success criteria: Only the new view has default colors; the panel
  // color without a tint is the system's, with a tint not; the adopting
  // view gets the UI color with its tint, then the plain color, and keeps
  // it for nullptr; left_top() is the scroll position.
  // Why it matters: Haiku's code copies colors between views
  // (adopt_view_colors()) and asks whether a view still looks as the
  // system's (has_system_colors()).
  //
  // Given
  View fresh({0, 0, 10, 10}, "fresh", follow_left_top, ViewFlags());
  View panel({0, 0, 10, 10}, "panel", follow_left_top, ViewFlags());
  View plain({0, 0, 10, 10}, "plain", follow_left_top, ViewFlags());
  View adopting({0, 0, 10, 10}, "adopting", follow_left_top, ViewFlags());
  const gfx::Color red = {1, 0, 0, 1};

  // When
  panel.set_view_color(look::ColorRole::panel_background);
  const bool system_without_tint = panel.has_system_colors();
  panel.set_view_color(look::ColorRole::panel_background, look::darken1_tint);
  const bool system_with_tint = panel.has_system_colors();
  plain.set_view_color(red);
  adopting.adopt_view_colors(&panel);
  float tint = 0;
  const auto adopted_which = adopting.view_color_role(&tint);
  adopting.adopt_view_colors(&plain);
  adopting.adopt_view_colors(nullptr);
  fresh.scroll_to({5, 7});

  // Then
  EXPECT_TRUE(fresh.has_default_colors());
  EXPECT_FALSE(panel.has_default_colors());
  EXPECT_TRUE(system_without_tint);
  EXPECT_FALSE(system_with_tint);
  EXPECT_EQ(adopted_which, look::ColorRole::panel_background);
  EXPECT_EQ(tint, look::darken1_tint);
  EXPECT_EQ(adopting.view_color(), red);
  EXPECT_FALSE(adopting.has_system_colors());
  EXPECT_EQ(fresh.left_top(), (gfx::Point{5, 7}));
}

TEST(ViewBitmapTest, ABackgroundWithoutAUiColorHasNoTint) {
  // What is tested: view_color_role() with a tint output for a new view, for
  // a view whose tinted UI color was replaced by a fixed color, and for one
  // whose tinted UI color was replaced by a transparent background.
  // Success criteria: Each reports no UI color and writes look::no_tint over
  // the caller's value, not the tint of the UI color set before.
  // Why it matters: The output is documented as the tint of the UI color; a
  // caller that passes result and tint on (adopt_view_colors() does) must not
  // get the tint of a color the view no longer has.
  //
  // Given
  const View fresh({0, 0, 10, 10}, "fresh", follow_left_top, ViewFlags());
  View fixed({0, 0, 10, 10}, "fixed", follow_left_top, ViewFlags());
  View transparent({0, 0, 10, 10}, "transparent", follow_left_top, ViewFlags());
  const gfx::Color red = {1, 0, 0, 1};
  const float stale = 0.25F;
  float fresh_tint = stale;
  float fixed_tint = stale;
  float transparent_tint = stale;
  fixed.set_view_color(look::ColorRole::panel_background, look::darken1_tint);
  transparent.set_view_color(look::ColorRole::panel_background,
                             look::darken2_tint);

  // When
  fixed.set_view_color(red);
  transparent.set_view_color(std::nullopt);
  const auto fresh_role = fresh.view_color_role(&fresh_tint);
  const auto fixed_role = fixed.view_color_role(&fixed_tint);
  const auto transparent_role = transparent.view_color_role(&transparent_tint);

  // Then
  EXPECT_FALSE(fresh_role.has_value());
  EXPECT_EQ(fresh_tint, look::no_tint);
  EXPECT_FALSE(fixed_role.has_value());
  EXPECT_EQ(fixed_tint, look::no_tint);
  EXPECT_EQ(fixed.view_color(), red);
  EXPECT_FALSE(transparent_role.has_value());
  EXPECT_EQ(transparent_tint, look::no_tint);
}

}  // namespace
