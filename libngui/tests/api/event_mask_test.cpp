/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Events beyond the view they are for (Haiku's SetEventMask(),
// set_mouse_event_mask() with B_KEYBOARD_EVENTS), the mouse's state
// (mouse()), an invalidation later (delayed_invalidate()) and the
// rectangle that follows the mouse (begin_rect_tracking()).

#include "support/pixel_backend.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/looper.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

// What the views of a test heard, "name event x,y".
struct Heard {
  std::mutex lock;
  std::vector<std::string> events;

  void add(std::string event) {
    const std::scoped_lock guard(lock);
    events.push_back(std::move(event));
  }

  std::vector<std::string> take() {
    const std::scoped_lock guard(lock);
    return std::exchange(events, {});
  }
};

std::string at(gfx::Point point) {
  return std::to_string(static_cast<int>(point.x)) + "," +
         std::to_string(static_cast<int>(point.y));
}

// A view that notes its mouse and key events and counts its draw() calls;
// with \a press_keys it asks for the keys while pressed
// (set_mouse_event_mask(EventMask::keyboard)); it ignores all its messages.
class HearingView : public View {
 public:
  HearingView(gfx::Rect frame, const char* name, Heard& heard,
              bool press_keys = false)
      : View(frame, name, follow_left_top,
             ViewFlag::will_draw | ViewFlag::navigable),
        heard_(heard),
        press_keys_(press_keys) {}

  void mouse_down(gfx::Point where) override {
    heard_.add(std::string(name()) + " down " + at(where));
    if (press_keys_) {
      set_mouse_event_mask(EventMask::keyboard);
    }
  }

  void mouse_up(gfx::Point where) override {
    heard_.add(std::string(name()) + " up " + at(where));
  }

  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* /*dragged*/) override {
    heard_.add(std::string(name()) +
               (transit == MouseTransit::outside ? " outside " : " moved ") +
               at(where));
  }

  void key_down(std::string_view bytes) override {
    heard_.add(std::string(name()) + " key " + std::string(bytes));
  }

  void key_up(std::string_view /*bytes*/) override {}

  void draw(look::DrawContext& /*context*/) override { draws++; }

  void message_received(Message* /*message*/) override {
    // deliberately nothing: delayed_invalidate() must work all the same
  }

  int draws = 0;

 private:
  Heard& heard_;
  bool press_keys_;
};

// The application on the headless platform with a window "Events" of
// 300 × 100: "left" at {0, 0, 100, 100}, "right" at {200, 0, 300, 100},
// "presser" between them (asking for the keys while pressed).
class EventApp {
 public:
  EventApp() : app_("application/x-vnd.ngui-event-mask-test"), driver_(app_) {
    auto window = std::make_unique<Window>(gfx::Rect{100, 100, 400, 200},
                                           "Events", WindowLook::titled);
    (void)window->use_backend(std::make_unique<PixelBackend>());
    window->add_child(std::make_unique<HearingView>(gfx::Rect{0, 0, 100, 100},
                                                    "left", heard_));
    window->add_child(std::make_unique<HearingView>(gfx::Rect{100, 0, 200, 100},
                                                    "presser", heard_, true));
    window->add_child(std::make_unique<HearingView>(gfx::Rect{200, 0, 300, 100},
                                                    "right", heard_));
    window->show();
    window_ = *Looper::run(std::move(window));
    (void)driver_.wait_for_idle();
    driver_.window("Events").platform_window()->activate();
    (void)driver_.wait_for_idle();
    (void)heard_.take();
  }

  ~EventApp() {
    (void)window_.send_message(msg_quit_requested);
    EXPECT_TRUE(window_.wait_for_looper_quit(5s).has_value());
  }
  EventApp(const EventApp&) = delete;
  EventApp& operator=(const EventApp&) = delete;
  EventApp(EventApp&&) = delete;
  EventApp& operator=(EventApp&&) = delete;

  Driver& drive() { return driver_; }

  Heard& events() { return heard_; }

  // Runs \a work with the view \a name on the window's thread.
  template <typename Work>
  void on_view(const char* name, Work work) {
    (void)driver_.window("Events").find(name).run(
        [&work](View& view) { work(view); });
    (void)driver_.wait_for_idle();
  }

