/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The SDL platform's windows on X11 as the window manager sees them
// (WM_NORMAL_HINTS). Needs an X server (Xvfb in the CI); without one the
// test is skipped.

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/looper.hpp>
#include <libngui/window.hpp>

#include "running_app.hpp"
#include "stack_window.hpp"
#include "support/scoped_environment.hpp"

// after NewGUI's headers: Xlib defines Bool, Status, None and others as
// macros
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

TEST(SdlX11WindowTest, OneLimitedSideLeavesTheOtherFree) {
  // What is tested: SDL's X11 driver; a window "Limited" whose width is
  // limited to 200 to 300 and whose height only from below (at least 100,
  // no maximum), as a layout of fixed width gives it; its WM_NORMAL_HINTS
  // as the window manager reads them.
  // Success criteria: The hints have a minimum of 200 × 100 and a maximum
  // of 300 × 32767: the height without limit is X11's largest side, not 0.
  // Skipped without an X server.
  // Why it matters: SDL writes 0 for the side without limit when the
  // other has one; window managers take it as 0, and GNOME's Mutter kept
  // such windows at their minimum height: neither the mouse nor zoom()
  // could make them taller.
  //
  // Given
  Display* display = XOpenDisplay(nullptr);
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.Platform() == nullptr) {
    XCloseDisplay(display);
    GTEST_SKIP() << "no X11 video";
  }
  auto owned = std::make_unique<ngui::Window>(gfx::Rect{100, 100, 350, 250},
                                              "Limited", WindowLook::titled);
  owned->set_size_limits(200, 300, 100, layout::size_unlimited);
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));

  // When
  ::Window handle = 0;
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (handle == 0 && std::chrono::steady_clock::now() < deadline) {
    handle = app.OnMain([] {
      ::Window found = 0;
      int count = 0;
      SDL_Window** windows = SDL_GetWindows(&count);
      for (int i = 0; windows != nullptr && i < count; i++) {
        const char* title = SDL_GetWindowTitle(windows[i]);
        if (title != nullptr && std::strcmp(title, "Limited") == 0) {
          found = static_cast<::Window>(
              SDL_GetNumberProperty(SDL_GetWindowProperties(windows[i]),
                                    SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
        }
      }
      SDL_free(windows);
      return found;
    });
    if (handle == 0) {
      std::this_thread::sleep_for(20ms);
    }
  }
  XSizeHints hints{};
  long supplied = 0;
  Status read = 0;
  // the limits reach the window from the main thread a little later
  while (handle != 0 && std::chrono::steady_clock::now() < deadline) {
    read = XGetWMNormalHints(display, handle, &hints, &supplied);
    if (read != 0 && (hints.flags & PMaxSize) != 0 && hints.max_width == 300) {
      break;
    }
    std::this_thread::sleep_for(20ms);
  }
  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);
  XCloseDisplay(display);

  // Then
  ASSERT_NE(handle, 0u);
  ASSERT_NE(read, 0);
  ASSERT_NE(hints.flags & PMaxSize, 0);
  EXPECT_EQ(hints.min_width, 200);
  EXPECT_EQ(hints.min_height, 100);
  EXPECT_EQ(hints.max_width, 300);
  EXPECT_EQ(hints.max_height, 32767);
}

