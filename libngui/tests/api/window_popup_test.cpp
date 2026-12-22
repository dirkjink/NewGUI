/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// What a window does with the events the window system sends to one of its
// popups (open_popup()): the wheel, keys, a change of scale, a close and
// what a popup does not take; and popups that a view's hook opens or closes
// while the window walks them.

#include "support/pixel_backend.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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
  EXPECT_TRUE(host.wait_for_looper_quit(std::chrono::seconds(5)).has_value());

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
  EXPECT_TRUE(host.wait_for_looper_quit(std::chrono::seconds(5)).has_value());

  // Then
  EXPECT_EQ(seen->all(), (std::vector<std::string>{
                             "keys colors", "popup colors", "Host colors",
                             "keys look", "popup look", "Host look"}));
  EXPECT_EQ(width_at_2, 2 * width_at_1);
}

// A view that notes in a Seen when its layout is invalidated.
class LayoutNotingView : public View {
 public:
  LayoutNotingView(gfx::Rect frame, std::string_view name,
                   std::shared_ptr<Seen> seen)
      : View(frame, name, follow_left_top, ViewFlag::will_draw),
        seen_(std::move(seen)) {}

  void layout_invalidated(bool descendants) override {
    View::layout_invalidated(descendants);
    seen_->add(name() + " layout");
  }

 private:
  std::shared_ptr<Seen> seen_;
};

