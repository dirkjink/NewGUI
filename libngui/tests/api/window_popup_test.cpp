/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// What a window does with the events the window system sends to one of its
// popups (open_popup()): the wheel, keys, a change of scale, a close and
// what a popup does not take.

#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/messenger.hpp>
#include <libngui/view.hpp>

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/window.hpp>

#include "support/pixel_backend.hpp"

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;

// What the views of a test saw, from their window's thread.
struct Seen {
  std::mutex lock;
  std::vector<std::string> events;
  int popup_draws = 0;

  void add(std::string event) {
    const std::scoped_lock locked(lock);
    events.push_back(std::move(event));
  }

  std::vector<std::string> all() {
    const std::scoped_lock locked(lock);
    return events;
  }

  int draws() {
    const std::scoped_lock locked(lock);
    return popup_draws;
  }
};

// A view that notes its mouse, wheel and key events in a Seen.
class NotingView : public View {
 public:
  NotingView(gfx::Rect frame, std::string_view name, std::shared_ptr<Seen> seen)
      : View(frame, name, follow_left_top,
             ViewFlag::will_draw | ViewFlag::navigable),
        seen_(std::move(seen)) {}

  void draw(look::DrawContext& /*context*/) override {
    if (name() == "popup") {
      const std::scoped_lock locked(seen_->lock);
      seen_->popup_draws++;
    }
  }

  void mouse_down(gfx::Point /*where*/) override {
    seen_->add(name() + " down");
  }

  void mouse_moved(gfx::Point /*where*/, MouseTransit /*transit*/,
                   const Message* /*dragged*/) override {
    seen_->add(name() + " moved");
  }

  void key_down(std::string_view bytes) override {
    seen_->add(name() + " key " + std::string(bytes));
  }

  void message_received(Message* message) override {
    if (message->what == msg_mouse_wheel_changed) {
      seen_->add(name() + " wheel");
      return;
    }
    if (message->what == msg_colors_updated) {
      seen_->add(name() + " colors");
    } else if (message->what == msg_look_changed) {
      seen_->add(name() + " look");
    }
    View::message_received(message);
  }

 private:
  std::shared_ptr<Seen> seen_;
};

// The window "Host" with the focused view "keys"; notes the colors and looks
// it hears itself.
class HostWindow : public Window {
 public:
  explicit HostWindow(const std::shared_ptr<Seen>& seen)
      : Window({100, 100, 400, 300}, "Host", WindowLook::titled), seen_(seen) {
    (void)use_backend(std::make_unique<PixelBackend>());
    add_child(
        std::make_unique<NotingView>(gfx::Rect{0, 0, 300, 200}, "keys", seen));
  }

  void message_received(Message* message) override {
    if (message->what == msg_colors_updated) {
      seen_->add("Host colors");
    } else if (message->what == msg_look_changed) {
      seen_->add("Host look");
    }
    Window::message_received(message);
  }

 private:
  std::shared_ptr<Seen> seen_;
};

Message mouse(std::uint32_t what, gfx::Point where) {
  Message message(what);
  (void)message.add_point("where", where);
  (void)message.add_int32("buttons", what == msg_mouse_down ? 1 : 0);
  (void)message.add_int32("modifiers", 0);
  if (what == msg_mouse_down) {
    (void)message.add_int32("clicks", 1);
  }
  return message;
}

Message wheel() {
  Message message(msg_mouse_wheel_changed);
  (void)message.add_float("be:wheel_delta_x", 0);
  (void)message.add_float("be:wheel_delta_y", 1);
  return message;
}

Message key(std::string_view bytes) {
  Message message(msg_key_down);
  (void)message.add_int32("key", 0);
  (void)message.add_int32("modifiers", 0);
  (void)message.add_string("bytes", bytes);
  return message;
}

Message scale(float value) {
  Message message(msg_window_resized);
  (void)message.add_float("be:scale", value);
  return message;
}

