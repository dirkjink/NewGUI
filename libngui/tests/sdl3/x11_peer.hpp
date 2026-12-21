/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The other program of the X11 drag and drop tests: XDND's client
// messages, its own connection to the X server, the windows of SDL's X11
// driver and their cursors, and the NewGUI window that drags out. Needs
// Xlib, so it comes after NewGUI's headers: Xlib defines Bool, Status,
// None and others as macros.

#include "running_app.hpp"
#include "support/bytes.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

// after NewGUI's headers: Xlib defines Bool, Status, None and others as
// macros
#include <X11/X.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <X11/extensions/Xfixes.h>

namespace ngui::test {

using namespace std::chrono_literals;

// A client message of format 32, as XDND sends them, with \a values as its
// data. Xlib's data is a C union of bytes, shorts and longs.
inline XEvent client_message(Display* display, ::Window window, Atom type,
                             const std::array<long, 5>& values) {
  XEvent event{};
  event.xclient.type = ClientMessage;
  event.xclient.display = display;
  event.xclient.window = window;
  event.xclient.message_type = type;
  event.xclient.format = 32;
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access)
  std::ranges::copy(values, std::begin(event.xclient.data.l));
  return event;
}

// The data of a client message of format 32 (XDND's): its five longs.
inline std::span<const long, 5> client_longs(
    const XClientMessageEvent& message) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access)
  return message.data.l;
}

// SDL's windows, on the main thread.
inline std::vector<SDL_Window*> sdl_windows() {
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

// A connection to the X server, nullptr without one; with a few tries,
// since the server may be starting over after the clients of the last test
// left.
inline Display* open_display() {
  for (int attempt = 0; attempt < 50; attempt++) {
    Display* display = XOpenDisplay(nullptr);
    if (display != nullptr || std::getenv("DISPLAY") == nullptr) {
      return display;
    }
    std::this_thread::sleep_for(20ms);
  }
  return nullptr;
}

// The X11 window of the shown SDL window titled \a title; 0 if there is
// none within 5 s.
inline ::Window window_of(RunningApp& app, const char* title) {
  ::Window window = 0;
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (window == 0 && std::chrono::steady_clock::now() < deadline) {
    window = app.on_main([title] {
      ::Window found = 0;
      for (SDL_Window* sdl_window : sdl_windows()) {
        const char* shown = SDL_GetWindowTitle(sdl_window);
        if (shown != nullptr && std::strcmp(shown, title) == 0 &&
            (SDL_GetWindowFlags(sdl_window) & SDL_WINDOW_HIDDEN) == 0) {
          found = static_cast<::Window>(
              SDL_GetNumberProperty(SDL_GetWindowProperties(sdl_window),
                                    SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
        }
      }
      return found;
    });
    if (window == 0) {
      std::this_thread::sleep_for(20ms);
    }
  }
  return window;
}

// Waits until the view of a test window has drawn (\a drawn) and its X
// window \a window is viewable, so that it takes the mouse; false after 5 s.
// (Window::capture_frame() would not do: on the SDL platform it reads GPU
// windows only.)
inline bool wait_until_shown(Display* display, ::Window window,
                             const std::atomic<bool>& drawn) {
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (std::chrono::steady_clock::now() < deadline) {
    XWindowAttributes attributes{};
    if (drawn && XGetWindowAttributes(display, window, &attributes) != 0 &&
        attributes.map_state == IsViewable) {
      return true;
    }
    std::this_thread::sleep_for(10ms);
  }
  return false;
}

// A "PNG" of 1 MiB: its signature, then bytes counting up (more than
// one piece of INCR either way).
inline std::string big_png() {
  std::string png = "\x89PNG";
  png.resize(std::size_t{1024} * 1024);
  for (std::size_t i = 4; i < png.size(); i++) {
    png[i] = static_cast<char>(i * 7 % 251);
  }
  return png;
}

// A window "Drags" whose view drags "hello" and a PNG when it is pressed,
// with the part \a dragged of the view as the drag image.
class DragWindow : public ngui::Window {
 public:
  explicit DragWindow(gfx::Rect dragged = {0, 0, 10, 10})
      : ngui::Window({200, 200, 400, 320}, "Drags", WindowLook::titled) {
    class DragView : public View {
     public:
      DragView(gfx::Rect dragged, std::shared_ptr<std::atomic<bool>> drawn)
          : View(gfx::Rect{0, 0, 200, 120}, "drag", follow_all,
                 ViewFlag::will_draw),
            dragged_(dragged),
            drawn_(std::move(drawn)) {}

      void draw(look::DrawContext& context) override {
        View::draw(context);
        *drawn_ = true;
      }

      void mouse_down(gfx::Point /* where*/) override {
        Message message(msg_simple_data);
        const std::string_view hello = "hello";
        const std::string png = big_png();
        (void)message.add_data("text/plain", TypeCode::mime,
                               std::as_bytes(std::span(hello)));
        (void)message.add_data("image/png", TypeCode::mime,
                               std::as_bytes(std::span(png)));
        drag_message(message, dragged_);
      }

     private:
      gfx::Rect dragged_;
      std::shared_ptr<std::atomic<bool>> drawn_;
    };
    add_child(std::make_unique<DragView>(dragged, drawn_));
  }

  // Set once the view has drawn; it outlives the window.
  [[nodiscard]] std::shared_ptr<std::atomic<bool>> drawn() const {
    return drawn_;
  }

 private:
  std::shared_ptr<std::atomic<bool>> drawn_ =
      std::make_shared<std::atomic<bool>>(false);
};

}  // namespace ngui::test