TEST(WindowPopupTest, AnOpenPopupOfAWindowWithItsOwnLookTakesTheNewFonts) {
  // What is tested: Window "Host" with the look "be" of its own and an
  // open popup; msg_look_changed sent to the window.
  // Success criteria: The popup's view is laid out anew ("popup layout"),
  // as the window's views are.
  // Why it matters: A window with a look of its own keeps it when the
  // application's look changes, but takes its role fonts (LookInfo::fonts):
  // an open menu laid out with the old fonts would keep their sizes. The
  // window invalidated its own views only.
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-popup-own-look-test");
  Driver driver(app);
  auto seen = std::make_shared<Seen>();
  auto owned = std::make_unique<HostWindow>(seen);
  owned->show();
  const Messenger host = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const WindowRef window = driver.window("Host");
  bool own_look = false;
  (void)window.find("keys").run([&seen, &own_look](View& view) {
    own_look = view.window()->set_control_look("be").has_value();
    (void)view.window()->open_popup(std::make_unique<LayoutNotingView>(
        gfx::Rect{150, 150, 230, 210}, "popup", seen));
  });
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  ASSERT_TRUE(own_look);
  const std::vector<std::string> before = seen->all();

  // When
  ASSERT_TRUE(host.send_message(msg_look_changed).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const std::vector<std::string> after = seen->all();
  (void)host.send_message(msg_quit_requested);
  EXPECT_TRUE(host.wait_for_looper_quit(std::chrono::seconds(5)).has_value());

  // Then
  EXPECT_GT(std::ranges::count(after, "popup layout"),
            std::ranges::count(before, "popup layout"));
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
  EXPECT_TRUE(host.wait_for_looper_quit(std::chrono::seconds(5)).has_value());

  // Then
  EXPECT_TRUE(refused_nothing);
  EXPECT_EQ(after.width(), 120);
  EXPECT_EQ(after.height(), 90);
  EXPECT_EQ(after.x0, before.x0 + 10);
  EXPECT_EQ(after.y0, before.y0 + 10);
}

// What a HookView does to the popups of its window, once, in its hook.
struct PopupChanges {
  // the hook acts the next time it runs
  bool armed = false;
  // the name of the popup to close first; none if empty
  std::string closes;
  // how many popups to open then: enough to move the window's list of
  // popups to new memory
  int opens = 0;
  // the HookView itself, if it closed its own popup: kept, as a view must
  // not be destroyed in its own hook
  std::unique_ptr<View> parked;
  // how often the opened popups were drawn
  int draws = 0;
};

// A popup opened by a hook; counts its draw() calls.
class OpenedView : public View {
 public:
  explicit OpenedView(std::shared_ptr<PopupChanges> changes)
      : View({500, 500, 520, 520}, "opened", follow_left_top,
             ViewFlag::will_draw),
        changes_(std::move(changes)) {}

  void draw(look::DrawContext& /*context*/) override { changes_->draws++; }

 private:
  std::shared_ptr<PopupChanges> changes_;
};

// A view that closes a popup of its window and opens new ones in draw() or
// in layout_invalidated(), as its PopupChanges say.
class HookView : public View {
 public:
  enum class Hook : std::uint8_t { draw, layout_invalidated };

  HookView(std::string_view name, Hook hook,
           const std::shared_ptr<PopupChanges>& changes)
      : View({300, 300, 340, 340}, name, follow_left_top, ViewFlag::will_draw),
        hook_(hook),
        changes_(changes) {}

  void draw(look::DrawContext& /*context*/) override {
    if (hook_ == Hook::draw) {
      change_popups();
    }
  }

 protected:
  void layout_invalidated(bool descendants) override {
    View::layout_invalidated(descendants);
    if (hook_ == Hook::layout_invalidated) {
      change_popups();
    }
  }

 private:
  void change_popups() {
    // read first: the view has no window any more once its popup is closed
    Window* const host = window();
    const std::shared_ptr<PopupChanges> changes = changes_.lock();
    if (changes == nullptr || !changes->armed || host == nullptr) {
      return;
    }
    changes->armed = false;
    for (std::int32_t i = 0; i < host->count_popups(); i++) {
      View* const popup = host->popup_at(i);
      if (popup->name() == changes->closes) {
        std::unique_ptr<View> closed = host->close_popup(popup);
        if (closed.get() == this) {
          changes->parked = std::move(closed);
        }
        break;
      }
    }
    for (int i = 0; i < changes->opens; i++) {
      (void)host->open_popup(std::make_unique<OpenedView>(changes));
    }
  }

  Hook hook_;
  // weak: the changes keep this view once it is parked, so a shared pointer
  // back would keep both alive for good
  std::weak_ptr<PopupChanges> changes_;
};

// A plain popup view.
std::unique_ptr<View> plain_popup(std::string_view name) {
  return std::make_unique<View>(gfx::Rect{200, 200, 240, 240}, name,
                                follow_left_top, ViewFlag::will_draw);
}

// How many popups a hook opens: far more than the window's list of popups
// had room for, so that it moves to new memory. The tests put a popup behind
// the one whose hook acts, so that the walk goes on in the list afterwards.
constexpr int opened_by_hook = 40;

TEST(WindowPopupTest, ADrawHookMayOpenAndCloseOtherPopups) {
  // What is tested: A window that does not run, with the popups "other",
  // "actor" and "last"; in the frame drawn then, the draw() of "actor"
  // closes "other" and opens 40 popups.
  // Success criteria: The frame ends without touching freed memory (the
  // address sanitizer tells); afterwards "actor", "last" and the 40 new
  // popups are open, and after the frame the new popups asked for each of
  // them was drawn once.
  // Why it matters: A view may open or close popups of its window while it
  // draws (a menu that opens its submenu). The window walked its popups
  // with iterators there, which a popup added or removed in the hook
  // invalidates.
  //
  // Given
  auto changes = std::make_shared<PopupChanges>();
  changes->closes = "other";
  changes->opens = opened_by_hook;
  Window window({100, 100, 400, 300}, "Hooks");
  ASSERT_TRUE(window.use_backend(std::make_unique<PixelBackend>()).has_value());
  window.show();
  (void)window.open_popup(plain_popup("other"));
  (void)window.open_popup(
      std::make_unique<HookView>("actor", HookView::Hook::draw, changes));
  (void)window.open_popup(plain_popup("last"));
  changes->armed = true;

  // When
  window.update_if_needed();
  const std::int32_t open = window.count_popups();
  const bool another_frame = window.needs_update();
  window.update_if_needed();

  // Then
  EXPECT_FALSE(changes->armed);
  EXPECT_EQ(open, 2 + opened_by_hook);
  EXPECT_EQ(window.popup_at(0)->name(), "actor");
  EXPECT_EQ(window.popup_at(1)->name(), "last");
  EXPECT_TRUE(another_frame);
  EXPECT_EQ(changes->draws, opened_by_hook);
  EXPECT_FALSE(window.needs_update());
}

TEST(WindowPopupTest, ADrawHookMayCloseItsOwnPopup) {
  // What is tested: A window that does not run, with the popup "actor"
  // alone; in the frame drawn then, the draw() of "actor" closes its own
  // popup, keeps its view and opens 40 popups.
  // Success criteria: The frame ends without touching freed memory (the
  // address sanitizer tells); "actor" is out of the window, the 40 new
  // popups are open and, after the frame they asked for, drawn once each.
  // Why it matters: A menu item's draw() may end the menu it is in. The
  // window kept a reference to the popup across the views' draw() and went
  // on drawing into the popup that was destroyed meanwhile.
  //
  // Given
  auto changes = std::make_shared<PopupChanges>();
  changes->closes = "actor";
  changes->opens = opened_by_hook;
  Window window({100, 100, 400, 300}, "Hooks");
  ASSERT_TRUE(window.use_backend(std::make_unique<PixelBackend>()).has_value());
  window.show();
  (void)window.open_popup(
      std::make_unique<HookView>("actor", HookView::Hook::draw, changes));
  changes->armed = true;

  // When
  window.update_if_needed();
  const std::int32_t open = window.count_popups();
  window.update_if_needed();

  // Then
  ASSERT_NE(changes->parked, nullptr);
  EXPECT_EQ(changes->parked->window(), nullptr);
  EXPECT_EQ(open, opened_by_hook);
  EXPECT_EQ(window.popup_at(0)->name(), "opened");
  EXPECT_EQ(changes->draws, opened_by_hook);
}

TEST(WindowPopupTest, APopupBehindOneThatClosesItselfIsStillDrawn) {
  // What is tested: A window that does not run, after its first frame,
  // with two new popups: "actor", whose draw() closes its own popup and
  // keeps its view, and behind it a popup that counts its draw() calls.
  // One frame is drawn.
  // Success criteria: "actor" is out of the window, and the popup behind it
  // was drawn once in that frame; the window needs no further frame.
  // Why it matters: The frame walked the popups by index. The popup that
  // closed itself moved the next one to its place, the index went on, and
  // that popup was left out: it stayed without a first frame until
  // something else made the window draw.
  //
  // Given
  auto changes = std::make_shared<PopupChanges>();
  changes->closes = "actor";
  Window window({100, 100, 400, 300}, "Hooks");
  ASSERT_TRUE(window.use_backend(std::make_unique<PixelBackend>()).has_value());
  window.show();
  window.update_if_needed();
  (void)window.open_popup(
      std::make_unique<HookView>("actor", HookView::Hook::draw, changes));
  (void)window.open_popup(std::make_unique<OpenedView>(changes));
  changes->armed = true;

  // When
  window.update_if_needed();

  // Then
  ASSERT_NE(changes->parked, nullptr);
  EXPECT_EQ(changes->parked->window(), nullptr);
  ASSERT_EQ(window.count_popups(), 1);
  EXPECT_EQ(window.popup_at(0)->name(), "opened");
  EXPECT_EQ(changes->draws, 1);
  EXPECT_FALSE(window.needs_update());
}

TEST(WindowPopupTest, ALayoutHookMayOpenAndClosePopups) {
  // What is tested: A window that does not run, with the popups "other",
  // "actor" and "last", after its first frame: the window gets the look
  // "be" of its own, which invalidates the layout of every popup; the
  // layout_invalidated() of "actor" then closes its own popup, keeps its
  // view and opens 40 popups. The same again, back to the current look,
  // with a "second actor" before a popup "tail" that closes "other".
  // Success criteria: Both look changes end without touching freed memory
  // (the address sanitizer tells). After the first, "other", "last" and the
  // 40 new popups are open and "actor" is out of the window; after the
  // second, "other" is closed, and "second actor", "tail" and 40 more are
  // open.
  // Why it matters: A view may open or close popups when its layout is
  // invalidated. The window walked its popups with iterators while it
  // invalidated their layouts for a new look, and used the popup's view
  // after the hook that may have closed it.
  //
  // Given
  auto changes = std::make_shared<PopupChanges>();
  changes->closes = "actor";
  changes->opens = opened_by_hook;
  Window window({100, 100, 400, 300}, "Hooks");
  ASSERT_TRUE(window.use_backend(std::make_unique<PixelBackend>()).has_value());
  window.show();
  (void)window.open_popup(plain_popup("other"));
  (void)window.open_popup(std::make_unique<HookView>(
      "actor", HookView::Hook::layout_invalidated, changes));
  (void)window.open_popup(plain_popup("last"));
  window.update_if_needed();

  // When
  changes->armed = true;
  const auto own_look = window.set_control_look("be");
  const bool acted = !changes->armed;
  const std::int32_t open_after_first = window.count_popups();
  const bool actor_is_out =
      changes->parked != nullptr && changes->parked->window() == nullptr;
  window.update_if_needed();
  auto closes_other = std::make_shared<PopupChanges>();
  closes_other->closes = "other";
  closes_other->opens = opened_by_hook;
  (void)window.open_popup(std::make_unique<HookView>(
      "second actor", HookView::Hook::layout_invalidated, closes_other));
  (void)window.open_popup(plain_popup("tail"));
  window.update_if_needed();
  closes_other->armed = true;
  const auto current_look = window.set_control_look("");
  const bool acted_again = !closes_other->armed;
  window.update_if_needed();

  // Then
  ASSERT_TRUE(own_look.has_value()) << own_look.error().message;
  ASSERT_TRUE(current_look.has_value()) << current_look.error().message;
  EXPECT_TRUE(acted);
  EXPECT_EQ(open_after_first, 2 + opened_by_hook);
  EXPECT_TRUE(actor_is_out);
  EXPECT_TRUE(acted_again);
  EXPECT_EQ(window.count_popups(), 3 + (2 * opened_by_hook));
  EXPECT_EQ(window.popup_at(0)->name(), "last");
}

TEST(WindowPopupTest, ADrawHookMayChangeThePopupsOfASnapshot) {
  // What is tested: A window that does not run, with the popups "other",
  // "actor" and "last", after its first frame: with updates disabled
  // "actor" is invalidated, and a snapshot with the popups is taken; while
  // the snapshot records the popups, the draw() of "actor" closes its own
  // popup, keeps its view and opens 40 popups.
  // Success criteria: The snapshot is there and ends without touching
  // freed memory (the address sanitizer tells); afterwards "other", "last"
  // and the 40 new popups are open.
  // Why it matters: A snapshot with the open menus records the popups'
  // views, whose draw() may open or close popups; the window walked its
  // popups with iterators there.
  //
  // Given
  auto changes = std::make_shared<PopupChanges>();
  changes->closes = "actor";
  changes->opens = opened_by_hook;
  Window window({100, 100, 400, 300}, "Hooks");
  ASSERT_TRUE(window.use_backend(std::make_unique<PixelBackend>()).has_value());
  window.show();
  (void)window.open_popup(plain_popup("other"));
  View* const actor = window.open_popup(
      std::make_unique<HookView>("actor", HookView::Hook::draw, changes));
  (void)window.open_popup(plain_popup("last"));
  window.update_if_needed();
  window.disable_updates();
  actor->invalidate();
  changes->armed = true;
  SnapshotOptions with_popups;
  with_popups.include_popups = true;

  // When
  const auto shot = window.snapshot(with_popups).get();
  const std::int32_t open = window.count_popups();
  window.enable_updates();
  window.update_if_needed();

  // Then
  ASSERT_TRUE(shot.has_value()) << shot.error().message;
  EXPECT_FALSE(changes->armed);
  ASSERT_NE(changes->parked, nullptr);
  EXPECT_EQ(open, 2 + opened_by_hook);
  EXPECT_EQ(window.popup_at(0)->name(), "other");
  EXPECT_EQ(window.popup_at(1)->name(), "last");
}

}  // namespace