// The X11 window of SDL titled \a title, 0 if there is none yet.
::Window HandleOf(RunningApp& app, const char* title) {
  return app.OnMain([title] {
    ::Window found = 0;
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    for (int i = 0; windows != nullptr && i < count; i++) {
      const char* own = SDL_GetWindowTitle(windows[i]);
      if (own != nullptr && std::strcmp(own, title) == 0) {
        found = static_cast<::Window>(
            SDL_GetNumberProperty(SDL_GetWindowProperties(windows[i]),
                                  SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
      }
    }
    SDL_free(windows);
    return found;
  });
}

// Whether \a lower is below \a upper among the root's children (XQueryTree
// lists them from bottom to top).
bool IsBelow(Display* display, ::Window lower, ::Window upper) {
  ::Window root = 0;
  ::Window parent = 0;
  ::Window* children = nullptr;
  unsigned int count = 0;
  if (XQueryTree(display, DefaultRootWindow(display), &root, &parent, &children,
                 &count) == 0) {
    return false;
  }
  int lowerAt = -1;
  int upperAt = -1;
  for (unsigned int i = 0; i < count; i++) {
    if (children[i] == lower) {
      lowerAt = static_cast<int>(i);
    }
    if (children[i] == upper) {
      upperAt = static_cast<int>(i);
    }
  }
  if (children != nullptr) {
    XFree(children);
  }
  return lowerAt >= 0 && upperAt >= 0 && lowerAt < upperAt;
}

TEST(SdlX11WindowTest, WindowsGoBehindOthers) {
  // What is tested: SDL's X11 driver without a window manager (Xvfb); two
  // shown windows; the second sent behind the first, then the first sent
  // behind all.
  // Success criteria: send_behind() succeeds both times; among the root's
  // children the second is then below the first, and after that the
  // first below the second. Skipped without an X server.
  // Why it matters: SDL cannot restack windows; NewGUI restacks them
  // through Xlib as ICCCM asks (XReconfigureWMWindow), so that it also
  // works through a window manager.
  //
  // Given
  Display* display = XOpenDisplay(nullptr);
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.Platform() == nullptr) {
    XCloseDisplay(display);
    GTEST_SKIP() << "no X11 video";
  }
  auto ownedOne =
      std::make_unique<StackWindow>(gfx::Rect{100, 100, 300, 200}, "One");
  ownedOne->show();
  const Messenger one = *Looper::run(std::move(ownedOne));
  auto ownedTwo =
      std::make_unique<StackWindow>(gfx::Rect{150, 150, 350, 250}, "Two");
  ownedTwo->show();
  const Messenger two = *Looper::run(std::move(ownedTwo));
  ::Window oneHandle = 0;
  ::Window twoHandle = 0;
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while ((oneHandle == 0 || twoHandle == 0) &&
         std::chrono::steady_clock::now() < deadline) {
    oneHandle = HandleOf(app, "One");
    twoHandle = HandleOf(app, "Two");
    std::this_thread::sleep_for(20ms);
  }
  const auto waitUntilBelow = [&](::Window lower, ::Window upper) {
    const auto until = std::chrono::steady_clock::now() + 5s;
    while (!IsBelow(display, lower, upper) &&
           std::chrono::steady_clock::now() < until) {
      std::this_thread::sleep_for(20ms);
    }
    return IsBelow(display, lower, upper);
  };
  // When
  const bool twoSent = AskSendBehind(two, one);
  const bool twoBelow = waitUntilBelow(twoHandle, oneHandle);
  const bool oneSent = AskSendBehind(one, Messenger());
  const bool oneBelow = waitUntilBelow(oneHandle, twoHandle);
  (void)one.send_message(msg_quit_requested);
  (void)one.wait_for_looper_quit(5s);
  (void)two.send_message(msg_quit_requested);
  (void)two.wait_for_looper_quit(5s);
  XCloseDisplay(display);

  // Then
  ASSERT_NE(oneHandle, 0u);
  ASSERT_NE(twoHandle, 0u);
  EXPECT_TRUE(twoSent);
  EXPECT_TRUE(twoBelow);
  EXPECT_TRUE(oneSent);
  EXPECT_TRUE(oneBelow);
}

TEST(SdlX11WindowTest, FloatingWindowsAreUtilityWindows) {
  // What is tested: SDL's X11 driver; a window with the window look
  // Floating and the window system's frame; its _NET_WM_WINDOW_TYPE.
  // Skipped without an X server.
  // Success criteria: The type is _NET_WM_WINDOW_TYPE_UTILITY.
  // Why it matters: ::Window managers give palettes (Haiku's
  // B_FLOATING_WINDOW_LOOK) a smaller frame and keep them out of the task
  // bar when they know the type.
  //
  // Given
  Display* display = XOpenDisplay(nullptr);
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.Platform() == nullptr) {
    XCloseDisplay(display);
    GTEST_SKIP() << "no X11 video";
  }
  auto owned = std::make_unique<ngui::Window>(gfx::Rect{100, 100, 300, 200},
                                              "Palette", WindowLook::floating);
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));

  // When
  ::Window handle = 0;
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (handle == 0 && std::chrono::steady_clock::now() < deadline) {
    handle = HandleOf(app, "Palette");
    if (handle == 0) {
      std::this_thread::sleep_for(20ms);
    }
  }
  const Atom typeAtom = XInternAtom(display, "_NET_WM_WINDOW_TYPE", False);
  const Atom utility =
      XInternAtom(display, "_NET_WM_WINDOW_TYPE_UTILITY", False);
  Atom type = 0;
  Atom actualType = 0;
  int format = 0;
  unsigned long count = 0;
  unsigned long after = 0;
  unsigned char* data = nullptr;
  if (handle != 0 &&
      XGetWindowProperty(display, handle, typeAtom, 0, 1, False, XA_ATOM,
                         &actualType, &format, &count, &after,
                         &data) == Success &&
      data != nullptr) {
    if (count > 0) {
      type = reinterpret_cast<Atom*>(data)[0];
    }
    XFree(data);
  }
  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);
  XCloseDisplay(display);

  // Then
  ASSERT_NE(handle, 0u);
  EXPECT_EQ(type, utility);
}