  // A mouse event at \a where in the window, as the platform sends it.
  void mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    if (what == msg_mouse_down) {
      (void)message.add_int32("clicks", 1);
    }
    (void)driver_.window("Events").platform_window()->send(message);
    (void)driver_.wait_for_idle();
  }

  // The window's last frame as text.
  std::string frame() {
    std::string text;
    on_view("left", [&text](View& view) {
      view.window()->update_if_needed();
      if (view.window()->display_list() != nullptr) {
        text = gfx::dump_text(*view.window()->display_list());
      }
    });
    return text;
  }

 private:
  TestEnvironment environment_;
  Application app_;
  Driver driver_;
  Messenger window_;
  Heard heard_;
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
  app.on_view("left", [&mask](View& view) {
    view.set_event_mask(EventMask::pointer);
    mask = view.event_mask();
  });

  // When
  app.mouse(msg_mouse_down, {250, 50}, 1);
  app.mouse(msg_mouse_moved, {260, 40}, 1);
  app.mouse(msg_mouse_up, {260, 40}, 0);
  const std::vector<std::string> listened = app.events().take();
  app.on_view("left", [](View& view) { view.set_event_mask({}); });
  app.mouse(msg_mouse_down, {250, 50}, 1);
  app.mouse(msg_mouse_up, {250, 50}, 0);
  const std::vector<std::string> alone = app.events().take();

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
  // set_mouse_event_mask(EventMask::keyboard)), a key, the release, a key.
  // Success criteria: The focus hears the key first, then "left"; while
  // "presser" is pressed it hears the key too, after the release not.
  // Why it matters: Haiku's views watch the keyboard without the focus
  // (B_KEYBOARD_EVENTS), e.g. while dragging with a modifier.
  //
  // Given
  EventApp app;
  app.on_view("right", [](View& view) { view.make_focus(); });
  app.on_view("left",
              [](View& view) { view.set_event_mask(EventMask::keyboard); });

  // When
  (void)app.drive().key('a');
  (void)app.drive().wait_for_idle();
  const std::vector<std::string> first = app.events().take();
  app.mouse(msg_mouse_down, {150, 50}, 1);
  (void)app.drive().key('b');
  (void)app.drive().wait_for_idle();
  app.mouse(msg_mouse_up, {150, 50}, 0);
  (void)app.drive().key('c');
  (void)app.drive().wait_for_idle();
  const std::vector<std::string> pressed = app.events().take();

  // Then
  EXPECT_EQ(first, (std::vector<std::string>{"right key a", "left key a"}));
  EXPECT_EQ(pressed, (std::vector<std::string>{"presser down 50,50",
                                               "right key b", "presser key b",
                                               "left key b", "presser up 50,50",
                                               "right key c", "left key c"}));
}

TEST(EventMaskTest, TheMouseStateAndALaterInvalidation) {
  // What is tested: mouse() of "left" after a press at (250, 50);
  // delayed_invalidate(100 ms) of "left", whose message_received() ignores
  // everything, with the clock moved by 50 ms, then by 60 ms.
  // Success criteria: mouse() is (250, 50) in its coordinates with the
  // first button; the view draws again only after 100 ms in all.
  // Why it matters: Haiku's code polls the mouse in its tracking
  // (mouse()) and redraws later (blinking, delayed_invalidate()); the
  // window, not the view's hooks, carries out the invalidation.
  //
  // Given
  EventApp app;
  MouseState mouse{.location = {}, .buttons = {}};
  int draws_before = 0;
  int draws_at50 = 0;
  int draws_at110 = 0;
  const auto draws = [&app] {
    int count = 0;
    app.on_view("left", [&count](View& view) {
      view.window()->update_if_needed();
      count = dynamic_cast<HearingView&>(view).draws;
    });
    return count;
  };

  // When
  app.mouse(msg_mouse_down, {250, 50}, 1);
  app.on_view("left", [&](View& view) { mouse = view.mouse(); });
  app.mouse(msg_mouse_up, {250, 50}, 0);
  draws_before = draws();
  app.on_view("left", [](View& view) { view.delayed_invalidate(100ms); });
  (void)app.drive().advance(50ms);
  draws_at50 = draws();
  (void)app.drive().advance(60ms);
  draws_at110 = draws();

  // Then
  EXPECT_EQ(mouse.location, (gfx::Point{250, 50}));
  EXPECT_EQ(mouse.buttons, MouseButton::primary);
  EXPECT_EQ(draws_at50, draws_before);
  EXPECT_EQ(draws_at110, draws_before + 1);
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
  const auto has_edge = [&app](const std::string& rect) {
    return app.frame().find("FillRect rect=" + rect) != std::string::npos;
  };

  // When
  app.mouse(msg_mouse_moved, {20, 20}, 0);
  app.on_view("left",
              [](View& view) { view.begin_rect_tracking({10, 10, 30, 30}); });
  app.mouse(msg_mouse_moved, {25, 27}, 0);
  const bool moved = has_edge("[15 17 35 18]");
  app.on_view("left", [](View& view) {
    view.begin_rect_tracking({10, 10, 10, 10}, RectTracking::corner);
  });
  app.mouse(msg_mouse_moved, {40, 50}, 0);
  const bool band = has_edge("[10 10 40 11]");
  app.on_view("left", [](View& view) { view.end_rect_tracking(); });
  const bool after = has_edge("[10 10 40 11]");

  // Then
  EXPECT_TRUE(moved) << app.frame();
  EXPECT_TRUE(band);
  EXPECT_FALSE(after);
}

}  // namespace
