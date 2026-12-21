/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Drags out of a NewGUI window to other programs on X11: the test is
// the other program on a connection of its own, an XDND target that
// takes the drag, with the mouse moved and pressed through XTest as a
// user would. Needs an X server (Xvfb in the CI); without one the tests
// are skipped.

#include "running_app.hpp"
#include "support/bytes.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/gfx/rect.hpp>
#include <libngui/looper.hpp>

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdlib>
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
#include <X11/extensions/XTest.h>
#include <X11/extensions/Xfixes.h>

// after NewGUI's other headers, as it includes Xlib's
#include "x11_peer.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace ngui::test::x11_drag_drop;
using namespace std::chrono_literals;

// The serial of the cursor shown now (0 if XFixes cannot tell): the same
// cursor, the same serial.
unsigned long shown_cursor(Display* display) {
  XFixesCursorImage* image = XFixesGetCursorImage(display);
  if (image == nullptr) {
    return 0;
  }
  const unsigned long serial = image->cursor_serial;
  XFree(image);
  return serial;
}

// An XDND target (version 5) of the test's own, a window at (600, 200) of
// the screen; it takes every drag, and asks for UTF8_STRING and image/png.
// With an \a aware_format of 8 its XdndAware is the version as a byte, as a
// malformed target might have it.
class DropTarget {
 public:
  explicit DropTarget(Display* display, int aware_format = 32)
      : display_(display) {
    XSetWindowAttributes attributes{};
    attributes.override_redirect = True;
    window_ = XCreateWindow(display, DefaultRootWindow(display), 600, 200, 200,
                            150, 0, CopyFromParent, InputOutput, CopyFromParent,
                            CWOverrideRedirect, &attributes);
    const Atom version = 5;
    const unsigned char version_byte = 5;
    (void)XChangeProperty(
        display, window_, intern("XdndAware"), XA_ATOM, aware_format,
        PropModeReplace,
        aware_format == 8 ? &version_byte : ngui::test::property_data(&version),
        1);
    (void)XSelectInput(display, window_, PropertyChangeMask);
    (void)XMapRaised(display, window_);
    (void)XSync(display, False);
  }

  ~DropTarget() {
    XDestroyWindow(display_, window_);
    XCloseDisplay(display_);
  }
  DropTarget(const DropTarget&) = delete;
  DropTarget& operator=(const DropTarget&) = delete;
  DropTarget(DropTarget&&) = delete;
  DropTarget& operator=(DropTarget&&) = delete;

  Atom intern(const char* name) const {
    return XInternAtom(display_, name, False);
  }

  // Handles the XDND messages and data that came.
  void pump() {
    while (XPending(display_) > 0) {
      XEvent event;
      XNextEvent(display_, &event);
      if (event.type == ClientMessage) {
        handle_message(event.xclient);
      } else if (event.type == SelectionNotify) {
        handle_data(event.xselection);
      } else if (event.type == PropertyNotify && incremental_ &&
                 event.xproperty.state == PropertyNewValue &&
                 event.xproperty.atom == intern("TEST_DATA")) {
        read_piece();
      }
    }
  }

  std::vector<std::string> types;
  int positions = 0;
  bool dropped = false;
  bool left = false;
  bool finished = false;
  std::string text;
  std::string png;
  bool incremental = false;

 private:
  void handle_message(const XClientMessageEvent& message) {
    const auto source = static_cast<::Window>(client_longs(message)[0]);
    if (message.message_type == intern("XdndEnter")) {
      source_ = source;
      types.clear();
      Atom type = None;
      int format = 0;
      unsigned long count = 0;
      unsigned long after = 0;
      unsigned char* data = nullptr;
      if ((client_longs(message)[1] & 1) != 0 &&
          XGetWindowProperty(display_, source, intern("XdndTypeList"), 0, 64,
                             False, XA_ATOM, &type, &format, &count, &after,
                             &data) == Success &&
          (data != nullptr)) {
        for (const Atom atom :
             std::span(ngui::test::property_values<Atom>(data), count)) {
          char* name = XGetAtomName(display_, atom);
          types.emplace_back(name);
          XFree(name);
        }
      }
      if (data != nullptr) {
        XFree(data);
      }
    } else if (message.message_type == intern("XdndPosition")) {
      positions++;
      send(intern("XdndStatus"), 1, 0,
           static_cast<long>(intern("XdndActionCopy")));
    } else if (message.message_type == intern("XdndLeave")) {
      left = true;
    } else if (message.message_type == intern("XdndDrop")) {
      dropped = true;
      time_ = static_cast<Time>(client_longs(message)[2]);
      ask("UTF8_STRING");
    }
  }