TEST(SdlX11WindowTest, FloatingWindowsStayAbove) {
  // What is tested: SDL's X11 driver; a window with the feel floating_all;
  // its _NET_WM_STATE. Skipped without an X server.
  // Success criteria: The state holds _NET_WM_STATE_ABOVE.
  // Why it matters: The window manager keeps floating windows
  // (B_FLOATING_ALL_WINDOW_FEEL, palettes) above the others.
  //
  // Given
  Display* display = XOpenDisplay(nullptr);
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.Platform() == nullptr) {
    XCloseDisplay(display);
    GTEST_SKIP() << "no X11 video";
  }
  auto owned = std::make_unique<ngui::Window>(gfx::Rect{100, 100, 300, 200},
                                              "Above", WindowLook::floating,
                                              WindowFeel::floating_all);
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));

  // When
  const Atom stateAtom = XInternAtom(display, "_NET_WM_STATE", False);
  const Atom above = XInternAtom(display, "_NET_WM_STATE_ABOVE", False);
  ::Window handle = 0;
  bool isAbove = false;
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (!isAbove && std::chrono::steady_clock::now() < deadline) {
    if (handle == 0) {
      handle = HandleOf(app, "Above");
    }
    Atom actualType = 0;
    int format = 0;
    unsigned long count = 0;
    unsigned long after = 0;
    unsigned char* data = nullptr;
    if (handle != 0 &&
        XGetWindowProperty(display, handle, stateAtom, 0, 16, False, XA_ATOM,
                           &actualType, &format, &count, &after,
                           &data) == Success &&
        data != nullptr) {
      for (unsigned long i = 0; i < count; i++) {
        isAbove = isAbove || reinterpret_cast<Atom*>(data)[i] == above;
      }
      XFree(data);
    }
    if (!isAbove) {
      std::this_thread::sleep_for(20ms);
    }
  }
  (void)window.send_message(msg_quit_requested);
  (void)window.wait_for_looper_quit(5s);
  XCloseDisplay(display);

  // Then
  ASSERT_NE(handle, 0u);
  EXPECT_TRUE(isAbove);
}

