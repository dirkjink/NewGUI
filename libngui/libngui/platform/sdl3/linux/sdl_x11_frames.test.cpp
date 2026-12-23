/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The frames NewGUI draws on SDL (WindowFrames::look): SDL's hit test from
// the frame's layout, and on X11 transparent windows only with a
// compositing manager (the test plays one by owning _NET_WM_CM_S<screen>).
// Needs an X server (Xvfb in the CI) for the window test; without one it is
// skipped.

#include "sdl3/running_app.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/looper.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/linux/private/x11_drag_drop.hpp>
#include <libngui/platform/sdl3/private/frame_hit.hpp>
#include <libngui/window.hpp>

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <iterator>
#include <memory>
#include <span>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

// after NewGUI's headers: Xlib defines Bool, Status, None and others as
// macros
#include <X11/X.h>
#include <X11/Xlib.h>
#include <X11/extensions/shape.h>
#include <X11/extensions/shapeconst.h>

// after NewGUI's other headers, as it includes Xlib's
#include "sdl3/x11_peer.hpp"
#include <libngui/platform/sdl3/linux/private/x11_drag_drop_state.hpp>

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using ngui::test::x11_drag_drop::open_display;
using namespace std::chrono_literals;

TEST(SdlX11FramesTest, TheFrameTellsSdlWhatAPressDoes) {
  // What is tested: SDL's hit test (platform::details::hit_of()) for a frame
  // layout with a button at {5, 5, 18, 18}, the resize corner at {180, 120,
  // 205, 145} and a tab at {0, 0, 110, 24} and borders that move; points on the
  // button, the corner, the tab, a border and the content.
  // Success criteria: The button and the content are SDL_HITTEST_NORMAL
  // (the window gets the press), the corner SDL_HITTEST_RESIZE_BOTTOMRIGHT,
  // the tab and the border SDL_HITTEST_DRAGGABLE; the first area that
  // contains a point counts (the button lies on the tab).
  // Why it matters: Under Wayland only the window system moves and resizes
  // windows; it does so by this answer, and the buttons must stay the
  // window's.
  //
  // Given
  extension::WindowFrameLayout layout;
  layout.content_offset = {5, 24};
  layout.content_size = {200, 100};
  layout.areas = {
      {.rect = {5, 5, 18, 18}, .hit = extension::WindowFrameHit::normal},
      {.rect = {180, 120, 210, 129},
       .hit = extension::WindowFrameHit::resize_bottom_right},
      {.rect = {0, 0, 110, 24}, .hit = extension::WindowFrameHit::move},
      {.rect = {0, 19, 210, 24}, .hit = extension::WindowFrameHit::move},
      {.rect = {0, 124, 210, 129}, .hit = extension::WindowFrameHit::move}};

  // When / Then
  EXPECT_EQ(platform::details::hit_of(layout, {10, 10}), SDL_HITTEST_NORMAL);
  EXPECT_EQ(platform::details::hit_of(layout, {200, 126}),
            SDL_HITTEST_RESIZE_BOTTOMRIGHT);
  EXPECT_EQ(platform::details::hit_of(layout, {60, 10}), SDL_HITTEST_DRAGGABLE);
  EXPECT_EQ(platform::details::hit_of(layout, {150, 21}),
            SDL_HITTEST_DRAGGABLE);
  EXPECT_EQ(platform::details::hit_of(layout, {100, 70}), SDL_HITTEST_NORMAL);
}

