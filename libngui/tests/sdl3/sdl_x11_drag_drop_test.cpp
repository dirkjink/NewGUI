/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Drag & drop with other programs on X11: the test is the other
// program on a connection of its own. As an XDND source it drops on a
// window of SDL's X11 driver as file managers and browsers do; as an XDND
// target it takes a drag out of a NewGUI window, with the mouse moved and
// pressed through XTest as a user would. Needs an X server (Xvfb in the
// CI); without one the tests are skipped.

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

namespace {

// A client message of format 32, as XDND sends them, with \a values as its
// data. Xlib's data is a C union of bytes, shorts and longs.
XEvent client_message(Display* display, ::Window window, Atom type,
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
std::span<const long, 5> client_longs(const XClientMessageEvent& message) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access)
  return message.data.l;
}

using namespace ngui;
using namespace ngui::test;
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

// A connection to the X server, nullptr without one; with a few tries,
// since the server may be starting over after the clients of the last test
// left.
Display* open_display() {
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
::Window window_of(RunningApp& app, const char* title) {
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
bool wait_until_shown(Display* display, ::Window window,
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

// A "PNG" of 1 MiB: its signature, then bytes counting up (more than
// one piece of INCR either way).
std::string big_png() {
  std::string png = "\x89PNG";
  png.resize(std::size_t{1024} * 1024);
  for (std::size_t i = 4; i < png.size(); i++) {
    png[i] = static_cast<char>(i * 7 % 251);
  }
  return png;
}

// A window "Drops" whose view keeps what is dropped on it.
class DropWindow : public ngui::Window {
 public:
  DropWindow(std::mutex& lock, Message& dropped, std::atomic<bool>& done,
             gfx::Rect frame = {200, 200, 400, 320})
      : ngui::Window(frame, "Drops", WindowLook::titled) {
    class DropView : public View {
     public:
      DropView(std::mutex& lock, Message& dropped, std::atomic<bool>& done,
               std::shared_ptr<std::atomic<bool>> drawn)
          : View(gfx::Rect{0, 0, 200, 120}, "drop", follow_all,
                 ViewFlag::will_draw),
            lock_(lock),
            dropped_(dropped),
            done_(done),
            drawn_(std::move(drawn)) {}

      void draw(look::DrawContext& context) override {
        View::draw(context);
        *drawn_ = true;
      }

      void message_received(Message* message) override {
        if (message->what == msg_simple_data ||
            message->what == msg_mime_data) {
          const std::scoped_lock guard(lock_);
          dropped_ = *message;
          done_ = true;
          return;
        }
        View::message_received(message);
      }

     private:
      std::mutex& lock_;
      Message& dropped_;
      std::atomic<bool>& done_;
      std::shared_ptr<std::atomic<bool>> drawn_;
    };
    add_child(std::make_unique<DropView>(lock, dropped, done, drawn_));
  }

  // Set once the view has drawn; it outlives the window.
  [[nodiscard]] std::shared_ptr<std::atomic<bool>> drawn() const {
    return drawn_;
  }

 private:
  std::shared_ptr<std::atomic<bool>> drawn_ =
      std::make_shared<std::atomic<bool>>(false);
};

// An XDND source (version 5) on a connection of its own; data larger than
// \a piece goes in pieces of that size (INCR), except of the types it is
// told to give in one piece (give_whole()).
class Source {
 public:
  explicit Source(Display* display, std::size_t piece = std::size_t{64} * 1024)
      : display_(display),
        window_(XCreateSimpleWindow(display, DefaultRootWindow(display), 0, 0,
                                    10, 10, 0, 0, 0)),
        selection_(intern("XdndSelection")),
        piece_(piece) {}

  ~Source() {
    XDestroyWindow(display_, window_);
    XCloseDisplay(display_);
  }
  Source(const Source&) = delete;
  Source& operator=(const Source&) = delete;
  Source(Source&&) = delete;
  Source& operator=(Source&&) = delete;

  Atom intern(const char* name) const {
    return XInternAtom(display_, name, False);
  }

  void send(::Window target, const char* type, long l1, long l2, long l3,
            long l4) {
    XEvent event = client_message(display_, target, intern(type),
                                  {static_cast<long>(window_), l1, l2, l3, l4});
    (void)XSendEvent(display_, target, False, NoEventMask, &event);
    (void)XFlush(display_);
  }

  // Offers \a types, more than three: in XdndTypeList; with a \a format
  // of 8 their bytes, as a malformed source might.
  void enter(::Window target, const std::vector<Atom>& types, int format = 32) {
    (void)XSetSelectionOwner(display_, selection_, window_, CurrentTime);
    const std::size_t count =
        format == 8 ? types.size() * sizeof(Atom) : types.size();
    (void)XChangeProperty(display_, window_, intern("XdndTypeList"), XA_ATOM,
                          format, PropModeReplace,
                          ngui::test::property_data(types.data()),
                          static_cast<int>(count));
    send(target, "XdndEnter", (5L << 24) | 1, 0, 0, 0);
  }

  // Offers up to three \a types in XdndEnter itself, without a type list.
  void enter_inline(::Window target, const std::array<Atom, 3>& types) {
    (void)XSetSelectionOwner(display_, selection_, window_, CurrentTime);
    send(target, "XdndEnter", 5L << 24, static_cast<long>(types[0]),
         static_cast<long>(types[1]), static_cast<long>(types[2]));
  }

  // The next client message of \a type, serving requests for the data
  // (\a serve: the bytes of a type) meanwhile; false after \a timeout.
  template <typename Serve>
  bool wait_for(const char* type, Serve serve, XClientMessageEvent* message,
                std::chrono::milliseconds timeout = 5s) {
    const Atom wanted = intern(type);
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
      if (XPending(display_) == 0) {
        std::this_thread::sleep_for(5ms);
        continue;
      }
      XEvent event;
      XNextEvent(display_, &event);
      if (event.type == ClientMessage && event.xclient.message_type == wanted) {
        *message = event.xclient;
        return true;
      }
      if (event.type == PropertyNotify &&
          event.xproperty.state == PropertyDelete && transfer_.has_value() &&
          event.xproperty.window == transfer_->requestor &&
          event.xproperty.atom == transfer_->property) {
        send_next_piece(*transfer_);
        continue;
      }
      if (event.type != SelectionRequest) {
        continue;
      }
      answer_request(event.xselectionrequest, serve);
    }
    return false;
  }

  [[nodiscard]] Display* connection() const { return display_; }

  // The data of \a type in one piece, whatever its size.
  void give_whole(const std::string& type) { whole_.push_back(type); }

  // Sends no more than \a count pieces of data in pieces (INCR), then stops
  // in the middle, as a source that crashed or hangs.
  void stop_after_pieces(std::size_t count) { pieces_left_ = count; }

  // Whether data in pieces still waits for the target to take a piece.
  [[nodiscard]] bool transferring() const { return transfer_.has_value(); }

 private:
  struct Transfer {
    ::Window requestor;
    Atom property;
    Atom type;
    std::string data;
    std::size_t offset;
  };

  // Sends the next piece of \a transfer, the data in pieces (INCR), after
  // the target deleted the last one, unless the source stopped.
  void send_next_piece(Transfer& transfer) {
    // stopped: no more pieces, as from a source that hangs
    if (pieces_left_.has_value() && *pieces_left_ == 0) {
      return;
    }
    if (pieces_left_.has_value()) {
      --*pieces_left_;
    }
    // the next piece of data in pieces (INCR), empty at the end
    const std::size_t size =
        std::min(piece_, transfer.data.size() - transfer.offset);
    (void)XChangeProperty(
        display_, transfer.requestor, transfer.property, transfer.type, 8,
        PropModeReplace,
        ngui::test::byte_pointer<unsigned char>(
            std::span(transfer.data).subspan(transfer.offset).data()),
        static_cast<int>(size));
    (void)XFlush(display_);
    transfer.offset += size;
    if (size == 0) {
      transfer_.reset();
    }
  }

  // Answers a request for the data (\a serve: the bytes of a type): in one
  // piece, in pieces (INCR) or none.
  template <typename Serve>
  void answer_request(const XSelectionRequestEvent& request, Serve& serve) {
    XEvent reply{};
    reply.xselection.type = SelectionNotify;
    reply.xselection.display = display_;
    reply.xselection.requestor = request.requestor;
    reply.xselection.selection = request.selection;
    reply.xselection.target = request.target;
    reply.xselection.time = request.time;
    reply.xselection.property = None;
    char* name = XGetAtomName(display_, request.target);
    const std::string type(name);
    XFree(name);
    const std::string data = serve(type);
    const bool whole = std::ranges::find(whole_, type) != whole_.end();
    if (whole && data.size() > piece_) {
      // in one piece, appended in requests of the piece's size
      for (std::size_t offset = 0; offset < data.size(); offset += piece_) {
        const std::size_t size = std::min(piece_, data.size() - offset);
        (void)XChangeProperty(display_, request.requestor, request.property,
                              request.target, 8,
                              offset == 0 ? PropModeReplace : PropModeAppend,
                              ngui::test::byte_pointer<unsigned char>(
                                  std::span(data).subspan(offset).data()),
                              static_cast<int>(size));
      }
      reply.xselection.property = request.property;
    } else if (data.size() > piece_) {
      // in pieces: INCR with the size; each deletion asks for the next
      const long size = static_cast<long>(data.size());
      (void)XSelectInput(display_, request.requestor, PropertyChangeMask);
      (void)XChangeProperty(display_, request.requestor, request.property,
                            intern("INCR"), 32, PropModeReplace,
                            ngui::test::property_data(&size), 1);
      transfer_ = Transfer{.requestor = request.requestor,
                           .property = request.property,
                           .type = request.target,
                           .data = data,
                           .offset = 0};
      reply.xselection.property = request.property;
    } else if (!data.empty()) {
      (void)XChangeProperty(
          display_, request.requestor, request.property, request.target, 8,
          PropModeReplace, ngui::test::byte_pointer<unsigned char>(data.data()),
          static_cast<int>(data.size()));
      reply.xselection.property = request.property;
    }
    (void)XSendEvent(display_, request.requestor, False, NoEventMask, &reply);
    (void)XFlush(display_);
  }

  Display* display_;
  ::Window window_;
  Atom selection_;
  std::size_t piece_;
  std::vector<std::string> whole_;
  std::optional<Transfer> transfer_;
  std::optional<std::size_t> pieces_left_;
};

TEST(SdlX11DragDropTest, AWindowTakesDropsWithAllTheirData) {
  // What is tested: An application on the SDL platform with SDL's X11
  // driver and a window "Drops" with a view; the test, as another
  // program, drags onto it with XDND: four types (text/uri-list with
  // file:///tmp/a%20b.txt, UTF8_STRING "hi", text/plain "latin" and
  // image/png of 1 MiB) in XdndTypeList, a position at (50, 40) of the
  // window, the drop, and the data on request: the PNG in pieces of 64
  // KiB (INCR).
  // Success criteria: The window answers the position with XdndStatus
  // (accepted) and the drop with XdndFinished (accepted, copy); the view
  // gets msg_simple_data, was_dropped(), with the path "/tmp/a b.txt",
  // text/plain "hi" (UTF-8 before the other text) and all of the PNG's
  // bytes as image/png. Skipped without an X server.
  // Why it matters: SDL takes only files and text on X11; NewGUI's
  // windows must get images and other data from other programs too,
  // in the protocol file managers and browsers speak.
  //
  // Given
  Display* display = XOpenDisplay(nullptr);
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  Source source(display);
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
  std::mutex lock;
  Message dropped;
  std::atomic<bool> done = false;
  auto owned = std::make_unique<DropWindow>(lock, dropped, done);
  owned->show();
  (void)Looper::run(std::move(owned));
  ::Window target = 0;
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (target == 0 && std::chrono::steady_clock::now() < deadline) {
    target = app.on_main([] {
      ::Window found = 0;
      for (SDL_Window* sdl_window : sdl_windows()) {
        const char* title = SDL_GetWindowTitle(sdl_window);
        if (title != nullptr && std::strcmp(title, "Drops") == 0 &&
            (SDL_GetWindowFlags(sdl_window) & SDL_WINDOW_HIDDEN) == 0) {
          found = static_cast<::Window>(
              SDL_GetNumberProperty(SDL_GetWindowProperties(sdl_window),
                                    SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
        }
      }
      return found;
    });
    if (target == 0) {
      std::this_thread::sleep_for(20ms);
    }
  }
  ASSERT_NE(target, 0U);
  const auto serve = [](const std::string& type) -> std::string {
    if (type == "text/uri-list") {
      return "file:///tmp/a%20b.txt\r\n";
    }
    if (type == "UTF8_STRING") {
      return "hi";
    }
    if (type == "text/plain") {
      return "latin";
    }
    if (type == "image/png") {
      return big_png();
    }
    return {};
  };

  // When
  source.enter(target,
               {source.intern("text/uri-list"), source.intern("text/plain"),
                source.intern("UTF8_STRING"), source.intern("image/png")});
  int root_x = 0;
  int root_y = 0;
  ::Window child = 0;
  (void)XTranslateCoordinates(display, target, DefaultRootWindow(display), 50,
                              40, &root_x, &root_y, &child);
  source.send(target, "XdndPosition", 0,
              (static_cast<long>(root_x) << 16) | root_y, CurrentTime,
              static_cast<long>(source.intern("XdndActionCopy")));
  XClientMessageEvent status{};
  const bool answered = source.wait_for("XdndStatus", serve, &status);
  source.send(target, "XdndDrop", 0, CurrentTime, 0, 0);
  XClientMessageEvent finished{};
  const bool ended = source.wait_for("XdndFinished", serve, &finished);
  const auto wait_end = std::chrono::steady_clock::now() + 5s;
  while (!done && std::chrono::steady_clock::now() < wait_end) {
    std::this_thread::sleep_for(10ms);
  }

  // Then
  ASSERT_TRUE(answered);
  EXPECT_EQ(client_longs(status)[1] & 1, 1);
  ASSERT_TRUE(ended);
  EXPECT_EQ(client_longs(finished)[1] & 1, 1);
  EXPECT_EQ(static_cast<Atom>(client_longs(finished)[2]),
            source.intern("XdndActionCopy"));
  ASSERT_TRUE(done);
  const std::scoped_lock guard(lock);
  EXPECT_EQ(dropped.what, msg_simple_data);
  EXPECT_TRUE(dropped.was_dropped());
  EXPECT_EQ(dropped.get_string("paths", ""), "/tmp/a b.txt");
  const auto text = dropped.find_data("text/plain", TypeCode::mime);
  ASSERT_TRUE(text.has_value());
  EXPECT_EQ(std::string_view(ngui::test::byte_pointer<char>(text->data()),
                             text->size()),
            "hi");
  const auto png = dropped.find_data("image/png", TypeCode::mime);
  ASSERT_TRUE(png.has_value());
  EXPECT_EQ(std::string_view(ngui::test::byte_pointer<char>(png->data()),
                             png->size()),
            big_png());
}

TEST(SdlX11DragDropTest, ALeaveRightAfterTheDropKeepsTheDrop) {
  // What is tested: An application on the SDL platform with SDL's X11
  // driver and a window "Drops" with a view; the test, as another
  // program, drags text/uri-list with file:///tmp/a.zip onto it as
  // Mutter does for Wayland programs, with the position, the drop, and
  // right after the drop XdndLeave, before it serves the request for the
  // data.
  // Success criteria: The window answers the drop with XdndFinished
  // (accepted); the view gets msg_simple_data with the path "/tmp/a.zip".
  // Skipped without an X server.
  // Why it matters: Under GNOME, programs of SDL's X11 driver get drags
  // from Wayland programs (Nautilus) through Mutter, which ends its grab
  // on the release and so leaves the window just after the drop; the
  // window ended the drop on that leave, threw the data away as it came,
  // and nothing dropped from the file manager arrived.
  //
  // Given
  Display* display = open_display();
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  Source source(display);
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
  std::mutex lock;
  Message dropped;
  std::atomic<bool> done = false;
  auto owned = std::make_unique<DropWindow>(lock, dropped, done);
  owned->show();
  (void)Looper::run(std::move(owned));
  const ::Window target = window_of(app, "Drops");
  ASSERT_NE(target, 0U);
  const auto serve = [](const std::string& type) -> std::string {
    return type == "text/uri-list" ? "file:///tmp/a.zip\r\n" : "";
  };

  // When
  source.enter(target, {source.intern("text/uri-list")});
  int root_x = 0;
  int root_y = 0;
  ::Window child = 0;
  (void)XTranslateCoordinates(display, target, DefaultRootWindow(display), 50,
                              40, &root_x, &root_y, &child);
  source.send(target, "XdndPosition", 0,
              (static_cast<long>(root_x) << 16) | root_y, CurrentTime,
              static_cast<long>(source.intern("XdndActionCopy")));
  XClientMessageEvent status{};
  const bool answered = source.wait_for("XdndStatus", serve, &status);
  source.send(target, "XdndDrop", 0, CurrentTime, 0, 0);
  source.send(target, "XdndLeave", 0, 0, 0, 0);
  XClientMessageEvent finished{};
  const bool ended = source.wait_for("XdndFinished", serve, &finished);
  const auto wait_end = std::chrono::steady_clock::now() + 5s;
  while (!done && std::chrono::steady_clock::now() < wait_end) {
    std::this_thread::sleep_for(10ms);
  }

  // Then
  ASSERT_TRUE(answered);
  ASSERT_TRUE(ended);
  EXPECT_EQ(client_longs(finished)[1] & 1, 1);
  ASSERT_TRUE(done);
  const std::scoped_lock guard(lock);
  EXPECT_EQ(dropped.what, msg_simple_data);
  EXPECT_EQ(dropped.get_string("paths", ""), "/tmp/a.zip");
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

TEST(SdlX11DragDropTest, DragsGoToOtherPrograms) {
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
  Display* display = XOpenDisplay(nullptr);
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

TEST(SdlX11DragDropTest, ADragImageUnderThePointerIsNoTarget) {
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

TEST(SdlX11DragDropTest, ATypeListOfBytesOffersNothing) {
  // What is tested: An application on the SDL platform with SDL's X11
  // driver and a window "Drops" with a view; the test, as another
  // program, drags onto it with XDND, its XdndTypeList of type ATOM but
  // in format 8: the bytes of the atom UTF8_STRING. On request it would
  // give "hi" as UTF8_STRING.
  // Success criteria: The window answers the drop with XdndFinished, not
  // accepted, and asks for no data. Skipped without an X server.
  // Why it matters: Xlib gives data of format 8 as bytes; read as an array
  // of atoms the list was read far past its end, garbage taken for types
  // (possibly an X error that ends the program).
  //
  // Given
  Display* display = open_display();
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  Source source(display);
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
  std::mutex lock;
  Message dropped;
  std::atomic<bool> done = false;
  auto owned = std::make_unique<DropWindow>(lock, dropped, done);
  owned->show();
  (void)Looper::run(std::move(owned));
  const ::Window target = window_of(app, "Drops");
  ASSERT_NE(target, 0U);
  int requests = 0;
  const auto serve = [&requests](const std::string& type) -> std::string {
    requests++;
    return type == "UTF8_STRING" ? "hi" : "";
  };

  // When
  source.enter(target, {source.intern("UTF8_STRING")}, 8);
  int root_x = 0;
  int root_y = 0;
  ::Window child = 0;
  (void)XTranslateCoordinates(display, target, DefaultRootWindow(display), 50,
                              40, &root_x, &root_y, &child);
  source.send(target, "XdndPosition", 0,
              (static_cast<long>(root_x) << 16) | root_y, CurrentTime,
              static_cast<long>(source.intern("XdndActionCopy")));
  XClientMessageEvent status{};
  const bool answered = source.wait_for("XdndStatus", serve, &status);
  source.send(target, "XdndDrop", 0, CurrentTime, 0, 0);
  XClientMessageEvent finished{};
  const bool ended = source.wait_for("XdndFinished", serve, &finished);

  // Then
  ASSERT_TRUE(answered);
  ASSERT_TRUE(ended);
  EXPECT_EQ(client_longs(finished)[1] & 1, 0);
  EXPECT_EQ(requests, 0);
}

TEST(SdlX11DragDropTest, ATypeThatIsNoAtomIsLeftOutOfTheDrop) {
  // What is tested: An application on the SDL platform with SDL's X11
  // driver and a window "Drops" with a view; the test, as another
  // program, drags onto it with XDND twice: first with an XdndTypeList of
  // a number that is no atom of the server and UTF8_STRING, then with the
  // same two types in XdndEnter itself. On request it gives "hi" as
  // UTF8_STRING.
  // Success criteria: Both drops are answered with XdndFinished (accepted)
  // and the view gets text/plain "hi" each time; the application goes on.
  // Skipped without an X server.
  // Why it matters: The types of a drag are numbers another program
  // sends. Asking the server for the name of one that is no atom gives
  // the X error BadAtom, and Xlib's default handler ends the program over
  // any error, so a faulty program could end every application it
  // dragged over.
  //
  // Given
  Display* display = open_display();
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  Source source(display);
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
  std::mutex lock;
  Message dropped;
  std::atomic<bool> done = false;
  auto owned = std::make_unique<DropWindow>(lock, dropped, done);
  owned->show();
  (void)Looper::run(std::move(owned));
  const ::Window target = window_of(app, "Drops");
  ASSERT_NE(target, 0U);
  const auto serve = [](const std::string& type) -> std::string {
    return type == "UTF8_STRING" ? "hi" : "";
  };
  // far above the atoms a server has interned
  const Atom no_atom = 0x1ffffff0;
  int root_x = 0;
  int root_y = 0;
  ::Window child = 0;
  (void)XTranslateCoordinates(display, target, DefaultRootWindow(display), 50,
                              40, &root_x, &root_y, &child);
  // One drag from the position to the end of the drop; the text the view
  // got, empty if the drop did not end or brought none.
  const auto drop = [&]() -> std::string {
    done = false;
    source.send(target, "XdndPosition", 0,
                (static_cast<long>(root_x) << 16) | root_y, CurrentTime,
                static_cast<long>(source.intern("XdndActionCopy")));
    XClientMessageEvent status{};
    if (!source.wait_for("XdndStatus", serve, &status)) {
      return {};
    }
    source.send(target, "XdndDrop", 0, CurrentTime, 0, 0);
    XClientMessageEvent finished{};
    if (!source.wait_for("XdndFinished", serve, &finished) ||
        (client_longs(finished)[1] & 1) == 0) {
      return {};
    }
    const auto wait_end = std::chrono::steady_clock::now() + 5s;
    while (!done && std::chrono::steady_clock::now() < wait_end) {
      std::this_thread::sleep_for(10ms);
    }
    const std::scoped_lock guard(lock);
    const auto text = dropped.find_data("text/plain", TypeCode::mime);
    return text.has_value()
               ? std::string(ngui::test::byte_pointer<char>(text->data()),
                             text->size())
               : std::string();
  };

  // When
  source.enter(target, {no_atom, source.intern("UTF8_STRING")});
  const std::string listed = drop();
  source.enter_inline(target, {no_atom, source.intern("UTF8_STRING"), None});
  const std::string named = drop();

  // Then
  EXPECT_EQ(listed, "hi");
  EXPECT_EQ(named, "hi");
}

TEST(SdlX11DragDropTest, AnXdndAwareOfBytesTakesNoDrags) {
  // What is tested: An application on the SDL platform with SDL's X11
  // driver and a window "Drags" whose view drags "hello" and a PNG when
  // pressed; the test, as another program, has a window at (600, 200) of
  // the screen whose XdndAware has the type ATOM but format 8 (the version
  // 5 as a byte). Through XTest the mouse is pressed in the view, moved in
  // steps onto that window and released there.
  // Success criteria: The test's window hears no XdndEnter, no
  // XdndPosition and no XdndDrop. Skipped without an X server or XTest.
  // Why it matters: Xlib gives data of format 8 as bytes; read as an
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
  (void)XTestFakeButtonEvent(display, 1, False, CurrentTime);
  (void)XFlush(display);
  pause(500ms);

  // Then
  EXPECT_TRUE(target.types.empty());
  EXPECT_EQ(target.positions, 0);
  EXPECT_FALSE(target.dropped);
}

TEST(SdlX11DragDropTest, ADropOnAnotherWindowKeepsItsEvents) {
  // What is tested: An application on the SDL platform with SDL's X11
  // driver and two windows: "Drags", whose view drags "hello" and a PNG
  // of 1 MiB when pressed, and "Drops" at (600, 200), whose view keeps
  // what is dropped on it. Through XTest the mouse is pressed in the view
  // of "Drags", moved in steps out of it onto "Drops" and released there.
  // The events the X server delivers to the clients of "Drops" (all
  // event masks, XGetWindowAttributes()) before the drag and after the
  // drop.
  // Success criteria: "Drops" gets the drop with all of the PNG (in
  // pieces, INCR, as data larger than 256 KiB goes); afterwards the
  // window's event masks still have every bit they had before. Skipped
  // without an X server or XTest.
  // Why it matters: Data in pieces needs the property changes of the
  // window that asked for it; selecting them replaced SDL's whole event
  // mask of the window, and the end of the transfer cleared it, so a
  // window that took a large drop from another window of the same
  // application got no keys, exposures or focus changes any more and
  // looked frozen.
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
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    XCloseDisplay(display);
    GTEST_SKIP() << "no X11 video";
  }
  std::mutex lock;
  Message dropped;
  std::atomic<bool> done = false;
  auto drops = std::make_unique<DropWindow>(lock, dropped, done,
                                            gfx::Rect{600, 200, 800, 320});
  const std::shared_ptr<std::atomic<bool>> drops_drawn = drops->drawn();
  drops->show();
  (void)Looper::run(std::move(drops));
  auto drags = std::make_unique<DragWindow>();
  const std::shared_ptr<std::atomic<bool>> drags_drawn = drags->drawn();
  drags->show();
  (void)Looper::run(std::move(drags));
  const ::Window drops_window = window_of(app, "Drops");
  const ::Window drags_window = window_of(app, "Drags");
  ASSERT_NE(drops_window, 0U);
  ASSERT_NE(drags_window, 0U);
  ASSERT_TRUE(wait_until_shown(display, drops_window, *drops_drawn));
  ASSERT_TRUE(wait_until_shown(display, drags_window, *drags_drawn));
  XWindowAttributes attributes{};
  ASSERT_NE(XGetWindowAttributes(display, drops_window, &attributes), 0);
  const long before = attributes.all_event_masks;
  int start_x = 0;
  int start_y = 0;
  int end_x = 0;
  int end_y = 0;
  ::Window child = 0;
  (void)XTranslateCoordinates(display, drags_window, DefaultRootWindow(display),
                              50, 40, &start_x, &start_y, &child);
  (void)XTranslateCoordinates(display, drops_window, DefaultRootWindow(display),
                              100, 60, &end_x, &end_y, &child);

  // When
  (void)XTestFakeMotionEvent(display, -1, start_x, start_y, CurrentTime);
  (void)XFlush(display);
  std::this_thread::sleep_for(100ms);
  (void)XTestFakeButtonEvent(display, 1, True, CurrentTime);
  (void)XFlush(display);
  std::this_thread::sleep_for(100ms);
  for (int step = 1; step <= 20; step++) {
    (void)XTestFakeMotionEvent(
        display, -1, start_x + (((end_x - start_x) * step) / 20),
        start_y + (((end_y - start_y) * step) / 20), CurrentTime);
    (void)XFlush(display);
    std::this_thread::sleep_for(40ms);
  }
  std::this_thread::sleep_for(100ms);
  (void)XTestFakeButtonEvent(display, 1, False, CurrentTime);
  (void)XFlush(display);
  const auto end = std::chrono::steady_clock::now() + 5s;
  while (!done && std::chrono::steady_clock::now() < end) {
    std::this_thread::sleep_for(10ms);
  }
  // what the application asked of the X server after the drop got there
  std::this_thread::sleep_for(300ms);
  ASSERT_NE(XGetWindowAttributes(display, drops_window, &attributes), 0);
  const long after = attributes.all_event_masks;
  XCloseDisplay(display);
  if ((after & before) != before) {
    // SDL waits for an event it no longer gets when it hides the window:
    // its events given back, so that the test ends
    app.on_main([drops_window, before] {
      for (SDL_Window* sdl_window : sdl_windows()) {
        const SDL_PropertiesID properties = SDL_GetWindowProperties(sdl_window);
        auto* connection = static_cast<Display*>(SDL_GetPointerProperty(
            properties, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr));
        if (connection != nullptr &&
            std::cmp_equal(
                SDL_GetNumberProperty(properties,
                                      SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0),
                drops_window)) {
          (void)XSelectInput(connection, drops_window, before);
          (void)XFlush(connection);
        }
      }
    });
  }

  // Then
  ASSERT_TRUE(done);
  {
    const std::scoped_lock guard(lock);
    const auto png = dropped.find_data("image/png", TypeCode::mime);
    ASSERT_TRUE(png.has_value());
    EXPECT_EQ(std::string_view(ngui::test::byte_pointer<char>(png->data()),
                               png->size()),
              big_png());
  }
  EXPECT_NE(before, 0);
  EXPECT_EQ(after & before, before);
}

TEST(SdlX11DragDropTest, ADropTakesNoMoreThan64MiBOfAType) {
  // What is tested: An application on the SDL platform with SDL's X11
  // driver and a window "Drops" with a view; the test, as another
  // program, drops on it with XDND three types: image/png of 64 MiB and
  // one byte in pieces of 1 MiB (INCR), application/x-large of the same
  // size in one piece, and UTF8_STRING "hi".
  // Success criteria: The window answers the drop with XdndFinished
  // (accepted, copy) after it took every piece of the PNG, so that the
  // source's transfer ended; the view gets text/plain "hi" but neither
  // image/png nor application/x-large. Skipped without an X server.
  // Why it matters: Data of one type in one piece was taken only up to
  // 64 MiB, in pieces without a limit: another program could make the
  // application allocate what it liked (ADR-008). Data beyond the limit is left
  // out, not cut short, and the source must not be left waiting for the target
  // to take its pieces.
  //
  // Given
  Display* display = open_display();
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  Source source(display, std::size_t{1024} * 1024);
  source.give_whole("application/x-large");
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
  std::mutex lock;
  Message dropped;
  std::atomic<bool> done = false;
  auto owned = std::make_unique<DropWindow>(lock, dropped, done);
  owned->show();
  (void)Looper::run(std::move(owned));
  const ::Window target = window_of(app, "Drops");
  ASSERT_NE(target, 0U);
  const auto serve = [](const std::string& type) -> std::string {
    // one byte more than a drop takes of a type
    if (type == "image/png" || type == "application/x-large") {
      std::string too_large((std::size_t{64} * 1024 * 1024) + 1, 'x');
      return too_large;
    }
    if (type == "UTF8_STRING") {
      return "hi";
    }
    return {};
  };

  // When
  source.enter(
      target, {source.intern("image/png"), source.intern("application/x-large"),
               source.intern("UTF8_STRING")});
  int root_x = 0;
  int root_y = 0;
  ::Window child = 0;
  (void)XTranslateCoordinates(display, target, DefaultRootWindow(display), 50,
                              40, &root_x, &root_y, &child);
  source.send(target, "XdndPosition", 0,
              (static_cast<long>(root_x) << 16) | root_y, CurrentTime,
              static_cast<long>(source.intern("XdndActionCopy")));
  XClientMessageEvent status{};
  const bool answered = source.wait_for("XdndStatus", serve, &status);
  source.send(target, "XdndDrop", 0, CurrentTime, 0, 0);
  XClientMessageEvent finished{};
  const bool ended = source.wait_for("XdndFinished", serve, &finished, 60s);
  const auto wait_end = std::chrono::steady_clock::now() + 5s;
  while (!done && std::chrono::steady_clock::now() < wait_end) {
    std::this_thread::sleep_for(10ms);
  }

  // Then
  ASSERT_TRUE(answered);
  ASSERT_TRUE(ended);
  EXPECT_EQ(client_longs(finished)[1] & 1, 1);
  EXPECT_FALSE(source.transferring());
  ASSERT_TRUE(done);
  const std::scoped_lock guard(lock);
  const auto text = dropped.find_data("text/plain", TypeCode::mime);
  ASSERT_TRUE(text.has_value());
  EXPECT_EQ(std::string_view(ngui::test::byte_pointer<char>(text->data()),
                             text->size()),
            "hi");
  EXPECT_FALSE(dropped.find_data("image/png", TypeCode::mime).has_value());
  EXPECT_FALSE(
      dropped.find_data("application/x-large", TypeCode::mime).has_value());
}

TEST(SdlX11DragDropTest, ADropWhoseSourceStopsKeepsNoLaterDrop) {
  // What is tested: An application on the SDL platform with SDL's X11
  // driver and a window "Drops" with a view; the test, as another
  // program, drops image/png of 1 MiB on it in pieces of 64 KiB (INCR)
  // and stops after two pieces, as a source that crashed or hangs; then,
  // as a second program on a connection of its own, it drags
  // text/uri-list with file:///tmp/b.txt onto the window and drops it.
  // Success criteria: The first drop is not finished; the window answers
  // the second drop with XdndFinished (accepted), and the view gets
  // msg_simple_data with the path "/tmp/b.txt". Skipped without an X server.
  // Why it matters: The window kept the stopped transfer's state: it took
  // the next source's data for a piece of the old transfer, so every later
  // drop arrived empty, and it ignored every later leave, until the window
  // was made anew (finding 19 of the defect analysis of 2026-12-06).
  //
  // Given
  Display* display = open_display();
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  Source stopping(display);
  stopping.stop_after_pieces(2);
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
  std::mutex lock;
  Message dropped;
  std::atomic<bool> done = false;
  auto owned = std::make_unique<DropWindow>(lock, dropped, done);
  owned->show();
  (void)Looper::run(std::move(owned));
  const ::Window target = window_of(app, "Drops");
  ASSERT_NE(target, 0U);
  int root_x = 0;
  int root_y = 0;
  ::Window child = 0;
  (void)XTranslateCoordinates(display, target, DefaultRootWindow(display), 50,
                              40, &root_x, &root_y, &child);
  const long where = (static_cast<long>(root_x) << 16) | root_y;
  const auto serve_png = [](const std::string& type) -> std::string {
    return type == "image/png" ? big_png() : "";
  };
  stopping.enter(target, {stopping.intern("image/png")});
  stopping.send(target, "XdndPosition", 0, where, CurrentTime,
                static_cast<long>(stopping.intern("XdndActionCopy")));
  XClientMessageEvent status{};
  const bool first_answered =
      stopping.wait_for("XdndStatus", serve_png, &status);
  stopping.send(target, "XdndDrop", 0, CurrentTime, 0, 0);
  XClientMessageEvent finished{};
  const bool first_ended =
      stopping.wait_for("XdndFinished", serve_png, &finished, 1s);
  const bool first_stopped = stopping.transferring();
  Display* other = open_display();
  ASSERT_NE(other, nullptr);
  Source source(other);
  const auto serve = [](const std::string& type) -> std::string {
    return type == "text/uri-list" ? "file:///tmp/b.txt\r\n" : "";
  };

  // When
  source.enter(target, {source.intern("text/uri-list")});
  source.send(target, "XdndPosition", 0, where, CurrentTime,
              static_cast<long>(source.intern("XdndActionCopy")));
  const bool answered = source.wait_for("XdndStatus", serve, &status);
  source.send(target, "XdndDrop", 0, CurrentTime, 0, 0);
  const bool ended = source.wait_for("XdndFinished", serve, &finished);
  const auto wait_end = std::chrono::steady_clock::now() + 5s;
  while (!done && std::chrono::steady_clock::now() < wait_end) {
    std::this_thread::sleep_for(10ms);
  }

  // Then
  ASSERT_TRUE(first_answered);
  ASSERT_FALSE(first_ended);
  ASSERT_TRUE(first_stopped);
  ASSERT_TRUE(answered);
  ASSERT_TRUE(ended);
  EXPECT_EQ(client_longs(finished)[1] & 1, 1);
  ASSERT_TRUE(done);
  const std::scoped_lock guard(lock);
  EXPECT_EQ(dropped.what, msg_simple_data);
  EXPECT_EQ(dropped.get_string("paths", ""), "/tmp/b.txt");
}

TEST(SdlX11DragDropTest, ADragThatLeavesDropsNothingAndTheNextOneDrops) {
  // What is tested: An application on the SDL platform with SDL's X11
  // driver and a window "Drops" with a view; the test, as another
  // program, offers text/plain in XdndEnter itself (no type list), moves
  // over the window and leaves without dropping; then offers nothing and
  // text/uri-list in XdndEnter, moves over the window and drops
  // file:///tmp/b.zip.
  // Success criteria: The window answers both positions (XdndStatus);
  // the second drag ends with XdndFinished (accepted) and the view gets
  // msg_simple_data with the path "/tmp/b.zip" and no text of the first
  // drag's type. Skipped without an X server.
  // Why it matters: Most sources name their types in XdndEnter; a drag
  // that only passes over a window must end there without data, and must
  // not leave anything behind for the next drag.
  //
  // Given
  Display* display = open_display();
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  Source source(display);
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
  std::mutex lock;
  Message dropped;
  std::atomic<bool> done = false;
  auto owned = std::make_unique<DropWindow>(lock, dropped, done);
  owned->show();
  (void)Looper::run(std::move(owned));
  const ::Window target = window_of(app, "Drops");
  ASSERT_NE(target, 0U);
  const auto serve = [](const std::string& type) -> std::string {
    return type == "text/uri-list" ? "file:///tmp/b.zip\r\n" : "text";
  };
  int root_x = 0;
  int root_y = 0;
  ::Window child = 0;
  (void)XTranslateCoordinates(display, target, DefaultRootWindow(display), 50,
                              40, &root_x, &root_y, &child);
  const auto move_over = [&] {
    source.send(target, "XdndPosition", 0,
                (static_cast<long>(root_x) << 16) | root_y, CurrentTime,
                static_cast<long>(source.intern("XdndActionCopy")));
  };

  // When
  source.enter_inline(target, {source.intern("text/plain"), 0, 0});
  move_over();
  XClientMessageEvent passing{};
  const bool passed = source.wait_for("XdndStatus", serve, &passing);
  source.send(target, "XdndLeave", 0, 0, 0, 0);
  source.enter_inline(target, {0, source.intern("text/uri-list"), 0});
  move_over();
  XClientMessageEvent status{};
  const bool answered = source.wait_for("XdndStatus", serve, &status);
  source.send(target, "XdndDrop", 0, CurrentTime, 0, 0);
  XClientMessageEvent finished{};
  const bool ended = source.wait_for("XdndFinished", serve, &finished);
  const auto wait_end = std::chrono::steady_clock::now() + 5s;
  while (!done && std::chrono::steady_clock::now() < wait_end) {
    std::this_thread::sleep_for(10ms);
  }

  // Then
  EXPECT_TRUE(passed);
  ASSERT_TRUE(answered);
  ASSERT_TRUE(ended);
  EXPECT_EQ(client_longs(finished)[1] & 1, 1);
  ASSERT_TRUE(done);
  const std::scoped_lock guard(lock);
  EXPECT_EQ(dropped.what, msg_simple_data);
  EXPECT_EQ(dropped.get_string("paths", ""), "/tmp/b.zip");
  EXPECT_FALSE(dropped.has_string("text"));
}

}  // namespace