  void handle_data(const XSelectionEvent& selection) {
    std::string bytes;
    if (selection.property != None) {
      Atom type = None;
      int format = 0;
      unsigned long count = 0;
      unsigned long after = 0;
      unsigned char* data = nullptr;
      if (XGetWindowProperty(display_, window_, selection.property, 0, 1024,
                             True, AnyPropertyType, &type, &format, &count,
                             &after, &data) == Success &&
          data != nullptr) {
        bytes.assign(ngui::test::byte_pointer<char>(data), count);
      }
      if (data != nullptr) {
        XFree(data);
      }
      if (type == intern("INCR")) {
        // in pieces: deleting the property (done) asks for each
        incremental_ = true;
        incremental = true;
        png.clear();
        return;
      }
    }
    if (selection.target == intern("UTF8_STRING")) {
      text = bytes;
      ask("image/png");
      return;
    }
    png = bytes;
    send(intern("XdndFinished"), 1, static_cast<long>(intern("XdndActionCopy")),
         0);
    finished = true;
  }

  // A piece of the PNG coming in pieces; the empty one ends it.
  void read_piece() {
    Atom type = None;
    int format = 0;
    unsigned long count = 0;
    unsigned long after = 0;
    unsigned char* data = nullptr;
    if (XGetWindowProperty(display_, window_, intern("TEST_DATA"), 0,
                           1024L * 1024, True, AnyPropertyType, &type, &format,
                           &count, &after, &data) == Success &&
        data != nullptr) {
      png.append(ngui::test::byte_pointer<char>(data), count);
    }
    if (data != nullptr) {
      XFree(data);
    }
    if (count > 0) {
      return;
    }
    incremental_ = false;
    send(intern("XdndFinished"), 1, static_cast<long>(intern("XdndActionCopy")),
         0);
    finished = true;
  }

  void ask(const char* type) {
    (void)XConvertSelection(display_, intern("XdndSelection"), intern(type),
                            intern("TEST_DATA"), window_, time_);
    (void)XFlush(display_);
  }

  void send(Atom type, long l1, long l2, long l4) {
    XEvent event = client_message(display_, source_, type,
                                  {static_cast<long>(window_), l1, l2, 0, l4});
    (void)XSendEvent(display_, source_, False, NoEventMask, &event);
    (void)XFlush(display_);
  }

  Display* display_;
  ::Window window_ = 0;
  ::Window source_ = 0;
  Time time_ = CurrentTime;
  bool incremental_ = false;
};