TEST(SdlX11WindowTest, TheNativeHandleIsTheShownWindow) {
  // What is tested: SDL's X11 driver; a window of the platform, shown and
  // with a frame presented (show_frame(): SDL's window surface); its native
  // handle (PlatformWindow::native()) against the X11 window SDL has then.
  // Success criteria: Both are the same X11 window, not 0. Skipped without
  // an X server.
  // Why it matters: SDL may back the window surface with an OpenGL
  // renderer and make the window anew for it (a new X11 window). The
  // handle NewGUI keeps for restacking and XDND pointed at the replaced,
  // destroyed window when that happened at the first frame (seen under
  // GNOME's XWayland).
  //
  // Given
  Display* display = XOpenDisplay(nullptr);
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  XCloseDisplay(display);
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.Platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
  platform::extension::WindowSpec spec;
  spec.title = "Native";
  spec.frame = {10, 20, 110, 120};
  std::unique_ptr<platform::extension::PlatformWindow> window =
      *app.Platform()->create_platform_window(spec);
  window->show();
  const auto side = static_cast<std::int32_t>(100 * window->scale());
  const std::vector<std::byte> pixels(static_cast<std::size_t>(side * side * 4),
                                      std::byte{255});
  const std::array<gfx::IntRect, 1> all = {{{0, 0, side, side}}};

  // When
  const bool presented =
      window
          ->present({side, side, static_cast<std::uint32_t>(side) * 4u,
                     gfx::extension::PixelFormat::bgra8_premul, pixels},
                    all)
          .has_value();
  // the frame is shown on the main thread, before this work
  const auto shown = app.OnMain([] {
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    SDL_Window* found = count > 0 ? windows[0] : nullptr;
    SDL_free(windows);
    return found == nullptr ? std::uintptr_t{0}
                            : static_cast<std::uintptr_t>(SDL_GetNumberProperty(
                                  SDL_GetWindowProperties(found),
                                  SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
  });
  const gfx::extension::NativeWindow native = window->native();
  window.reset();

  // Then
  EXPECT_TRUE(presented);
  EXPECT_NE(shown, 0u);
  EXPECT_EQ(native.window, shown);
}

TEST(SdlX11WindowTest, TheAppIdNamesTheWindows) {
  // What is tested: SDL's X11 driver; the application's metadata set on
  // the platform (set_app_metadata(): "Example", "1.2", "org.example.App"),
  // then a window of the platform, shown.
  // Success criteria: The window's WM_CLASS has the class
  // "org.example.App". Skipped without an X server.
  // Why it matters: The desktop shows a window with the name and icon of
  // the desktop file named as its WM_CLASS (under Wayland its app_id).
  // With the program's name there instead the windows showed with a
  // generic icon, apart from the application's launcher.
  //
  // Given
  Display* display = XOpenDisplay(nullptr);
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.Platform() == nullptr) {
    XCloseDisplay(display);
    GTEST_SKIP() << "no X11 video";
  }
  platform::extension::WindowSpec spec;
  spec.title = "Named";
  spec.frame = {10, 20, 110, 120};

  // When
  app.Platform()->set_app_metadata({"Example", "1.2", "org.example.App"});
  std::unique_ptr<platform::extension::PlatformWindow> window =
      *app.Platform()->create_platform_window(spec);
  window->show();
  const auto handle = app.OnMain([] {
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    SDL_Window* found = count > 0 ? windows[0] : nullptr;
    SDL_free(windows);
    return found == nullptr ? std::uintptr_t{0}
                            : static_cast<std::uintptr_t>(SDL_GetNumberProperty(
                                  SDL_GetWindowProperties(found),
                                  SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
  });
  XClassHint hint{};
  const bool read =
      handle != 0 &&
      XGetClassHint(display, static_cast<::Window>(handle), &hint) != 0;
  const std::string windowClass =
      read && hint.res_class != nullptr ? hint.res_class : "";
  if (hint.res_name != nullptr) {
    XFree(hint.res_name);
  }
  if (hint.res_class != nullptr) {
    XFree(hint.res_class);
  }
  window.reset();
  app.Platform()->set_app_metadata({});
  XCloseDisplay(display);

  // Then
  EXPECT_TRUE(read);
  EXPECT_EQ(windowClass, "org.example.App");
}

}  // namespace
