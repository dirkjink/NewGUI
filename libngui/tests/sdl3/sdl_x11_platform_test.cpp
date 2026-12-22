/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The SDL platform with SDL's X11 driver, for what the offscreen driver
// does not have: popups and the system's cursors. Needs an X server (Xvfb
// in the CI); without one the tests are skipped.

#include "running_app.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl_platform.hpp>
#include <libngui/standard_cursor.hpp>

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;

// SDL's first window with \a flag, on the main thread; nullptr if none.
SDL_Window* sdl_window_with(SDL_WindowFlags flag) {
  int count = 0;
  SDL_Window** list = SDL_GetWindows(&count);
  SDL_Window* found = nullptr;
  if (list != nullptr) {
    for (SDL_Window* window :
         std::span<SDL_Window* const>(list, static_cast<std::size_t>(count))) {
      if (found == nullptr && (SDL_GetWindowFlags(window) & flag) != 0) {
        found = window;
      }
    }
  }
  SDL_free(static_cast<void*>(list));
  return found;
}

TEST(SdlX11PlatformTest, PopupsAndTooltipsArePlacedInTheirWindow) {
  // What is tested: SDL's X11 driver; a shown window, a popup menu of it
  // at (150, 160, 250, 200) on the desktop and a transparent tooltip at
  // (120, 110, 170, 130); the popup moved to (120, 130); the popup given
  // an accessibility tree; the window's outer_frame().
  // Success criteria: SDL makes a popup menu and a transparent tooltip
  // whose parent is the window; each is where it was asked, relative to
  // the window's content area, and reports its frame on the desktop; the
  // moved popup is at (120, 130, 220, 170); the popup has no screen
  // reader of its own (is_accessibility_active() false); the outer frame,
  // where X11 reports one, contains the content area. Skipped without an
  // X server.
  // Why it matters: Menus and tooltips are popups of their window,
  // placed relative to it as Wayland and SDL want; their accessibility
  // is the window's.
  //
  // Given
  if (std::getenv("DISPLAY") == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
  extension::WindowSpec spec;
  spec.title = "owner";
  spec.frame = {100, 100, 300, 250};
  std::unique_ptr<extension::PlatformWindow> window =
      *app.platform()->create_platform_window(spec);
  window->show();
  extension::WindowSpec menu_spec;
  menu_spec.frame = {150, 160, 250, 200};
  menu_spec.parent = window.get();
  menu_spec.popup = true;
  menu_spec.decorated = false;
  menu_spec.resizable = false;
  extension::WindowSpec tip_spec = menu_spec;
  tip_spec.frame = {120, 110, 170, 130};
  tip_spec.tooltip = true;
  tip_spec.transparent = true;

  // When
  auto made_menu = app.platform()->create_platform_window(menu_spec);
  auto made_tip = app.platform()->create_platform_window(tip_spec);
  ASSERT_TRUE(made_menu.has_value()) << made_menu.error().message;
  ASSERT_TRUE(made_tip.has_value()) << made_tip.error().message;
  std::unique_ptr<extension::PlatformWindow> menu = std::move(*made_menu);
  std::unique_ptr<extension::PlatformWindow> tip = std::move(*made_tip);
  // where SDL has the popups relative to the window, against the frames
  // reported, read at once on the main thread
  struct Placement {
    std::array<int, 2> menu_at{};
    std::array<int, 2> tip_at{};
    bool menu_parented = false;
    bool tip_transparent = false;
    gfx::Rect owner = {0, 0, 0, 0};
    gfx::Rect menu = {0, 0, 0, 0};
    gfx::Rect tip = {0, 0, 0, 0};
  };
  const auto placement = [&] {
    return app.on_main([&] {
      Placement seen;
      SDL_Window* sdl_menu = sdl_window_with(SDL_WINDOW_POPUP_MENU);
      SDL_Window* sdl_tip = sdl_window_with(SDL_WINDOW_TOOLTIP);
      if (sdl_menu != nullptr) {
        SDL_GetWindowPosition(sdl_menu, seen.menu_at.data(), &seen.menu_at[1]);
        seen.menu_parented = SDL_GetWindowParent(sdl_menu) != nullptr;
      }
      if (sdl_tip != nullptr) {
        SDL_GetWindowPosition(sdl_tip, seen.tip_at.data(), &seen.tip_at[1]);
        seen.tip_transparent =
            (SDL_GetWindowFlags(sdl_tip) & SDL_WINDOW_TRANSPARENT) != 0;
      }
      seen.owner = window->frame();
      seen.menu = menu->frame();
      seen.tip = tip->frame();
      return seen;
    });
  };
  const Placement before = placement();
  menu->move_to({120, 130});
  const Placement after = placement();
  accessibility::AccessibleTree tree;
  tree.nodes.resize(1);
  tree.nodes[0].id = 1;
  tree.nodes[0].info.role = accessibility::AccessibleRole::menu;
  menu->update_accessibility(tree);
  const bool menu_listened = menu->is_accessibility_active();
  const std::optional<gfx::Rect> outer = window->outer_frame();
  tip.reset();
  menu.reset();
  window.reset();

  // Then
  EXPECT_TRUE(before.menu_parented);
  EXPECT_TRUE(before.tip_transparent);
  EXPECT_EQ(before.menu, (gfx::Rect{150, 160, 250, 200}));
  EXPECT_EQ(before.tip, (gfx::Rect{120, 110, 170, 130}));
  EXPECT_EQ(before.menu_at,
            (std::array<int, 2>{
                static_cast<int>(std::lround(150 - before.owner.x0)),
                static_cast<int>(std::lround(160 - before.owner.y0))}));
  EXPECT_EQ(before.tip_at,
            (std::array<int, 2>{
                static_cast<int>(std::lround(120 - before.owner.x0)),
                static_cast<int>(std::lround(110 - before.owner.y0))}));
  EXPECT_EQ(after.menu, (gfx::Rect{120, 130, 220, 170}));
  EXPECT_EQ(after.menu_at,
            (std::array<int, 2>{
                static_cast<int>(std::lround(120 - after.owner.x0)),
                static_cast<int>(std::lround(130 - after.owner.y0))}));
  EXPECT_FALSE(menu_listened);
  if (outer.has_value()) {
    EXPECT_LE(outer->x0, after.owner.x0);
    EXPECT_LE(outer->y0, after.owner.y0);
    EXPECT_GE(outer->x1, after.owner.x1);
    EXPECT_GE(outer->y1, after.owner.y1);
  }
}

TEST(SdlX11PlatformTest, EveryStandardCursorIsOneOfX11s) {
  // What is tested: SDL's X11 driver; set_cursor() with each StandardCursor
  // value from 0 to 27 (no_cursor, 12, a clear image), then with the
  // I-beam (2) again; then with a 2 × 2 image, with an image of no width,
  // with one whose pixels do not fill it, and with another 2 × 2 image.
  // Success criteria: Each value makes SDL show a cursor of its own (28
  // different cursors), the I-beam again the same as the first time; the
  // first image shows a new cursor, the broken ones leave it, the second
  // image replaces it. Skipped without an X server.
  // Why it matters: Views set Haiku's cursors by number; each must reach
  // the window system, as near as it has one, and a broken image must not
  // take the cursor away.
  //
  // Given
  if (std::getenv("DISPLAY") == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
  extension::WindowSpec spec;
  spec.title = "cursors";
  spec.frame = {10, 20, 110, 120};
  std::unique_ptr<extension::PlatformWindow> window =
      *app.platform()->create_platform_window(spec);
  window->show();
  const auto current = [&app] {
    return app.on_main([] { return static_cast<void*>(SDL_GetCursor()); });
  };
  const auto image_of = [](std::int32_t width, std::size_t bytes,
                           std::uint8_t value) {
    auto image = std::make_shared<extension::CursorImage>();
    image->width = width;
    image->height = 2;
    image->hotspot = {1, 1};
    image->rgba.assign(bytes, value);
    return image;
  };

  // When
  std::vector<void*> shown;
  for (std::uint8_t id = 0; id < 28; id++) {
    // 0 has no enumerator, on purpose
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
    const auto cursor = static_cast<StandardCursor>(id);
    app.platform()->set_cursor({.system = cursor, .image = nullptr});
    shown.push_back(current());
  }
  app.platform()->set_cursor(
      {.system = StandardCursor::i_beam, .image = nullptr});
  void* const i_beam_again = current();
  app.platform()->set_cursor({.system = StandardCursor::system_default,
                              .image = image_of(2, 16, 0xff)});
  void* const first_image = current();
  app.platform()->set_cursor({.system = StandardCursor::system_default,
                              .image = image_of(0, 0, 0xff)});
  void* const after_empty = current();
  app.platform()->set_cursor({.system = StandardCursor::system_default,
                              .image = image_of(2, 12, 0xff)});
  void* const after_short = current();
  app.platform()->set_cursor({.system = StandardCursor::system_default,
                              .image = image_of(2, 16, 0x80)});
  void* const second_image = current();
  window.reset();

  // Then
  const std::set<void*> different(shown.begin(), shown.end());
  EXPECT_EQ(different.count(nullptr), 0U);
  EXPECT_EQ(different.size(), 28U);
  EXPECT_EQ(i_beam_again, shown.at(2));
  EXPECT_EQ(different.count(first_image), 0U);
  EXPECT_EQ(after_empty, first_image);
  EXPECT_EQ(after_short, first_image);
  EXPECT_NE(second_image, first_image);
  EXPECT_NE(second_image, nullptr);
}

TEST(SdlX11PlatformTest, AnImagesHotSpotIsKeptWithinIt) {
  // What is tested: SDL's X11 driver; set_cursor() with 2 × 2 images whose hot
  // spot is right of and below the image, left of and above it, NaN and
  // infinite.
  // Success criteria: Each shows a cursor of its own, another than the one
  // before. Skipped without an X server.
  // Why it matters: The image may be a program's own. SDL makes no cursor for
  // a hot spot outside the image, so the old one stayed, and a number
  // that no int holds was converted to one (undefined).
  //
  // Given
  if (std::getenv("DISPLAY") == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
  extension::WindowSpec spec;
  spec.title = "hot spots";
  spec.frame = {10, 20, 110, 120};
  std::unique_ptr<extension::PlatformWindow> window =
      *app.platform()->create_platform_window(spec);
  window->show();
  constexpr float nan = std::numeric_limits<float>::quiet_NaN();
  constexpr float infinite = std::numeric_limits<float>::infinity();

  // When
  std::vector<void*> shown = {
      app.on_main([] { return static_cast<void*>(SDL_GetCursor()); })};
  for (const gfx::Point hotspot :
       {gfx::Point{2, 9}, gfx::Point{-1, -1e30F}, gfx::Point{nan, infinite}}) {
    auto image = std::make_shared<extension::CursorImage>();
    image->width = 2;
    image->height = 2;
    image->hotspot = hotspot;
    image->rgba.assign(16, 0xff);
    app.platform()->set_cursor(
        {.system = StandardCursor::system_default, .image = image});
    shown.push_back(
        app.on_main([] { return static_cast<void*>(SDL_GetCursor()); }));
  }
  window.reset();

  // Then
  for (std::size_t i = 1; i < shown.size(); i++) {
    EXPECT_NE(shown[i], nullptr) << i;
    EXPECT_NE(shown[i], shown[i - 1]) << i;
  }
}

}  // namespace