TEST(SdlX11FramesTest, EveryEdgeAndCornerResizesItsWay) {
  // What is tested: platform::details::hit_of() for a frame layout with an
  // area of each resize kind: the left, right, top and bottom edges and
  // the four corners, each a 10 x 10 square on its own.
  // Success criteria: A point in each area gives SDL's matching
  // SDL_HITTEST_RESIZE_* value; a point outside all areas
  // SDL_HITTEST_NORMAL.
  // Why it matters: The window system resizes a window from the edge or
  // corner the user grabbed; a wrong answer resizes the wrong side.
  //
  // Given
  using Hit = extension::WindowFrameHit;
  const std::vector<std::pair<Hit, SDL_HitTestResult>> kinds = {
      {Hit::resize_left, SDL_HITTEST_RESIZE_LEFT},
      {Hit::resize_right, SDL_HITTEST_RESIZE_RIGHT},
      {Hit::resize_top, SDL_HITTEST_RESIZE_TOP},
      {Hit::resize_bottom, SDL_HITTEST_RESIZE_BOTTOM},
      {Hit::resize_top_left, SDL_HITTEST_RESIZE_TOPLEFT},
      {Hit::resize_top_right, SDL_HITTEST_RESIZE_TOPRIGHT},
      {Hit::resize_bottom_left, SDL_HITTEST_RESIZE_BOTTOMLEFT},
      {Hit::resize_bottom_right, SDL_HITTEST_RESIZE_BOTTOMRIGHT}};
  extension::WindowFrameLayout layout;
  float x = 0.0F;
  for (const auto& kind : kinds) {
    layout.areas.push_back(
        {.rect = {x, 0.0F, x + 10.0F, 10.0F}, .hit = kind.first});
    x += 20.0F;
  }

  // When
  std::vector<SDL_HitTestResult> hits;
  x = 5.0F;
  for (std::size_t i = 0; i < kinds.size(); i++) {
    hits.push_back(platform::details::hit_of(layout, {x, 5.0F}));
    x += 20.0F;
  }
  const SDL_HitTestResult outside = platform::details::hit_of(layout, {15, 5});

  // Then
  for (std::size_t i = 0; i < kinds.size(); i++) {
    EXPECT_EQ(hits[i], kinds[i].second) << "area " << i;
  }
  EXPECT_EQ(outside, SDL_HITTEST_NORMAL);
}

// The SDL window of the title \a title, nullptr if there is none.
SDL_Window* window_titled(const char* title) {
  int count = 0;
  SDL_Window** windows = SDL_GetWindows(&count);
  SDL_Window* found = nullptr;
  if (windows != nullptr) {
    for (SDL_Window* window :
         std::span(windows, static_cast<std::size_t>(count))) {
      const char* name = SDL_GetWindowTitle(window);
      if (name != nullptr && std::strcmp(name, title) == 0) {
        found = window;
      }
    }
  }
  SDL_free(static_cast<void*>(windows));
  return found;
}

TEST(SdlX11FramesTest, XwaylandCountsAsComposited) {
  // What is tested: is_composited() with functions in place of Xlib's: a
  //   server with the extension XWAYLAND and no owner of _NET_WM_CM_S0, one
  //   with neither, and one without the extension but with an owner.
  // Success criteria: true, false, true.
  // Why it matters: GNOME's compositor does not take the selection on
  //   Xwayland, so that NGUI_WINDOW_FRAMES=look had no effect there
  //   (2026-12-23).
  //
  // Given
  platform::details::Xlib nothing;
  nothing.query_extension = [](Display*, const char*, int*, int*,
                               int*) -> Bool { return False; };
  nothing.screen_of = [](Display*) { return 0; };
  nothing.intern_atom = [](Display*, const char*, Bool) -> Atom { return 1; };
  nothing.get_selection_owner = [](Display*, Atom) -> ::Window { return None; };
  platform::details::Xlib xwayland = nothing;
  xwayland.query_extension = [](Display*, const char* name, int*, int*,
                                int*) -> Bool {
    return std::strcmp(name, "XWAYLAND") == 0 ? True : False;
  };
  platform::details::Xlib managed = nothing;
  managed.get_selection_owner = [](Display*, Atom) -> ::Window { return 7; };

  // When / Then
  EXPECT_TRUE(platform::details::is_composited(xwayland, nullptr));
  EXPECT_FALSE(platform::details::is_composited(nothing, nullptr));
  EXPECT_TRUE(platform::details::is_composited(managed, nullptr));
}

