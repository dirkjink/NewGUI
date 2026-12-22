/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The SDL platform's windows on X11 as the window manager sees them
// (WM_NORMAL_HINTS). Needs an X server (Xvfb in the CI); without one the
// test is skipped.

#include "look/look_gallery.hpp"
#include "running_app.hpp"
#include "stack_window.hpp"
#include "support/bytes.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/haiku_look.hpp>
#include <libngui/looper.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl_platform.hpp>
#include <libngui/window.hpp>

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <vector>

// after NewGUI's headers: Xlib defines Bool, Status, None and others as
// macros
#include <X11/X.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>

// after NewGUI's other headers, as it includes Xlib's
#include "x11_peer.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using ngui::test::x11_drag_drop::open_display;
using namespace std::chrono_literals;

// SDL's windows, on the main thread.
std::vector<SDL_Window*> sdl_windows() {
  int count = 0;
  SDL_Window** list = SDL_GetWindows(&count);
  std::vector<SDL_Window*> windows;
  if (list != nullptr) {
    const std::span<SDL_Window* const> all(list,
                                           static_cast<std::size_t>(count));
    windows.assign(all.begin(), all.end());
  }
  SDL_free(static_cast<void*>(list));
  return windows;
}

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
  Display* display = open_display();
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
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
    handle = app.on_main([] {
      ::Window found = 0;
      for (SDL_Window* sdl_window : sdl_windows()) {
        const char* title = SDL_GetWindowTitle(sdl_window);
        if (title != nullptr && std::strcmp(title, "Limited") == 0) {
          found = static_cast<::Window>(
              SDL_GetNumberProperty(SDL_GetWindowProperties(sdl_window),
                                    SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
        }
      }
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
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());
  XCloseDisplay(display);

  // Then
  ASSERT_NE(handle, 0U);
  ASSERT_NE(read, 0);
  ASSERT_NE(hints.flags & PMaxSize, 0);
  EXPECT_EQ(hints.min_width, 200);
  EXPECT_EQ(hints.min_height, 100);
  EXPECT_EQ(hints.max_width, 300);
  EXPECT_EQ(hints.max_height, 32767);
}

// The X11 window of SDL titled \a title, 0 if there is none yet.
::Window handle_of(RunningApp& app, const char* title) {
  return app.on_main([title] {
    ::Window found = 0;
    for (SDL_Window* sdl_window : sdl_windows()) {
      const char* own = SDL_GetWindowTitle(sdl_window);
      if (own != nullptr && std::strcmp(own, title) == 0) {
        found = static_cast<::Window>(
            SDL_GetNumberProperty(SDL_GetWindowProperties(sdl_window),
                                  SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
      }
    }
    return found;
  });
}

// Whether \a lower is below \a upper among the root's children (XQueryTree
// lists them from bottom to top).
bool is_below(Display* display, ::Window lower, ::Window upper) {
  ::Window root = 0;
  ::Window parent = 0;
  ::Window* children = nullptr;
  unsigned int count = 0;
  if (XQueryTree(display, DefaultRootWindow(display), &root, &parent, &children,
                 &count) == 0) {
    return false;
  }
  int lower_at = -1;
  int upper_at = -1;
  int at = 0;
  for (const ::Window child : std::span(children, count)) {
    if (child == lower) {
      lower_at = at;
    }
    if (child == upper) {
      upper_at = at;
    }
    at++;
  }
  if (children != nullptr) {
    XFree(children);
  }
  return lower_at >= 0 && upper_at >= 0 && lower_at < upper_at;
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
  Display* display = open_display();
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    XCloseDisplay(display);
    GTEST_SKIP() << "no X11 video";
  }
  auto owned_one =
      std::make_unique<StackWindow>(gfx::Rect{100, 100, 300, 200}, "One");
  owned_one->show();
  const Messenger one = *Looper::run(std::move(owned_one));
  auto owned_two =
      std::make_unique<StackWindow>(gfx::Rect{150, 150, 350, 250}, "Two");
  owned_two->show();
  const Messenger two = *Looper::run(std::move(owned_two));
  ::Window one_handle = 0;
  ::Window two_handle = 0;
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while ((one_handle == 0 || two_handle == 0) &&
         std::chrono::steady_clock::now() < deadline) {
    one_handle = handle_of(app, "One");
    two_handle = handle_of(app, "Two");
    std::this_thread::sleep_for(20ms);
  }
  const auto wait_until_below = [&](::Window lower, ::Window upper) {
    const auto until = std::chrono::steady_clock::now() + 5s;
    while (!is_below(display, lower, upper) &&
           std::chrono::steady_clock::now() < until) {
      std::this_thread::sleep_for(20ms);
    }
    return is_below(display, lower, upper);
  };
  // When
  const bool two_sent = ask_send_behind(two, one);
  const bool two_below = wait_until_below(two_handle, one_handle);
  const bool one_sent = ask_send_behind(one, Messenger());
  const bool one_below = wait_until_below(one_handle, two_handle);
  (void)one.send_message(msg_quit_requested);
  EXPECT_TRUE(one.wait_for_looper_quit(5s).has_value());
  (void)two.send_message(msg_quit_requested);
  EXPECT_TRUE(two.wait_for_looper_quit(5s).has_value());
  XCloseDisplay(display);

  // Then
  ASSERT_NE(one_handle, 0U);
  ASSERT_NE(two_handle, 0U);
  EXPECT_TRUE(two_sent);
  EXPECT_TRUE(two_below);
  EXPECT_TRUE(one_sent);
  EXPECT_TRUE(one_below);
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
  Display* display = open_display();
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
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
    handle = handle_of(app, "Palette");
    if (handle == 0) {
      std::this_thread::sleep_for(20ms);
    }
  }
  const Atom type_atom = XInternAtom(display, "_NET_WM_WINDOW_TYPE", False);
  const Atom utility =
      XInternAtom(display, "_NET_WM_WINDOW_TYPE_UTILITY", False);
  Atom type = 0;
  Atom actual_type = 0;
  int format = 0;
  unsigned long count = 0;
  unsigned long after = 0;
  unsigned char* data = nullptr;
  if (handle != 0 &&
      XGetWindowProperty(display, handle, type_atom, 0, 1, False, XA_ATOM,
                         &actual_type, &format, &count, &after,
                         &data) == Success &&
      data != nullptr) {
    if (count > 0) {
      type = *ngui::test::property_values<Atom>(data);
    }
    XFree(data);
  }
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());
  XCloseDisplay(display);

  // Then
  ASSERT_NE(handle, 0U);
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
  Display* display = open_display();
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    XCloseDisplay(display);
    GTEST_SKIP() << "no X11 video";
  }
  auto owned = std::make_unique<ngui::Window>(gfx::Rect{100, 100, 300, 200},
                                              "Above", WindowLook::floating,
                                              WindowFeel::floating_all);
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));

  // When
  const Atom state_atom = XInternAtom(display, "_NET_WM_STATE", False);
  const Atom above = XInternAtom(display, "_NET_WM_STATE_ABOVE", False);
  ::Window handle = 0;
  bool is_above = false;
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (!is_above && std::chrono::steady_clock::now() < deadline) {
    if (handle == 0) {
      handle = handle_of(app, "Above");
    }
    Atom actual_type = 0;
    int format = 0;
    unsigned long count = 0;
    unsigned long after = 0;
    unsigned char* data = nullptr;
    if (handle != 0 &&
        XGetWindowProperty(display, handle, state_atom, 0, 16, False, XA_ATOM,
                           &actual_type, &format, &count, &after,
                           &data) == Success &&
        data != nullptr) {
      const std::span<const Atom> states(
          ngui::test::property_values<Atom>(data), count);
      is_above = is_above || std::ranges::find(states, above) != states.end();
      XFree(data);
    }
    if (!is_above) {
      std::this_thread::sleep_for(20ms);
    }
  }
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());
  XCloseDisplay(display);

  // Then
  ASSERT_NE(handle, 0U);
  EXPECT_TRUE(is_above);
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
  Display* display = open_display();
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  XCloseDisplay(display);
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
  platform::extension::WindowSpec spec;
  spec.title = "Native";
  spec.frame = {10, 20, 110, 120};
  std::unique_ptr<platform::extension::PlatformWindow> window =
      *app.platform()->create_platform_window(spec);
  window->show();
  const auto side = static_cast<std::int32_t>(100 * window->scale());
  const std::vector<std::byte> pixels(static_cast<std::size_t>(side * side * 4),
                                      std::byte{255});
  const std::array<gfx::IntRect, 1> all = {
      {{.x0 = 0, .y0 = 0, .x1 = side, .y1 = side}}};

  // When
  const bool presented =
      window
          ->present({.width = side,
                     .height = side,
                     .stride = static_cast<std::size_t>(side) * 4,
                     .format = gfx::extension::PixelFormat::bgra8_premul,
                     .bytes = pixels},
                    all)
          .has_value();
  // the frame is shown on the main thread, before this work
  const auto shown = app.on_main([] {
    const std::vector<SDL_Window*> windows = sdl_windows();
    SDL_Window* found = windows.empty() ? nullptr : windows.front();
    return found == nullptr ? std::uintptr_t{0}
                            : static_cast<std::uintptr_t>(SDL_GetNumberProperty(
                                  SDL_GetWindowProperties(found),
                                  SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
  });
  const gfx::extension::NativeWindow native = window->native();
  window.reset();

  // Then
  EXPECT_TRUE(presented);
  EXPECT_NE(shown, 0U);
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
  Display* display = open_display();
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    XCloseDisplay(display);
    GTEST_SKIP() << "no X11 video";
  }
  platform::extension::WindowSpec spec;
  spec.title = "Named";
  spec.frame = {10, 20, 110, 120};

  // When
  app.platform()->set_app_metadata(
      {.name = "Example", .version = "1.2", .id = "org.example.App"});
  std::unique_ptr<platform::extension::PlatformWindow> window =
      *app.platform()->create_platform_window(spec);
  window->show();
  const auto handle = app.on_main([] {
    const std::vector<SDL_Window*> windows = sdl_windows();
    SDL_Window* found = windows.empty() ? nullptr : windows.front();
    return found == nullptr ? std::uintptr_t{0}
                            : static_cast<std::uintptr_t>(SDL_GetNumberProperty(
                                  SDL_GetWindowProperties(found),
                                  SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
  });
  XClassHint hint{};
  const bool read =
      handle != 0 &&
      XGetClassHint(display, static_cast<::Window>(handle), &hint) != 0;
  const std::string window_class =
      read && hint.res_class != nullptr ? hint.res_class : "";
  if (hint.res_name != nullptr) {
    XFree(hint.res_name);
  }
  if (hint.res_class != nullptr) {
    XFree(hint.res_class);
  }
  window.reset();
  app.platform()->set_app_metadata({});
  XCloseDisplay(display);

  // Then
  EXPECT_TRUE(read);
  EXPECT_EQ(window_class, "org.example.App");
}

// The pixels of the root window's \a area, as \a display shows them.
std::vector<unsigned long> screen_pixels(Display* display,
                                         const gfx::IntRect& area) {
  std::vector<unsigned long> pixels;
  XImage* image =
      XGetImage(display, DefaultRootWindow(display), area.x0, area.y0,
                static_cast<unsigned>(area.x1 - area.x0),
                static_cast<unsigned>(area.y1 - area.y0), AllPlanes, ZPixmap);
  if (image == nullptr) {
    return pixels;
  }
  for (int y = 0; y < image->height; y++) {
    for (int x = 0; x < image->width; x++) {
      pixels.push_back(XGetPixel(image, x, y) & 0xffffff);
    }
  }
  XDestroyImage(image);
  return pixels;
}

TEST(SdlX11WindowTest, AGpuWindowShowsItsFrameAgainWhenUncovered) {
  // What is tested: SDL's X11 driver with GPU rendering on and Skia
  // registered, on a server without a compositing manager: a window with the
  // gallery of controls as its frame; a red window of the test's laid over it
  // and destroyed again; the screen's pixels before, meanwhile and after.
  // Success criteria: The red window covers all of the area, and afterwards it
  // shows the same pixels as before. Skipped without an X server or without
  // OpenGL there.
  // Why it matters: Without a compositing manager the X server forgets what
  // was covered and asks for it again. Windows drawn on the CPU showed
  // their pixels again, those on the GPU kept the other window's until their
  // next frame.
  //
  // Given
  Display* display = open_display();
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  (void)gfx::SkiaBackend::add_to_registry(gfx::BackendRegistry::get_default());
  const RunningApp app;
  if (app.platform() == nullptr) {
    XCloseDisplay(display);
    GTEST_SKIP() << "no X11 video";
  }
  app.platform()->set_gpu_rendering(true);
  platform::extension::WindowSpec spec;
  spec.title = "uncovered";
  spec.frame = {10, 20, 250, 156};
  auto created = app.platform()->create_platform_window(spec);
  ASSERT_TRUE(created.has_value()) << created.error().message;
  std::unique_ptr<platform::extension::PlatformWindow> window =
      std::move(*created);
  if (!window->draws_lists()) {
    window.reset();
    XCloseDisplay(display);
    GTEST_SKIP() << "no OpenGL under X11";
  }
  window->show();
  const auto look = look::create_haiku_look();
  constexpr gfx::IntRect area = {.x0 = 20, .y0 = 30, .x1 = 220, .y1 = 130};
  // waits until the area looks as \a done says; its pixels then
  const auto wait_for = [&](const auto& done) {
    std::vector<unsigned long> pixels = screen_pixels(display, area);
    const auto end = std::chrono::steady_clock::now() + 5s;
    while (!done(pixels) && std::chrono::steady_clock::now() < end) {
      std::this_thread::sleep_for(20ms);
      pixels = screen_pixels(display, area);
    }
    return pixels;
  };
  constexpr unsigned long red = 0xff0000;
  const auto all_red = [](const std::vector<unsigned long>& pixels) {
    return std::ranges::all_of(
        pixels, [](unsigned long pixel) { return pixel == red; });
  };
  const auto has_content = [](const std::vector<unsigned long>& pixels) {
    return std::ranges::any_of(pixels, [&pixels](unsigned long pixel) {
      return pixel != pixels.front();
    });
  };

  // When
  ASSERT_TRUE(
      window->present_list(look_gallery(*look), {1, 1, 1, 1}).has_value());
  // the frame was swapped in when its pixels can be read
  EXPECT_TRUE(window->read_shown_frame().has_value());
  const std::vector<unsigned long> before = wait_for(has_content);
  XSetWindowAttributes attributes{};
  attributes.override_redirect = True;
  attributes.background_pixel = red;
  const ::Window cover =
      XCreateWindow(display, DefaultRootWindow(display), 0, 0, 400, 300, 0,
                    CopyFromParent, InputOutput, CopyFromParent,
                    CWOverrideRedirect | CWBackPixel, &attributes);
  (void)XMapRaised(display, cover);
  const std::vector<unsigned long> covered = wait_for(all_red);
  XDestroyWindow(display, cover);
  const std::vector<unsigned long> after =
      wait_for([&before](const std::vector<unsigned long>& pixels) {
        return pixels == before;
      });
  window.reset();
  XCloseDisplay(display);

  // Then
  ASSERT_FALSE(before.empty());
  EXPECT_TRUE(has_content(before));
  EXPECT_TRUE(all_red(covered));
  EXPECT_EQ(after, before);
}

}  // namespace