TEST(SdlX11DragSourceTest, DragsGoToOtherPrograms) {
  // What is tested: An application on the SDL platform with SDL's X11
  // driver and a window "Drags" whose view drags "hello" (text/plain)
  // and a PNG of 1 MiB (image/png) when pressed; the test, as another
  // program, has
  // an XDND target window at (600, 200) of the screen. Through XTest the
  // mouse is pressed in the view, moved in steps onto the target and
  // released there, then moved back into the window; the target accepts
  // every position and asks for UTF8_STRING and image/png after the
  // drop. The cursor shown (XFixes) before the press, between the
  // windows, over the target and back in the window.
  // Success criteria: The target hears XdndEnter with the types
  // text/plain;charset=utf-8, UTF8_STRING, text/plain and image/png in
  // XdndTypeList, at least one XdndPosition and the XdndDrop, no
  // XdndLeave; it gets "hello" and all of the PNG, in pieces (INCR, as
  // data larger than 256 KiB goes). The cursor between the windows (no
  // drop), over the target (copy) and before the press are three
  // different ones; back in the window after the drop it is neither drag
  // cursor. Skipped without an X server or XTest.
  // Why it matters: A drag out of NewGUI's windows must reach other
  // programs on X11 as on Windows and macOS; SDL drags
  // nothing out.
  //
  // Given
  Display* display = open_display();
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  int event = 0;
  int error = 0;
  int major = 0;
  int minor = 0;
  if (XTestQueryExtension(display, &event, &error, &major, &minor) == 0) {
    XCloseDisplay(display);
    GTEST_SKIP() << "no XTest";
  }
  DropTarget target(display);
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
  auto owned = std::make_unique<DragWindow>();
  const std::shared_ptr<std::atomic<bool>> drawn = owned->drawn();
  owned->show();
  (void)Looper::run(std::move(owned));
  ::Window window = 0;
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (window == 0 && std::chrono::steady_clock::now() < deadline) {
    window = app.on_main([] {
      ::Window found = 0;
      for (SDL_Window* sdl_window : sdl_windows()) {
        const char* title = SDL_GetWindowTitle(sdl_window);
        if (title != nullptr && std::strcmp(title, "Drags") == 0 &&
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
  ASSERT_NE(window, 0U);
  ASSERT_TRUE(wait_until_shown(display, window, *drawn));
  int start_x = 0;
  int start_y = 0;
  ::Window child = 0;
  (void)XTranslateCoordinates(display, window, DefaultRootWindow(display), 50,
                              40, &start_x, &start_y, &child);
  const auto pause = [&target](std::chrono::milliseconds time) {
    const auto end = std::chrono::steady_clock::now() + time;
    while (std::chrono::steady_clock::now() < end) {
      target.pump();
      std::this_thread::sleep_for(5ms);
    }
  };

  // When
  (void)XTestFakeMotionEvent(display, -1, start_x, start_y, CurrentTime);
  (void)XFlush(display);
  pause(100ms);
  (void)XTestFakeButtonEvent(display, 1, True, CurrentTime);
  (void)XFlush(display);
  pause(100ms);
  const unsigned long before = shown_cursor(display);
  unsigned long no_drop = 0;
  for (int step = 1; step <= 20; step++) {
    (void)XTestFakeMotionEvent(
        display, -1, start_x + (((700 - start_x) * step) / 20),
        start_y + (((270 - start_y) * step) / 20), CurrentTime);
    (void)XFlush(display);
    pause(40ms);
    // between the windows (x about 520)
    if (step == 12) {
      no_drop = shown_cursor(display);
    }
  }
  pause(100ms);
  const unsigned long copy = shown_cursor(display);
  (void)XTestFakeButtonEvent(display, 1, False, CurrentTime);
  (void)XFlush(display);
  const auto end = std::chrono::steady_clock::now() + 5s;
  while (!target.finished && std::chrono::steady_clock::now() < end) {
    pause(10ms);
  }
  (void)XTestFakeMotionEvent(display, -1, start_x, start_y, CurrentTime);
  (void)XFlush(display);
  pause(200ms);
  const unsigned long back = shown_cursor(display);

  // Then
  EXPECT_EQ(target.types,
            (std::vector<std::string>{"text/plain;charset=utf-8", "UTF8_STRING",
                                      "text/plain", "image/png"}));
  EXPECT_GE(target.positions, 1);
  EXPECT_TRUE(target.dropped);
  EXPECT_FALSE(target.left);
  EXPECT_EQ(target.text, "hello");
  EXPECT_TRUE(target.incremental);
  EXPECT_EQ(target.png, big_png());
  ASSERT_NE(before, 0U);
  EXPECT_NE(no_drop, before);
  EXPECT_NE(copy, before);
  EXPECT_NE(copy, no_drop);
  EXPECT_NE(back, copy);
  EXPECT_NE(back, no_drop);
}

TEST(SdlX11DragSourceTest, ADragImageUnderThePointerIsNoTarget) {
  // What is tested: An application on the SDL platform with SDL's X11
  // driver and a window "Drags" whose view drags "hello" and a PNG with
  // the whole view as the drag image, so that the image lies under the
  // pointer; the test, as another program, has an XDND target window at
  // (600, 200) of the screen. Through XTest the mouse is pressed in the
  // view, moved in steps onto the target and released there.
  // Success criteria: The target gets the drop and "hello"; afterwards the
  // application still runs its main thread. Skipped without an X server
  // or XTest.
  // Why it matters: SDL makes all its windows XdndAware, the drag image
  // too. When the drag left the application the image under the pointer
  // was taken for the target and closed right then; the next message to
  // it failed with BadWindow, and Xlib's handler ended the program
  // (Beezer, dragging a file from one window to another program).
  //
  // Given
  Display* display = open_display();
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  int event = 0;
  int error = 0;
  int major = 0;
  int minor = 0;
  if (XTestQueryExtension(display, &event, &error, &major, &minor) == 0) {
    XCloseDisplay(display);
    GTEST_SKIP() << "no XTest";
  }
  DropTarget target(display);
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
  auto owned = std::make_unique<DragWindow>(gfx::Rect{0, 0, 200, 120});
  const std::shared_ptr<std::atomic<bool>> drawn = owned->drawn();
  owned->show();
  (void)Looper::run(std::move(owned));
  const ::Window window = window_of(app, "Drags");
  ASSERT_NE(window, 0U);
  ASSERT_TRUE(wait_until_shown(display, window, *drawn));
  int start_x = 0;
  int start_y = 0;
  ::Window child = 0;
  (void)XTranslateCoordinates(display, window, DefaultRootWindow(display), 50,
                              40, &start_x, &start_y, &child);
  const auto pause = [&target](std::chrono::milliseconds time) {
    const auto end = std::chrono::steady_clock::now() + time;
    while (std::chrono::steady_clock::now() < end) {
      target.pump();
      std::this_thread::sleep_for(5ms);
    }
  };

  // When
  (void)XTestFakeMotionEvent(display, -1, start_x, start_y, CurrentTime);
  (void)XFlush(display);
  pause(100ms);
  (void)XTestFakeButtonEvent(display, 1, True, CurrentTime);
  (void)XFlush(display);
  pause(100ms);
  for (int step = 1; step <= 20; step++) {
    (void)XTestFakeMotionEvent(
        display, -1, start_x + (((700 - start_x) * step) / 20),
        start_y + (((270 - start_y) * step) / 20), CurrentTime);
    (void)XFlush(display);
    pause(40ms);
  }
  pause(100ms);
  (void)XTestFakeButtonEvent(display, 1, False, CurrentTime);
  (void)XFlush(display);
  const auto end = std::chrono::steady_clock::now() + 5s;
  while (!target.finished && std::chrono::steady_clock::now() < end) {
    pause(10ms);
  }
  const int running = app.on_main([] { return 1; });

  // Then
  EXPECT_TRUE(target.dropped);
  EXPECT_EQ(target.text, "hello");
  EXPECT_EQ(running, 1);
}

TEST(SdlX11DragSourceTest, AnXdndAwareOfBytesTakesNoDrags) {
  // What is tested: An application on the SDL platform with SDL's X11
  // driver and a window "Drags" whose view drags "hello" and a PNG when
  // pressed; the test, as another program, has a window at (600, 200) of
  // the screen whose XdndAware has the type ATOM but format 8 (the version
  // 5 as a byte). Through XTest the mouse is pressed in the view, moved in
  // steps onto that window and released there.
  // Success criteria: The drag runs (its window owns the selection
  // XdndSelection) and the pointer ends on the test's window, which hears no
  // XdndEnter, no XdndPosition and no XdndDrop. Skipped without an X server or
  // XTest. Why it matters: Xlib gives data of format 8 as bytes; read as an
  // atom, the version was read past the end of the data, and a window
  // with a malformed XdndAware was taken for a drop target with a garbage
  // version.
  //
  // Given
  Display* display = open_display();
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  int event = 0;
  int error = 0;
  int major = 0;
  int minor = 0;
  if (XTestQueryExtension(display, &event, &error, &major, &minor) == 0) {
    XCloseDisplay(display);
    GTEST_SKIP() << "no XTest";
  }
  DropTarget target(display, 8);
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
  auto owned = std::make_unique<DragWindow>();
  const std::shared_ptr<std::atomic<bool>> drawn = owned->drawn();
  owned->show();
  (void)Looper::run(std::move(owned));
  const ::Window window = window_of(app, "Drags");
  ASSERT_NE(window, 0U);
  ASSERT_TRUE(wait_until_shown(display, window, *drawn));
  int start_x = 0;
  int start_y = 0;
  ::Window child = 0;
  (void)XTranslateCoordinates(display, window, DefaultRootWindow(display), 50,
                              40, &start_x, &start_y, &child);
  const auto pause = [&target](std::chrono::milliseconds time) {
    const auto end = std::chrono::steady_clock::now() + time;
    while (std::chrono::steady_clock::now() < end) {
      target.pump();
      std::this_thread::sleep_for(5ms);
    }
  };

  // When
  (void)XTestFakeMotionEvent(display, -1, start_x, start_y, CurrentTime);
  (void)XFlush(display);
  pause(100ms);
  (void)XTestFakeButtonEvent(display, 1, True, CurrentTime);
  (void)XFlush(display);
  pause(100ms);
  for (int step = 1; step <= 20; step++) {
    (void)XTestFakeMotionEvent(
        display, -1, start_x + (((700 - start_x) * step) / 20),
        start_y + (((270 - start_y) * step) / 20), CurrentTime);
    (void)XFlush(display);
    pause(40ms);
  }
  pause(100ms);
  const ::Window dragging =
      XGetSelectionOwner(display, XInternAtom(display, "XdndSelection", False));
  ::Window root = 0;
  int root_x = 0;
  int root_y = 0;
  int x = 0;
  int y = 0;
  unsigned int buttons = 0;
  (void)XQueryPointer(display, DefaultRootWindow(display), &root, &child,
                      &root_x, &root_y, &x, &y, &buttons);
  (void)XTestFakeButtonEvent(display, 1, False, CurrentTime);
  (void)XFlush(display);
  pause(500ms);

  // Then
  EXPECT_EQ(dragging, window);
  EXPECT_EQ(root_x, 700);
  EXPECT_EQ(root_y, 270);
  EXPECT_TRUE(target.types.empty());
  EXPECT_EQ(target.positions, 0);
  EXPECT_FALSE(target.dropped);
}

}  // namespace