TEST(SdlX11FramesTest, OnlyACompositorMakesTheFrameTheLooks) {
  // What is tested: SDL's X11 driver on an X server without a compositing
  // manager, then while the test owns _NET_WM_CM_S<screen> as one does; an
  // application asking for the frames of the look makes a titled window
  // "Framed" each time.
  // Success criteria: Without a compositor x11_has_compositor() is false and
  // the window keeps the system's frame (not borderless, not
  // transparent); with one it is true and the window is borderless and
  // transparent, its content inside the look's frame. Skipped without an X
  // server and on one that has a compositor already.
  // Why it matters: Without a compositor a transparent window shows black
  // beside the tab; there the window system's frame is the better one
  // (as decided for this block).
  //
  // Given
  Display* display = open_display();
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  if (platform::details::x11_has_compositor()) {
    XCloseDisplay(display);
    GTEST_SKIP() << "a compositor runs";
  }
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  Application::set_window_frames(WindowFrames::look);
  const auto flags_of = [](RunningApp& app) -> SDL_WindowFlags {
    auto owned = std::make_unique<ngui::Window>(gfx::Rect{100, 100, 300, 200},
                                                "Framed", WindowLook::titled);
    owned->show();
    const Messenger window = *Looper::run(std::move(owned));
    SDL_WindowFlags flags = 0;
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (flags == 0 && std::chrono::steady_clock::now() < deadline) {
      flags = app.on_main([] {
        SDL_Window* sdl = window_titled("Framed");
        return sdl != nullptr ? SDL_GetWindowFlags(sdl)
                              : static_cast<SDL_WindowFlags>(0);
      });
      if (flags == 0) {
        std::this_thread::sleep_for(20ms);
      }
    }
    (void)window.send_message(msg_quit_requested);
    EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());
    return flags;
  };

  // When
  const bool before = platform::details::x11_has_compositor();
  SDL_WindowFlags plain = 0;
  {
    RunningApp app;
    if (app.platform() == nullptr) {
      Application::set_window_frames(WindowFrames::system);
      XCloseDisplay(display);
      GTEST_SKIP() << "no X11 video";
    }
    plain = flags_of(app);
  }
  const std::string name =
      "_NET_WM_CM_S" + std::to_string(DefaultScreen(display));
  const ::Window owner = XCreateSimpleWindow(
      display, DefaultRootWindow(display), 0, 0, 1, 1, 0, 0, 0);
  (void)XSetSelectionOwner(display, XInternAtom(display, name.c_str(), False),
                           owner, CurrentTime);
  (void)XSync(display, False);
  const bool after = platform::details::x11_has_compositor();
  SDL_WindowFlags framed = 0;
  {
    RunningApp app;
    framed = flags_of(app);
  }
  Application::set_window_frames(WindowFrames::system);
  XDestroyWindow(display, owner);
  XCloseDisplay(display);

  // Then
  EXPECT_FALSE(before);
  ASSERT_NE(plain, 0U);
  EXPECT_EQ(plain & (SDL_WINDOW_BORDERLESS | SDL_WINDOW_TRANSPARENT), 0U);
  EXPECT_TRUE(after);
  ASSERT_NE(framed, 0U);
  EXPECT_EQ(framed & (SDL_WINDOW_BORDERLESS | SDL_WINDOW_TRANSPARENT),
            SDL_WINDOW_BORDERLESS | SDL_WINDOW_TRANSPARENT);
}

