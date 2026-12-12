/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Events beyond the view they are for (Haiku's SetEventMask(),
// set_mouse_event_mask() with B_KEYBOARD_EVENTS), the mouse's state
// (get_mouse()), an invalidation later (delayed_invalidate()) and the
// rectangle that follows the mouse (begin_rect_tracking()).

#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/looper.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include "support/pixel_backend.hpp"

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

// What the views of a test heard, "name event x,y".
struct Heard {
  std::mutex lock;
  std::vector<std::string> events;

  void Add(std::string event) {
    std::scoped_lock guard(lock);
    events.push_back(std::move(event));
  }

  std::vector<std::string> Take() {
    std::scoped_lock guard(lock);
    return std::exchange(events, {});
  }
};

std::string At(gfx::Point point) {
  return std::to_string(static_cast<int>(point.x)) + "," +
         std::to_string(static_cast<int>(point.y));
}

// A view that notes its mouse and key events and counts its draw() calls;
// with \a pressKeys it asks for the keys while pressed
// (set_mouse_event_mask(Keyboard)); it ignores all its messages.
class HearingView : public View {
 public:
  HearingView(gfx::Rect frame, const char* name, Heard& heard,
              bool pressKeys = false)
      : View(frame, name, follow_left_top,
             ViewFlag::will_draw | ViewFlag::navigable),
        fHeard(heard),
        fPressKeys(pressKeys) {}

  void mouse_down(gfx::Point where) override {
    fHeard.Add(std::string(name()) + " down " + At(where));
    if (fPressKeys) {
      set_mouse_event_mask(EventMask::keyboard);
    }
  }

  void mouse_up(gfx::Point where) override {
    fHeard.Add(std::string(name()) + " up " + At(where));
  }

  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message*) override {
    fHeard.Add(std::string(name()) +
               (transit == MouseTransit::outside ? " outside " : " moved ") +
               At(where));
  }

  void key_down(std::string_view bytes) override {
    fHeard.Add(std::string(name()) + " key " + std::string(bytes));
  }

  void key_up(std::string_view) override {}

  void draw(look::DrawContext&) override { draws++; }

  void message_received(Message*) override {
    // deliberately nothing: delayed_invalidate() must work all the same
  }

  int draws = 0;

 private:
  Heard& fHeard;
  bool fPressKeys;
};

// The application on the headless platform with a window "Events" of
// 300 × 100: "left" at {0, 0, 100, 100}, "right" at {200, 0, 300, 100},
// "presser" between them (asking for the keys while pressed).
class EventApp {
 public:
  EventApp() : app_("application/x-vnd.ngui-event-mask-test"), fDriver(app_) {
    auto window = std::make_unique<Window>(gfx::Rect{100, 100, 400, 200},
                                           "Events", WindowLook::titled);
    (void)window->use_backend(std::make_unique<PixelBackend>());
    window->add_child(std::make_unique<HearingView>(gfx::Rect{0, 0, 100, 100},
                                                    "left", fHeard));
    window->add_child(std::make_unique<HearingView>(gfx::Rect{100, 0, 200, 100},
                                                    "presser", fHeard, true));
    window->add_child(std::make_unique<HearingView>(gfx::Rect{200, 0, 300, 100},
                                                    "right", fHeard));
    window->show();
    fWindow = *Looper::run(std::move(window));
    (void)fDriver.wait_for_idle();
    fDriver.window("Events").platform_window()->activate();
    (void)fDriver.wait_for_idle();
    (void)fHeard.Take();
  }

  ~EventApp() {
    (void)fWindow.send_message(msg_quit_requested);
    (void)fWindow.wait_for_looper_quit(5s);
  }

  Driver& Drive() { return fDriver; }

  Heard& Events() { return fHeard; }

  // Runs \a work with the view \a name on the window's thread.
  template <typename Work>
  void OnView(const char* name, Work work) {
    (void)fDriver.window("Events").find(name).run(
        [&work](View& view) { work(view); });
    (void)fDriver.wait_for_idle();
  }

