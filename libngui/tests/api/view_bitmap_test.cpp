/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// A view's background (Haiku's SetViewBitmap(), AdoptViewColors(),
// HasDefaultColors(), HasSystemColors()) and LeftTop().

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/looper.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include "support/pixel_backend.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// The destinations of the images in the window's last frame, as the dump
// writes them ("[x0 y0 x1 y1]").
std::vector<std::string> ImageDestinations(const BWindow& window) {
  std::vector<std::string> destinations;
  if (window.DisplayList() == nullptr) {
    return destinations;
  }
  const std::string text = gfx::dump_text(*window.DisplayList());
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
  // bitmap at its own place (the short SetViewBitmap()); a tile of one
  // pixel over 300 × 300; ClearViewBitmap().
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
  TestEnvironment environment;
  Application app("application/x-vnd.ngui-view-bitmap-test");
  Driver driver(app);
  auto owned = std::make_unique<BWindow>(gfx::Rect{100, 100, 400, 400},
                                         "Bitmap", BWindowLook::Titled);
  (void)owned->UseBackend(std::make_unique<PixelBackend>());
  owned->AddChild(std::make_unique<BView>(gfx::Rect{0, 0, 100, 60}, "back",
                                          kFollowLeftTop, BViewFlags()));
  owned->Show();
  const Messenger window = *Looper::run(std::move(owned));
  (void)driver.wait_for_idle();
  const gfx::Bitmap bitmap({0, 0, 10, 10}, gfx::ColorSpace::rgba32);
  const gfx::Rect source = {0, 0, 10, 10};
  const gfx::Rect destination = {20, 20, 30, 30};
  const auto images = [&driver](const auto& change) {
    (void)driver.window("Bitmap").find("back").run(
        [&change](BView& view) { change(view); });
    (void)driver.wait_for_idle();
    std::vector<std::string> found;
    (void)driver.window("Bitmap").find("back").run([&found](BView& view) {
      view.Window()->UpdateIfNeeded();
      found = ImageDestinations(*view.Window());
    });
    return found;
  };

  // When
  const auto once = images([&](BView& view) {
    view.SetViewBitmap(bitmap, source, destination, kFollowLeftTop,
                       BViewBitmapTiling::None);
  });
  const auto both = images(
      [&](BView& view) { view.SetViewBitmap(bitmap, source, destination); });
  const auto row = images([&](BView& view) {
    view.SetViewBitmap(bitmap, source, destination, kFollowLeftTop,
                       BViewBitmapTiling::Horizontal);
  });
  const auto column = images([&](BView& view) {
    view.SetViewBitmap(bitmap, source, destination, kFollowLeftTop,
                       BViewBitmapTiling::Vertical);
  });
  const auto followed = images([&](BView& view) {
    view.SetViewBitmap(bitmap, source, destination,
                       {BHorizontalFollow::Right, BVerticalFollow::Bottom},
                       BViewBitmapTiling::None);
    view.ResizeBy(50, 40);
  });
  const auto own = images([&](BView& view) {
    view.ResizeTo(100, 60);
    view.SetViewBitmap(bitmap, kFollowLeftTop, BViewBitmapTiling::None);
  });
  const auto tiny = images([&](BView& view) {
    view.ResizeTo(300, 300);
    view.SetViewBitmap(bitmap, source, {0, 0, 1, 1});
  });
  const auto cleared = images([](BView& view) { view.ClearViewBitmap(); });
  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);

  // Then
  EXPECT_EQ(once, std::vector<std::string>{"[20 20 30 30]"});
  ASSERT_EQ(both.size(), 60u);
  EXPECT_EQ(both.front(), "[0 0 10 10]");
  EXPECT_EQ(both.back(), "[90 50 100 60]");
  ASSERT_EQ(row.size(), 10u);
  EXPECT_EQ(row.front(), "[0 20 10 30]");
  ASSERT_EQ(column.size(), 6u);
  EXPECT_EQ(column.front(), "[20 0 30 10]");
  EXPECT_EQ(followed, std::vector<std::string>{"[70 60 80 70]"});
  EXPECT_EQ(own, std::vector<std::string>{"[0 0 10 10]"});
  EXPECT_EQ(tiny.size(), 65536u);
  EXPECT_TRUE(cleared.empty());
}

TEST(ViewBitmapTest, ViewsTellAndAdoptTheirColors) {
  // What is tested: A new view; one with the panel's UI color, then with
  // a tint; a view adopting the colors of the tinted one, of one with a
  // plain color, and of nullptr; LeftTop() after ScrollTo().
  // Success criteria: Only the new view has default colors; the panel
  // color without a tint is the system's, with a tint not; the adopting
  // view gets the UI color with its tint, then the plain color, and keeps
  // it for nullptr; LeftTop() is the scroll position.
  // Why it matters: Haiku's code copies colors between views
  // (AdoptViewColors()) and asks whether a view still looks as the
  // system's (HasSystemColors()).
  //
  // Given
  BView fresh({0, 0, 10, 10}, "fresh", kFollowLeftTop, BViewFlags());
  BView panel({0, 0, 10, 10}, "panel", kFollowLeftTop, BViewFlags());
  BView plain({0, 0, 10, 10}, "plain", kFollowLeftTop, BViewFlags());
  BView adopting({0, 0, 10, 10}, "adopting", kFollowLeftTop, BViewFlags());
  const gfx::Color red = {1, 0, 0, 1};

  // When
  panel.SetViewUIColor(look::ColorRole::panel_background);
  const bool systemWithoutTint = panel.HasSystemColors();
  panel.SetViewUIColor(look::ColorRole::panel_background, look::darken1_tint);
  const bool systemWithTint = panel.HasSystemColors();
  plain.SetViewColor(red);
  adopting.AdoptViewColors(&panel);
  float tint = 0;
  const auto adoptedWhich = adopting.ViewUIColor(&tint);
  adopting.AdoptViewColors(&plain);
  adopting.AdoptViewColors(nullptr);
  fresh.ScrollTo({5, 7});

  // Then
  EXPECT_TRUE(fresh.HasDefaultColors());
  EXPECT_FALSE(panel.HasDefaultColors());
  EXPECT_TRUE(systemWithoutTint);
  EXPECT_FALSE(systemWithTint);
  EXPECT_EQ(adoptedWhich, look::ColorRole::panel_background);
  EXPECT_EQ(tint, look::darken1_tint);
  EXPECT_EQ(adopting.ViewColor(), red);
  EXPECT_FALSE(adopting.HasSystemColors());
  EXPECT_EQ(fresh.LeftTop(), (gfx::Point{5, 7}));
}

}  // namespace
