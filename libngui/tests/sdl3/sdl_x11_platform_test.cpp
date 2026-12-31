// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The SDL platform with SDL's X11 driver, for what the offscreen driver
// does not have: popups and the system's cursors. Needs an X server (Xvfb
// in the CI); without one the tests are skipped.

#include "running_app.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl_platform.hpp>
#include <libngui/standard_cursor.hpp>

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <thread>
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

TEST(SdlX11PlatformTest, TheDisplaysScalingEnlargesTheWindows) {
  // What is tested: SDL's X11 driver with a scaling of the display of 1.5
  // (SDL_VIDEO_X11_SCALING_FACTOR, as a desktop's Xft.dpi of 144 gives it);
  // a window at (100, 80, 401, 281) with limits of 101 x 101 to 801 x 601, a
  // popup of it at (150, 100, 251, 141), the window resized to 333 x 222 and
  // moved to (40, 60); the screen.
  // Success criteria: SDL's window has 1.5 times the pixels, rounded, at 1.5
  // times the place, and so have the limits and the popup within its window;
  // scale() is 1.5, native() says the logical size, and frame() is what was
  // asked for, without a fraction. The screen is the X server's divided by
  // 1.5, with a scale of 1.5. Skipped without an X server.
  // Why it matters: Under X11 and Windows SDL counts device pixels, and the
  // user's scaling is only in the display's content scale: windows ignored
  // it and were tiny on screens of high resolution (ADR-165).
  //
  // Given
  if (std::getenv("DISPLAY") == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  const ScopedEnvironment scaling("SDL_VIDEO_X11_SCALING_FACTOR", "1.5");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
  extension::WindowSpec spec;
  spec.title = "scaled";
  spec.frame = {100, 80, 401, 281};
  spec.decorated = false;
  std::unique_ptr<extension::PlatformWindow> window =
      *app.platform()->create_platform_window(spec);
  window->set_size_limits({101, 101}, {801, 601});
  window->show();
  extension::WindowSpec menu_spec;
  menu_spec.frame = {150, 100, 251, 141};
  menu_spec.parent = window.get();
  menu_spec.popup = true;
  menu_spec.decorated = false;
  menu_spec.resizable = false;
  std::unique_ptr<extension::PlatformWindow> menu =
      *app.platform()->create_platform_window(menu_spec);
  struct Seen {
    SDL_Rect sdl{};
    std::array<int, 4> limits{};
    SDL_Rect sdl_menu{};
    gfx::Rect frame = {0, 0, 0, 0};
    gfx::Rect menu = {0, 0, 0, 0};
  };
  const auto look = [&] {
    return app.on_main([&] {
      Seen seen;
      SDL_Window* const sdl_menu = sdl_window_with(SDL_WINDOW_POPUP_MENU);
      SDL_Window* const sdl = SDL_GetWindowParent(sdl_menu);
      (void)SDL_SyncWindow(sdl);
      SDL_GetWindowPosition(sdl, &seen.sdl.x, &seen.sdl.y);
      SDL_GetWindowSize(sdl, &seen.sdl.w, &seen.sdl.h);
      SDL_GetWindowMinimumSize(sdl, seen.limits.data(), &seen.limits[1]);
      SDL_GetWindowMaximumSize(sdl, &seen.limits[2], &seen.limits[3]);
      SDL_GetWindowPosition(sdl_menu, &seen.sdl_menu.x, &seen.sdl_menu.y);
      SDL_GetWindowSize(sdl_menu, &seen.sdl_menu.w, &seen.sdl_menu.h);
      seen.frame = window->frame();
      seen.menu = menu->frame();
      return seen;
    });
  };

  // When
  const Seen made = look();
  const float scale = window->scale();
  const gfx::extension::NativeWindow native = window->native();
  window->resize_to({333, 222});
  window->move_to({40, 60});
  // the X server tells the new place a little later
  Seen moved = look();
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (moved.frame != gfx::Rect{40, 60, 373, 282} &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    moved = look();
  }
  const std::vector<extension::DisplayInfo> displays =
      app.platform()->displays();
  const SDL_Rect screen = app.on_main([] {
    SDL_Rect bounds{};
    (void)SDL_GetDisplayBounds(SDL_GetPrimaryDisplay(), &bounds);
    return bounds;
  });
  menu.reset();
  window.reset();

  // Then
  const auto numbers = [](const SDL_Rect& rect) {
    return std::array<int, 4>{rect.x, rect.y, rect.w, rect.h};
  };
  EXPECT_EQ(numbers(made.sdl), (std::array<int, 4>{150, 120, 452, 302}));
  EXPECT_EQ(made.limits, (std::array<int, 4>{152, 152, 1202, 902}));
  EXPECT_EQ(numbers(made.sdl_menu), (std::array<int, 4>{75, 30, 152, 62}));
  EXPECT_EQ(made.frame, (gfx::Rect{100, 80, 401, 281}));
  EXPECT_EQ(made.menu, (gfx::Rect{150, 100, 251, 141}));
  EXPECT_EQ(scale, 1.5F);
  EXPECT_EQ(native.scale, 1.5F);
  EXPECT_EQ(native.size, (gfx::Size{301, 201}));
  EXPECT_EQ(numbers(moved.sdl), (std::array<int, 4>{60, 90, 500, 333}));
  EXPECT_EQ(moved.frame, (gfx::Rect{40, 60, 373, 282}));
  ASSERT_FALSE(displays.empty());
  EXPECT_EQ(displays.front().scale, 1.5F);
  EXPECT_FLOAT_EQ(displays.front().frame.width(),
                  static_cast<float>(screen.w) / 1.5F);
}

TEST(SdlX11PlatformTest, TheUsersScaleAppliesToOpenWindows) {
  // What is tested: SDL's X11 driver; a window of 301 x 201 at (100, 80) with
  // a popup 50 right of and 20 below its corner, and a dialog the user cannot
  // resize; set_ui_scale(1.25), then 4, then 1.
  // Success criteria: At 1.25 SDL's windows have the pixels of their logical
  // size, 376 x 251 for the first, whose corner stays, and the popup is 63,
  // 25 from it; the window reports 301 x 201 at 80, 64 and a scale of 1.25,
  // the screen a quarter less. At 4 the window is no larger than the
  // screen, and the dialog keeps its logical size. At 1 the dialog has its
  // pixels again. Skipped without an X server.
  // Why it matters: The user enlarges the interface while menus and dialogs
  // are open; a window grown beyond the screen could not be used, and a
  // dialog cut to it would lose its buttons (ADR-165).
  //
  // Given
  if (std::getenv("DISPLAY") == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  const ScopedEnvironment scaling("SDL_VIDEO_X11_SCALING_FACTOR", "1");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
  extension::WindowSpec spec;
  spec.title = "window";
  spec.frame = {100, 80, 401, 281};
  spec.decorated = false;
  std::unique_ptr<extension::PlatformWindow> window =
      *app.platform()->create_platform_window(spec);
  window->show();
  extension::WindowSpec dialog_spec = spec;
  dialog_spec.title = "dialog";
  dialog_spec.resizable = false;
  std::unique_ptr<extension::PlatformWindow> dialog =
      *app.platform()->create_platform_window(dialog_spec);
  dialog->show();
  extension::WindowSpec menu_spec;
  menu_spec.frame = {150, 100, 251, 141};
  menu_spec.parent = window.get();
  menu_spec.popup = true;
  menu_spec.decorated = false;
  menu_spec.resizable = false;
  std::unique_ptr<extension::PlatformWindow> menu =
      *app.platform()->create_platform_window(menu_spec);
  struct Seen {
    std::array<int, 4> sdl{};
    std::array<int, 4> menu{};
    gfx::Rect frame = {0, 0, 0, 0};
    gfx::Rect dialog = {0, 0, 0, 0};
    float scale = 0;
    gfx::Rect screen = {0, 0, 0, 0};
  };
  const auto at_scale = [&](float scale) {
    app.platform()->set_ui_scale(scale);
    return app.on_main([&] {
      Seen seen;
      SDL_Window* const sdl_menu = sdl_window_with(SDL_WINDOW_POPUP_MENU);
      SDL_Window* const sdl = SDL_GetWindowParent(sdl_menu);
      SDL_GetWindowPosition(sdl, seen.sdl.data(), &seen.sdl[1]);
      SDL_GetWindowSize(sdl, &seen.sdl[2], &seen.sdl[3]);
      SDL_GetWindowPosition(sdl_menu, seen.menu.data(), &seen.menu[1]);
      SDL_GetWindowSize(sdl_menu, &seen.menu[2], &seen.menu[3]);
      seen.frame = window->frame();
      seen.dialog = dialog->frame();
      seen.scale = window->scale();
      seen.screen = app.platform()->displays().front().frame;
      return seen;
    });
  };

  // When
  const Seen normal = at_scale(1);
  const Seen larger = at_scale(1.25F);
  const Seen largest = at_scale(4);
  const Seen again = at_scale(1);
  menu.reset();
  dialog.reset();
  window.reset();

  // Then
  EXPECT_EQ(larger.sdl, (std::array<int, 4>{100, 80, 376, 251}));
  EXPECT_EQ(larger.menu, (std::array<int, 4>{63, 25, 126, 51}));
  EXPECT_EQ(larger.frame, (gfx::Rect{80, 64, 381, 265}));
  EXPECT_EQ(larger.scale, 1.25F);
  EXPECT_FLOAT_EQ(larger.screen.width(), normal.screen.width() / 1.25F);
  EXPECT_LE(largest.sdl[2], std::lround(normal.screen.width()));
  EXPECT_LE(largest.sdl[3], std::lround(normal.screen.height()));
  EXPECT_EQ(largest.dialog.width(), 301);
  EXPECT_EQ(largest.dialog.height(), 201);
  EXPECT_EQ(again.scale, 1);
  EXPECT_EQ(again.dialog.width(), 301);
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
    const auto image = std::make_shared<extension::CursorImage>();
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