  // A mouse event at \a where in the window, as the platform sends it.
  void Mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    if (what == msg_mouse_down) {
      (void)message.add_int32("clicks", 1);
    }
    (void)fDriver.window("Events").platform_window()->send(message);
    (void)fDriver.wait_for_idle();
  }

  // The window's last frame as text.
  std::string Frame() {
    std::string text;
    OnView("left", [&text](View& view) {
      view.window()->update_if_needed();
      if (view.window()->display_list() != nullptr) {
        text = gfx::dump_text(*view.window()->display_list());
      }
    });
    return text;
  }

 private:
  TestEnvironment fEnvironment;
  Application app_;
  Driver fDriver;
  Messenger fWindow;
  Heard fHeard;
};

TEST(EventMaskTest, ListenersHearTheMouseEverywhere) {
  // What is tested: "left" asks for all mouse events (set_event_mask());
  // a press, a move and a release over "right"; the same after "left"
  // gave the mask up.
  // Success criteria: "right" hears them as always; "left" hears them too,
  // in its own coordinates, the move as outside; without the mask only
  // "right" does. event_mask() tells the mask.
  // Why it matters: Haiku's views follow the mouse beyond their bounds
  // with set_event_mask(B_POINTER_EVENTS) (a ruler, a magnifier).
  //
  // Given
  EventApp app;
  EventMaskFlags mask;
  app.OnView("left", [&mask](View& view) {
    view.set_event_mask(EventMask::pointer);
    mask = view.event_mask();
  });

  // When
  app.Mouse(msg_mouse_down, {250, 50}, 1);
  app.Mouse(msg_mouse_moved, {260, 40}, 1);
  app.Mouse(msg_mouse_up, {260, 40}, 0);
  const std::vector<std::string> listened = app.Events().Take();
  app.OnView("left", [](View& view) { view.set_event_mask({}); });
  app.Mouse(msg_mouse_down, {250, 50}, 1);
  app.Mouse(msg_mouse_up, {250, 50}, 0);
  const std::vector<std::string> alone = app.Events().Take();

  // Then
  EXPECT_EQ(mask, EventMaskFlags(EventMask::pointer));
  EXPECT_EQ(listened,
            (std::vector<std::string>{
                "right down 50,50", "left down 250,50", "left outside 260,40",
                "right moved 60,40", "right up 60,40", "left up 260,40"}));
  EXPECT_EQ(alone,
            (std::vector<std::string>{"right down 50,50", "right up 50,50"}));
}

TEST(EventMaskTest, ListenersHearTheKeysBesidesTheFocus) {
  // What is tested: "right" has the focus, "left" asks for all key events;
  // a key. Then "presser" is pressed (it asks for the keys while pressed,
  // set_mouse_event_mask(Keyboard)), a key, the release, a key.
  // Success criteria: The focus hears the key first, then "left"; while
  // "presser" is pressed it hears the key too, after the release not.
  // Why it matters: Haiku's views watch the keyboard without the focus
  // (B_KEYBOARD_EVENTS), e.g. while dragging with a modifier.
  //
  // Given
  EventApp app;
  app.OnView("right", [](View& view) { view.make_focus(); });
  app.OnView("left",
             [](View& view) { view.set_event_mask(EventMask::keyboard); });

  // When
  (void)app.Drive().key('a');
  (void)app.Drive().wait_for_idle();
  const std::vector<std::string> first = app.Events().Take();
  app.Mouse(msg_mouse_down, {150, 50}, 1);
  (void)app.Drive().key('b');
  (void)app.Drive().wait_for_idle();
  app.Mouse(msg_mouse_up, {150, 50}, 0);
  (void)app.Drive().key('c');
  (void)app.Drive().wait_for_idle();
  const std::vector<std::string> pressed = app.Events().Take();

  // Then
  EXPECT_EQ(first, (std::vector<std::string>{"right key a", "left key a"}));
  EXPECT_EQ(pressed, (std::vector<std::string>{"presser down 50,50",
                                               "right key b", "presser key b",
                                               "left key b", "presser up 50,50",
                                               "right key c", "left key c"}));
}

