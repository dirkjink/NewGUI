/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Drags whose other program stops answering (give_up_silent_peers()): the
// test puts a drop and a drag into the state where they wait, and says how late
// it is, instead of waiting for minutes. Needs an X server (Xvfb in the CI);
// without one it is skipped.

#include "sdl3/running_app.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/messenger.hpp>
#include <libngui/window.hpp>

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <thread>
#include <utility>

// after NewGUI's headers: Xlib defines Bool, Status, None and others as
// macros
#include <X11/X.h>
#include <X11/Xlib.h>

// after NewGUI's other headers, as they include Xlib's
#include "sdl3/x11_peer.hpp"
#include <libngui/platform/sdl3/linux/private/x11_drag_drop_state.hpp>
#include <libngui/platform/sdl3/linux/private/xlib.hpp>

namespace {

using namespace ngui;
using namespace ngui::platform::details;
using namespace ngui::test;
using ngui::test::x11_drag_drop::open_display;
using ngui::test::x11_drag_drop::window_of;
using namespace std::chrono_literals;

TEST(SdlX11SilentPeersTest, ADropOrDragNobodyAnswersEnds) {
  // What is tested: give_up_silent_peers() on SDL's X11 driver for a drop on
  // a window whose source was asked for its data, for a drag out of it that
  // was released over a target that has not answered, and for one whose
  // target took the drop: each at the end of its time and one millisecond
  // later.
  // Success criteria: At the end of the time each still waits (true). Later
  // the drop has nothing pending any more and the source gets XdndFinished;
  // the released drag ends after 30 s, the dropped one only after 300 s, as
  // the target may ask its user first. Skipped without an X server.
  // Why it matters: A program that hangs kept the drag and its data for good:
  // the window took no other drag out until the application ended.
  //
  // Given
  Display* display = open_display();
  if (display == nullptr) {
    GTEST_SKIP() << "no X server";
  }
  const ::Window peer = XCreateSimpleWindow(display, DefaultRootWindow(display),
                                            0, 0, 10, 10, 0, 0, 0);
  XSync(display, False);
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  RunningApp app;
  if (app.platform() == nullptr) {
    XCloseDisplay(display);
    GTEST_SKIP() << "no X11 video";
  }
  auto owned = std::make_unique<ngui::Window>(gfx::Rect{100, 100, 300, 200},
                                              "Silent", WindowLook::titled);
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  const ::Window ours = window_of(app, "Silent");
  ASSERT_NE(ours, 0U);
  struct Seen {
    bool waits = false;
    bool waits_later = true;
    bool there = false;
    bool there_later = true;
  };
  constexpr Uint64 begin = 1'000'000;

  // When
  const Seen drop = app.on_main([&] {
    const Xlib& x = *load_xlib();
    Target& target = drop_targets().at(ours);
    target.source = peer;
    target.pending.emplace_back(target.atoms.selection, "text/plain");
    target.heard = begin;
    Seen seen;
    seen.waits = give_up_silent_peers(x, begin + peer_silence);
    seen.there = !target.pending.empty();
    seen.waits_later = give_up_silent_peers(x, begin + peer_silence + 1);
    seen.there_later = !target.pending.empty() || target.source != 0;
    return seen;
  });
  const auto drag_of = [&](bool dropped, Uint64 time) {
    return app.on_main([&] {
      const Xlib& x = *load_xlib();
      const Target& target = drop_targets().at(ours);
      Drag& drag = running_drag().emplace(target.display, ours, target.atoms);
      drag.released = true;
      drag.waiting = !dropped;
      drag.dropped = dropped;
      drag.heard = begin;
      Seen seen;
      seen.waits = give_up_silent_peers(x, begin + time);
      seen.there = running_drag().has_value();
      seen.waits_later = give_up_silent_peers(x, begin + time + 1);
      seen.there_later = running_drag().has_value();
      return seen;
    });
  };
  const Seen released = drag_of(false, peer_silence);
  const Seen dropped = drag_of(true, drop_silence);
  const Atom finished = XInternAtom(display, "XdndFinished", False);
  bool told = false;
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (!told && std::chrono::steady_clock::now() < deadline) {
    while (XPending(display) > 0) {
      XEvent event{};
      XNextEvent(display, &event);
      // NOLINTNEXTLINE(cppcoreguidelines-pro-type-union-access): Xlib's
      told = told || (event.type == ClientMessage &&
                      event.xclient.message_type == finished);
    }
    std::this_thread::sleep_for(10ms);
  }
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());
  XDestroyWindow(display, peer);
  XCloseDisplay(display);

  // Then
  EXPECT_TRUE(told);
  for (const Seen& seen : {drop, released, dropped}) {
    EXPECT_TRUE(seen.waits);
    EXPECT_TRUE(seen.there);
    EXPECT_FALSE(seen.waits_later);
    EXPECT_FALSE(seen.there_later);
  }
}

}  // namespace