TEST(WindowPopupTest, APopupPassesWheelKeysAndScaleOn) {
  // What is tested: A popup of window "Host" (open_popup()) gets from the
  // window system: the wheel before the mouse was over it, a move onto its
  // view, the wheel again, a key, a scale of 2 (msg_window_resized with
  // be:scale), the same scale again, msg_quit_requested and a message it
  // has no use for; then count_popups(), popup_at() out of range and
  // close_popup() of nullptr, of a view that is no popup and of the popup.
  // Success criteria: The first wheel reaches no view, the second the
  // popup's view; the key goes to the window's focus, "keys"; the new
  // scale draws the popup again at twice the pixels, the same scale does
  // not; the popup stays open after the quit request without menus; only
  // the popup's own view closes it and comes back.
  // Why it matters: A popup is a surface of its window (ADR-057): the
  // window system sends its events there, and the window has to route
  // them as Haiku's single window would, also when the popup moves to a
  // screen of another scale.
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-popup-test");
  Driver driver(app);
  auto seen = std::make_shared<Seen>();
  auto owned = std::make_unique<HostWindow>(seen);
  owned->show();
  const Messenger host = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const WindowRef window = driver.window("Host");
  (void)window.find("keys").run([](View& view) { view.make_focus(); });
  (void)window.find("keys").run([&seen](View& view) {
    (void)view.window()->open_popup(std::make_unique<NotingView>(
        gfx::Rect{150, 150, 230, 210}, "popup", seen));
  });
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  HeadlessWindow* popup = nullptr;
  for (HeadlessWindow* candidate : driver.platform().windows()) {
    if (candidate->is_popup() &&
        candidate->parent() == window.platform_window()) {
      popup = candidate;
    }
  }
  ASSERT_NE(popup, nullptr);
  ASSERT_NE(popup->last_frame(), nullptr);
  const std::int32_t width_at_1 = popup->last_frame()->width;
  const int draws_at_1 = seen->draws();

  // When
  for (const Message& message :
       {wheel(), mouse(msg_mouse_moved, {10, 10}), wheel(), key("x")}) {
    ASSERT_TRUE(popup->send(message).has_value());
  }
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  ASSERT_TRUE(popup->send(scale(2)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const int draws_at_2 = seen->draws();
  const std::int32_t width_at_2 = popup->last_frame()->width;
  for (const Message& message :
       {scale(2), Message(msg_quit_requested), Message(msg_pulse)}) {
    ASSERT_TRUE(popup->send(message).has_value());
  }
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const int draws_after = seen->draws();
  std::int32_t open = 0;
  bool out_of_range = false;
  bool refused = false;
  bool closed = false;
  (void)window.find("keys").run([&](View& view) {
    Window* host_window = view.window();
    open = host_window->count_popups();
    out_of_range = host_window->popup_at(-1) == nullptr &&
                   host_window->popup_at(open) == nullptr;
    refused = host_window->close_popup(nullptr) == nullptr &&
              host_window->close_popup(&view) == nullptr;
    const std::unique_ptr<View> root =
        host_window->close_popup(host_window->popup_at(0));
    closed = root != nullptr && root->name() == "popup" &&
             host_window->count_popups() == 0;
  });
  (void)host.send_message(msg_quit_requested);
  (void)host.wait_for_looper_quit();

  // Then
  EXPECT_EQ(seen->all(), (std::vector<std::string>{"popup moved", "popup wheel",
                                                   "keys key x"}));
  EXPECT_GT(draws_at_2, draws_at_1);
  EXPECT_EQ(width_at_2, 2 * width_at_1);
  EXPECT_EQ(draws_after, draws_at_2);
  EXPECT_EQ(open, 1);
  EXPECT_TRUE(out_of_range);
  EXPECT_TRUE(refused);
  EXPECT_TRUE(closed);
}

TEST(WindowPopupTest, AnOpenPopupFollowsColorsLookAndTheWindowsScale) {
  // What is tested: With a popup of window "Host" open: msg_colors_updated
  // and msg_look_changed sent to the window; then the window system tells
  // the window a scale of 2 at the same size.
  // Success criteria: The window's view and the popup's view both hear of
  // the new colors and the new look, the window's first, and then the
  // window itself; at the scale of 2 the window draws its frame anew at
  // twice the pixels.
  // Why it matters: An open menu must not keep the old colors when the
  // user switches to dark mode, nor the old look; and a window moved to a
  // screen of another density draws all its views anew, not only the
  // ones that changed. A window that draws something itself must hear of
  // the change too, as Haiku's BWindow does.
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-popup-test");
  Driver driver(app);
  auto seen = std::make_shared<Seen>();
  auto owned = std::make_unique<HostWindow>(seen);
  owned->show();
  const Messenger host = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const WindowRef window = driver.window("Host");
  (void)window.find("keys").run([&seen](View& view) {
    (void)view.window()->open_popup(std::make_unique<NotingView>(
        gfx::Rect{150, 150, 230, 210}, "popup", seen));
  });
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  HeadlessWindow* main = window.platform_window();
  ASSERT_NE(main, nullptr);
  ASSERT_NE(main->last_frame(), nullptr);
  const std::int32_t width_at_1 = main->last_frame()->width;

  // When
  ASSERT_TRUE(host.send_message(msg_colors_updated).has_value());
  ASSERT_TRUE(host.send_message(msg_look_changed).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  ASSERT_TRUE(main->send(scale(2)).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::int32_t width_at_2 = main->last_frame()->width;
  (void)host.send_message(msg_quit_requested);
  (void)host.wait_for_looper_quit();

  // Then
  EXPECT_EQ(seen->all(), (std::vector<std::string>{
                             "keys colors", "popup colors", "Host colors",
                             "keys look", "popup look", "Host look"}));
  EXPECT_EQ(width_at_2, 2 * width_at_1);
}

TEST(WindowPopupTest, APopupWindowFollowsTheSizeOfItsView) {
  // What is tested: open_popup() of nullptr; a popup of 80 × 60 opened,
  // then its view resized to 120 × 90 and moved by 10, 10.
  // Success criteria: nullptr is refused (nullptr back); the popup's
  // window of the window system follows its view: 120 × 90, 10 further
  // right and down.
  // Why it matters: A menu that grows (an item added while it is open)
  // needs a larger window, or its new items would be cut off.
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-popup-test");
  Driver driver(app);
  auto seen = std::make_shared<Seen>();
  auto owned = std::make_unique<HostWindow>(seen);
  owned->show();
  const Messenger host = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const WindowRef window = driver.window("Host");
  bool refused_nothing = false;
  (void)window.find("keys").run([&](View& view) {
    Window& target = *view.window();
    refused_nothing = target.open_popup(nullptr) == nullptr;
    (void)target.open_popup(std::make_unique<NotingView>(
        gfx::Rect{150, 150, 230, 210}, "popup", seen));
  });
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  HeadlessWindow* popup = nullptr;
  for (HeadlessWindow* candidate : driver.platform().windows()) {
    if (candidate->is_popup() &&
        candidate->parent() == window.platform_window()) {
      popup = candidate;
    }
  }
  ASSERT_NE(popup, nullptr);
  const gfx::Rect before = popup->frame();

  // When
  (void)window.find("keys").run([](View& view) {
    View* root = view.window()->popup_at(0);
    root->resize_to(120, 90);
    root->move_by(10, 10);
  });
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const gfx::Rect after = popup->frame();
  (void)host.send_message(msg_quit_requested);
  (void)host.wait_for_looper_quit();

  // Then
  EXPECT_TRUE(refused_nothing);
  EXPECT_EQ(after.width(), 120);
  EXPECT_EQ(after.height(), 90);
  EXPECT_EQ(after.x0, before.x0 + 10);
  EXPECT_EQ(after.y0, before.y0 + 10);
}

}  // namespace
