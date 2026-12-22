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

// after NewGUI's other headers, as it includes Xlib's
#include "x11_peer.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace ngui::test::x11_drag_drop;
using namespace std::chrono_literals;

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

  // Waits until the target asked for data, and leaves the request to the next
  // wait_for(); false after 5 s.
  bool wait_for_request() {
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (std::chrono::steady_clock::now() < deadline) {
      XEvent event;
      if (XCheckTypedEvent(display_, SelectionRequest, &event) != 0) {
        (void)XPutBackEvent(display_, &event);
        return true;
      }
      std::this_thread::sleep_for(5ms);
    }
    return false;
  }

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
  Display* display = open_display();
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  Source source(display);
  // before the application, whose window writes them until it ended
  std::mutex lock;
  Message dropped;
  std::atomic<bool> done = false;
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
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
  // before the application, whose window writes them until it ended
  std::mutex lock;
  Message dropped;
  std::atomic<bool> done = false;
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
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
  // before the application, whose window writes them until it ended
  std::mutex lock;
  Message dropped;
  std::atomic<bool> done = false;
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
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
  // before the application, whose window writes them until it ended
  std::mutex lock;
  Message dropped;
  std::atomic<bool> done = false;
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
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
    {
      const std::scoped_lock guard(lock);
      dropped = Message();
      done = false;
    }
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
  // before the application, whose window writes them until it ended
  std::mutex lock;
  Message dropped;
  std::atomic<bool> done = false;
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    XCloseDisplay(display);
    GTEST_SKIP() << "no X11 video";
  }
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
  // before the application, whose window writes them until it ended
  std::mutex lock;
  Message dropped;
  std::atomic<bool> done = false;
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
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
  // before the application, whose window writes them until it ended
  std::mutex lock;
  Message dropped;
  std::atomic<bool> done = false;
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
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

TEST(SdlX11DragDropTest, ALateAnswerIsNoDataOfTheNextDrop) {
  // What is tested: An application on the SDL platform with SDL's X11
  // driver and a window "Drops" with a view; the test, as another program,
  // drops image/png on it and does not answer the request for the data.
  // Then, as a second program, it drops image/png with other data. Before
  // the second program answers, the first one does, in turn with a few
  // bytes, with 1 MiB in pieces of 64 KiB (INCR) and with a refusal.
  // Success criteria: Each time the view gets the second program's data,
  // and the first program's transfer in pieces comes to its end. Skipped
  // without an X server.
  // Why it matters: The late answer was taken for the data asked for now,
  // so the view got another drop's bytes, or nothing after a refusal
  // (finding 6 of the defect analysis of 2026-12-21, 19-00-10).
  //
  // Given
  Display* probe = open_display();
  if (probe == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  // before the application, whose window writes them until it ended
  std::mutex lock;
  Message dropped;
  std::atomic<bool> done = false;
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    XCloseDisplay(probe);
    GTEST_SKIP() << "no X11 video";
  }
  auto owned = std::make_unique<DropWindow>(lock, dropped, done);
  owned->show();
  (void)Looper::run(std::move(owned));
  const ::Window target = window_of(app, "Drops");
  ASSERT_NE(target, 0U);
  int root_x = 0;
  int root_y = 0;
  ::Window child = 0;
  (void)XTranslateCoordinates(probe, target, DefaultRootWindow(probe), 50, 40,
                              &root_x, &root_y, &child);
  XCloseDisplay(probe);
  const long where = (static_cast<long>(root_x) << 16) | root_y;
  const auto drop = [&](Source& source, long time) {
    const auto nothing = [](const std::string&) { return std::string(); };
    source.enter(target, {source.intern("image/png")});
    source.send(target, "XdndPosition", 0, where, CurrentTime,
                static_cast<long>(source.intern("XdndActionCopy")));
    XClientMessageEvent status{};
    const bool answered = source.wait_for("XdndStatus", nothing, &status);
    source.send(target, "XdndDrop", 0, time, 0, 0);
    return answered;
  };

  for (const std::string& late :
       {std::string("late"), big_png(), std::string()}) {
    SCOPED_TRACE(late.size());
    done = false;
    Source slow(open_display());
    Source source(open_display());

    // When
    const bool first_answered = drop(slow, 1000);
    // the request reaches the first program before the second one drops
    const bool asked = slow.wait_for_request();
    const bool second_answered = drop(source, 2000);
    const bool asked_again = source.wait_for_request();
    XClientMessageEvent finished{};
    const bool first_ended = slow.wait_for(
        "XdndFinished", [&](const std::string&) { return late; }, &finished,
        1s);
    const bool transferring = slow.transferring();
    const bool ended = source.wait_for(
        "XdndFinished", [](const std::string&) { return std::string("new"); },
        &finished);
    const auto wait_end = std::chrono::steady_clock::now() + 5s;
    while (!done && std::chrono::steady_clock::now() < wait_end) {
      std::this_thread::sleep_for(10ms);
    }

    // Then
    ASSERT_TRUE(first_answered);
    ASSERT_TRUE(asked);
    ASSERT_TRUE(second_answered);
    ASSERT_TRUE(asked_again);
    EXPECT_FALSE(first_ended);
    EXPECT_FALSE(transferring);
    EXPECT_TRUE(ended);
    ASSERT_TRUE(done);
    const std::scoped_lock guard(lock);
    const auto data = dropped.find_data("image/png", TypeCode::mime);
    ASSERT_TRUE(data.has_value());
    EXPECT_EQ(std::string_view(ngui::test::byte_pointer<char>(data->data()),
                               data->size()),
              "new");
  }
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
  // before the application, whose window writes them until it ended
  std::mutex lock;
  Message dropped;
  std::atomic<bool> done = false;
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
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
  EXPECT_FALSE(dropped.has_data("text/plain", TypeCode::mime));
}

}  // namespace