TEST(EventMaskTest, TheMouseStateAndALaterInvalidation) {
  // What is tested: get_mouse() of "left" after a press at (250, 50);
  // delayed_invalidate(100 ms) of "left", whose message_received() ignores
  // everything, with the clock moved by 50 ms, then by 60 ms.
  // Success criteria: get_mouse() is (250, 50) in its coordinates with the
  // first button; the view draws again only after 100 ms in all.
  // Why it matters: Haiku's code polls the mouse in its tracking
  // (get_mouse()) and redraws later (blinking, delayed_invalidate()); the
  // window, not the view's hooks, carries out the invalidation.
  //
  // Given
  EventApp app;
  gfx::Point location;
  std::uint32_t buttons = 0;
  int drawsBefore = 0;
  int drawsAt50 = 0;
  int drawsAt110 = 0;
  const auto draws = [&app] {
    int count = 0;
    app.OnView("left", [&count](View& view) {
      view.window()->update_if_needed();
      count = static_cast<HearingView&>(view).draws;
    });
    return count;
  };

  // When
  app.Mouse(msg_mouse_down, {250, 50}, 1);
  app.OnView("left", [&](View& view) { view.get_mouse(&location, &buttons); });
  app.Mouse(msg_mouse_up, {250, 50}, 0);
  drawsBefore = draws();
  app.OnView("left", [](View& view) { view.delayed_invalidate(100ms); });
  (void)app.Drive().advance(50ms);
  drawsAt50 = draws();
  (void)app.Drive().advance(60ms);
  drawsAt110 = draws();

  // Then
  EXPECT_EQ(location, (gfx::Point{250, 50}));
  EXPECT_EQ(buttons, 1u);
  EXPECT_EQ(drawsAt50, drawsBefore);
  EXPECT_EQ(drawsAt110, drawsBefore + 1);
}

TEST(EventMaskTest, ARectangleFollowsTheMouse) {
  // What is tested: begin_rect_tracking() of {10, 10, 30, 30} moving whole,
  // the mouse from (20, 20) to (25, 27); then a rubber band from
  // {10, 10, 10, 10} with the mouse at (40, 50); end_rect_tracking().
  // Success criteria: The frame's dotted rectangle (its light top edge)
  // lies at {15, 17, 35, 18} after the move; the rubber band's at
  // {10, 10, 40, 11}; after end_rect_tracking() there is none.
  // Why it matters: Haiku's Tracker selects with a rubber band from the
  // app_server (begin_rect_tracking()); the rectangle must follow the mouse
  // without the view drawing it.
  //
  // Given
  EventApp app;
  const auto hasEdge = [&app](const std::string& rect) {
    return app.Frame().find("FillRect rect=" + rect) != std::string::npos;
  };

  // When
  app.Mouse(msg_mouse_moved, {20, 20}, 0);
  app.OnView("left",
             [](View& view) { view.begin_rect_tracking({10, 10, 30, 30}); });
  app.Mouse(msg_mouse_moved, {25, 27}, 0);
  const bool moved = hasEdge("[15 17 35 18]");
  app.OnView("left", [](View& view) {
    view.begin_rect_tracking({10, 10, 10, 10}, RectTracking::corner);
  });
  app.Mouse(msg_mouse_moved, {40, 50}, 0);
  const bool band = hasEdge("[10 10 40 11]");
  app.OnView("left", [](View& view) { view.end_rect_tracking(); });
  const bool after = hasEdge("[10 10 40 11]");

  // Then
  EXPECT_TRUE(moved) << app.Frame();
  EXPECT_TRUE(band);
  EXPECT_FALSE(after);
}

}  // namespace