TEST(SdlX11FramesTest, TheFrameShapesOnlyWhereTheWindowTakesTheMouse) {
  // What is tested: SDL's X11 driver with a compositing manager (the test
  // plays one by owning _NET_WM_CM_S<screen> if no one does); an
  // application asking for the frames of the look makes a titled window
  // "Shaped" in the look "be", whose frame leaves the window transparent
  // beside the tab.
  // Success criteria: The SDL window has no shape of SDL's
  // (SDL_PROP_WINDOW_SHAPE_POINTER), and the X window's input shape is
  // the frame's: more than one rectangle, none of them at the window's
  // right top corner beside the tab. Skipped without an X server.
  // Why it matters: SDL's renderer also masks what a window shows with
  // SDL's shape, which erased a frame's shadow a few pixels outside the
  // frame (the macOS look under Wayland, 2026-12-06); the input shape
  // goes to the X server directly, and clicks beside the tab still reach
  // what lies below.
  //
  // Given
  Display* display = open_display();
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  const std::string name =
      "_NET_WM_CM_S" + std::to_string(DefaultScreen(display));
  const Atom selection = XInternAtom(display, name.c_str(), False);
  ::Window owner = 0;
  if (XGetSelectionOwner(display, selection) == None) {
    owner = XCreateSimpleWindow(display, DefaultRootWindow(display), 0, 0, 1, 1,
                                0, 0, 0);
    (void)XSetSelectionOwner(display, selection, owner, CurrentTime);
    (void)XSync(display, False);
  }
  Application::set_window_frames(WindowFrames::look);
  bool sdl_shape = true;
  std::vector<XRectangle> input;
  int width = 0;
  {
    RunningApp app;
    if (app.platform() == nullptr) {
      Application::set_window_frames(WindowFrames::system);
      if (owner != 0) {
        XDestroyWindow(display, owner);
      }
      XCloseDisplay(display);
      GTEST_SKIP() << "no X11 video";
    }
    auto owned = std::make_unique<ngui::Window>(gfx::Rect{100, 100, 300, 200},
                                                "Shaped", WindowLook::titled);
    owned->show();
    const Messenger window = *Looper::run(std::move(owned));

    // When
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (input.size() < 2 && std::chrono::steady_clock::now() < deadline) {
      const auto [x_window, shaped, pixels] = app.on_main([] {
        SDL_Window* sdl = window_titled("Shaped");
        if (sdl == nullptr) {
          return std::tuple<::Window, bool, int>{0, true, 0};
        }
        const SDL_PropertiesID properties = SDL_GetWindowProperties(sdl);
        int w = 0;
        (void)SDL_GetWindowSizeInPixels(sdl, &w, nullptr);
        return std::tuple<::Window, bool, int>{
            static_cast<::Window>(SDL_GetNumberProperty(
                properties, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0)),
            SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_SHAPE_POINTER,
                                   nullptr) != nullptr,
            w};
      });
      sdl_shape = shaped;
      width = pixels;
      input.clear();
      if (x_window != 0) {
        int count = 0;
        int ordering = 0;
        XRectangle* rectangles = XShapeGetRectangles(
            display, x_window, ShapeInput, &count, &ordering);
        if (rectangles != nullptr) {
          std::ranges::copy(
              std::span(rectangles, static_cast<std::size_t>(count)),
              std::back_inserter(input));
        }
        if (rectangles != nullptr) {
          XFree(rectangles);
        }
      }
      if (input.size() < 2) {
        std::this_thread::sleep_for(20ms);
      }
    }
    (void)window.send_message(msg_quit_requested);
    EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());
  }
  Application::set_window_frames(WindowFrames::system);
  if (owner != 0) {
    XDestroyWindow(display, owner);
  }
  XCloseDisplay(display);

  // Then
  EXPECT_FALSE(sdl_shape);
  EXPECT_GE(input.size(), 2U);
  const int x = width - 2;
  constexpr int y = 2;
  const bool right_top =
      std::ranges::any_of(input, [x](const XRectangle& rect) {
        return x >= rect.x && x < rect.x + rect.width && y >= rect.y &&
               y < rect.y + rect.height;
      });
  EXPECT_FALSE(right_top);
}

}  // namespace
