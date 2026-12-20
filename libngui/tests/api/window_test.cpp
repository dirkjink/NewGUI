/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fake_platform.hpp"
#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"
#include "support/recording_looper.hpp"
#include "support/stack_layout.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_ask = four_char_code("ASK_");
constexpr std::uint32_t msg_invalidate = four_char_code("INVL");
constexpr std::uint32_t msg_resize_to_preferred = four_char_code("RTPF");
constexpr std::uint32_t msg_resize_to = four_char_code("RSZT");

std::string name(MouseTransit transit) {
  switch (transit) {
    case MouseTransit::entered:
      return "entered";
    case MouseTransit::inside:
      return "inside";
    case MouseTransit::exited:
      return "exited";
    case MouseTransit::outside:
      return "outside";
  }
  return "?";
}

std::string at(gfx::Point point) {
  return std::to_string(static_cast<int>(point.x)) + "," +
         std::to_string(static_cast<int>(point.y));
}

// A view that records its events and counts its draw() calls.
class EventView : public View {
 public:
  EventView(gfx::Rect frame, std::string_view name,
            std::shared_ptr<LooperRecord> record,
            ResizingMode mode = follow_left_top)
      : View(frame, name, mode, ViewFlag::will_draw | ViewFlag::frame_events),
        record_(std::move(record)) {}

  void draw(look::DrawContext& /*context*/) override { draws++; }

  void attached_to_window() override { record_->add(name() + " attached"); }

  void mouse_down(gfx::Point where) override {
    record_->add(name() + " down " + at(where));
    if (track_mouse) {
      set_mouse_event_mask(EventMask::pointer);
      make_focus();
    }
  }

  void mouse_up(gfx::Point where) override {
    record_->add(name() + " up " + at(where));
  }

  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* /*dragged*/) override {
    record_->add(name() + " " + ::name(transit) + " " + at(where));
  }

  void key_down(std::string_view bytes) override {
    record_->add(name() + " key " + std::string(bytes));
  }

  void window_activated(bool active) override {
    record_->add(name() + (active ? " active" : " inactive"));
  }

  void frame_resized(float width, float height) override {
    record_->add(name() + " resized " +
                 std::to_string(static_cast<int>(width)) + "x" +
                 std::to_string(static_cast<int>(height)));
  }

  void message_received(Message* message) override {
    if (message->what == msg_invalidate) {
      // Three invalidations in one message make one frame.
      invalidate();
      invalidate();
      invalidate();
      return;
    }
    View::message_received(message);
  }

  bool track_mouse = false;
  int draws = 0;

 private:
  std::shared_ptr<LooperRecord> record_;
};

// A window that answers msg_ask with what it drew, for the test thread.
class TestWindow : public Window {
 public:
  explicit TestWindow(gfx::Rect frame, WindowFlags flags = {})
      : Window(frame, "test", WindowLook::titled, flags) {}

  void message_received(Message* message) override {
    if (message->what == msg_resize_to_preferred) {
      resize_to_preferred();
      return;
    }
    if (message->what == msg_resize_to) {
      resize_to(message->get_float("width", 0),
                message->get_float("height", 0));
      return;
    }
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    // A frame that is due is drawn first, so that the answer shows
    // the state after everything sent before.
    update_if_needed();
    Message reply(msg_reply);
    (void)reply.add_int64("frames", static_cast<std::int64_t>(frame_count()));
    (void)reply.add_string(
        "focus", current_focus() != nullptr ? current_focus()->name() : "");
    (void)reply.add_rect("bounds", bounds());
    for (std::int32_t i = 0; i < count_children(); i++) {
      (void)reply.add_rect("frame", child_at(i)->frame());
    }
    float min_width = 0.0F;
    float max_width = 0.0F;
    float min_height = 0.0F;
    float max_height = 0.0F;
    min_width = size_limits().min_width;
    max_width = size_limits().max_width;
    min_height = size_limits().min_height;
    max_height = size_limits().max_height;
    (void)reply.add_float("minWidth", min_width);
    (void)reply.add_float("maxWidth", max_width);
    (void)reply.add_float("minHeight", min_height);
    (void)reply.add_float("maxHeight", max_height);
    if (display_list() != nullptr) {
      (void)reply.add_string("dump", gfx::dump_text(*display_list()));
    }
    (void)message->send_reply(reply);
  }
};

Message mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons) {
  Message message(what);
  (void)message.add_point("where", where);
  (void)message.add_int32("buttons", buttons);
  return message;
}

Message ask(const Messenger& window) {
  Message reply;
  EXPECT_TRUE(window.send_message(Message(msg_ask), &reply).has_value());
  return reply;
}

TEST(WindowTest, EventsReachTheRightViews) {
  // What is tested: A window of 200 × 100 with views A (left half), B
  // (right half) and C inside B, sent mouse moves, a click on C that
  // tracks the mouse and takes the focus, keys and an activation.
  // Success criteria: Each view gets entered/inside/exited in its own
  // coordinates, the deepest view under the mouse first (at (120, 20)
  // that is C inside B); C gets the mouse down, then, tracking, every
  // move (also outside it) and the mouse up; afterwards the view under
  // the mouse gets the moves again and C its exit; the key goes to the
  // focus view C; every view learns of the activation.
  // Why it matters: Haiku's event distribution (_DetermineTarget(),
  // SetMouseEventMask()) is what controls are written against.
  //
  // Given
  auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<TestWindow>(gfx::Rect{0, 0, 200, 100});
  owned->add_child(
      std::make_unique<EventView>(gfx::Rect{0, 0, 100, 100}, "A", record));
  View* b = owned->add_child(
      std::make_unique<EventView>(gfx::Rect{100, 0, 200, 100}, "B", record));
  auto* c = dynamic_cast<EventView*>(b->add_child(
      std::make_unique<EventView>(gfx::Rect{10, 10, 50, 50}, "C", record)));
  c->track_mouse = true;
  const Messenger window = *Looper::run(std::move(owned));

  // When
  for (const Message& event :
       {mouse(msg_mouse_moved, {20, 20}, 0),
        mouse(msg_mouse_moved, {60, 20}, 0),
        mouse(msg_mouse_moved, {120, 20}, 0),
        mouse(msg_mouse_moved, {130, 30}, 0),
        mouse(msg_mouse_down, {130, 30}, 1),
        mouse(msg_mouse_moved, {10, 10}, 1), mouse(msg_mouse_up, {10, 10}, 0),
        mouse(msg_mouse_moved, {12, 10}, 0)}) {
    ASSERT_TRUE(window.send_message(event).has_value());
  }
  Message key(msg_key_down);
  (void)key.add_string("bytes", "x");
  ASSERT_TRUE(window.send_message(key).has_value());
  Message active(msg_window_activated);
  (void)active.add_bool("active", true);
  ASSERT_TRUE(window.send_message(active).has_value());
  (void)ask(window);
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(record->all_received(),
            (std::vector<std::string>{
                "A attached", "B attached", "C attached", "A entered 20,20",
                "A inside 60,20", "A exited 120,20", "C entered 10,10",
                "C inside 20,20", "C down 20,20", "C outside -100,0",
                "C up -100,0", "C exited -98,0", "A entered 12,10", "C key x",
                "A active", "B active", "C active"}));
}

TEST(WindowTest, FramesFollowInvalidationAndSize) {
  // What is tested: A running window without a platform: its first
  // frame; a view invalidated three times in one message; the window
  // resized to 300 × 150 with a view that follows its size.
  // Success criteria: The first frame records every view once; the three
  // invalidations give one more frame in which only that view draws
  // again; the resize resizes the root view and the following view,
  // calls its frame_resized() and draws a frame of the new size.
  // Why it matters: Specification 11.4: invalidation drops one list and
  // asks for one frame; the window's list covers the content area.
  //
  // Given
  auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<TestWindow>(gfx::Rect{0, 0, 200, 100});
  auto* still = dynamic_cast<EventView*>(owned->add_child(
      std::make_unique<EventView>(gfx::Rect{0, 0, 50, 50}, "still", record)));
  auto* growing =
      dynamic_cast<EventView*>(owned->add_child(std::make_unique<EventView>(
          gfx::Rect{50, 0, 200, 100}, "growing", record, follow_all)));
  const Messenger to_still(still);
  const Messenger window = *Looper::run(std::move(owned));

  // When
  const Message first = ask(window);
  ASSERT_TRUE(to_still.send_message(msg_invalidate).has_value());
  const Message second = ask(window);
  Message resized(msg_window_resized);
  (void)resized.add_float("width", 300);
  (void)resized.add_float("height", 150);
  ASSERT_TRUE(window.send_message(resized).has_value());
  const Message third = ask(window);
  const int still_draws = still->draws;
  const int growing_draws = growing->draws;
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(first.get_int64("frames", 0), 1);
  EXPECT_EQ(second.get_int64("frames", 0), 2);
  EXPECT_EQ(third.get_int64("frames", 0), 3);
  EXPECT_EQ(third.get_rect("bounds", {}), (gfx::Rect{0, 0, 300, 150}));
  EXPECT_EQ(still_draws, 2);
  EXPECT_EQ(growing_draws, 2);
  EXPECT_NE(record->all_received().back().find("growing resized 250x150"),
            std::string::npos);
  EXPECT_EQ(
      third.get_string("dump", "").rfind("DisplayList bounds=[0 0 300 150]", 0),
      0U)
      << third.get_string("dump", "");
}

TEST(WindowTest, ChangedAreasReachThePresenter) {
  // What is tested: A window on a platform whose windows have a scale of
  // 2: shown, then one view of 20 × 10 at (10, 10) invalidated; and the
  // close event of the window system (msg_quit_requested with
  // user_close_field) for a window without not_closable and for one with
  // it.
  // Success criteria: The platform window is shown; the first frame
  // presents the whole window in device pixels (400 × 200), the second
  // only the view's area, (20, 20)-(60, 40); the close event quits the
  // window, unless it is not_closable.
  // Why it matters: The CPU presenter copies only the union of the
  // invalidated areas (specification 12); the close button goes through
  // quit_requested().
  //
  // Given
  auto platform = std::make_unique<FakePlatform>();
  platform->window_scale = 2;
  FakePlatform* fake = platform.get();
  Application app("application/x-vnd.ngui-window-test");
  app.set_pulse_rate(Clock::Time::zero());
  ASSERT_TRUE(app.use_platform(std::move(platform)).has_value());
  std::thread runner([&] { (void)app.run(); });
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (platform::extension::current() == nullptr &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }
  ASSERT_NE(platform::extension::current(), nullptr);

  auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<TestWindow>(gfx::Rect{50, 60, 250, 160});
  ASSERT_TRUE(owned->use_backend(std::make_unique<PixelBackend>()).has_value());
  View* view = owned->add_child(
      std::make_unique<EventView>(gfx::Rect{10, 10, 30, 20}, "v", record));
  const Messenger to_view(view);
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  auto locked = std::make_unique<TestWindow>(gfx::Rect{0, 0, 10, 10},
                                             WindowFlag::not_closable);
  const Messenger locked_window = *Looper::run(std::move(locked));
  ASSERT_EQ(fake->windows().size(), 2U);
  FakeWindow* platform_window = fake->windows()[0];
  FakeWindow* locked_platform_window = fake->windows()[1];

  // When
  ASSERT_TRUE(platform_window->wait_for_presents(1));
  ASSERT_TRUE(to_view.send_message(msg_invalidate).has_value());
  ASSERT_TRUE(platform_window->wait_for_presents(2));
  Message close(msg_quit_requested);
  (void)close.add_int64("when", 1);
  (void)close.add_bool(user_close_field, true);
  locked_platform_window->send(close);
  (void)ask(locked_window);
  const bool locked_stays = locked_window.is_valid();
  // The platform window dies with its window: read it before.
  const bool shown = platform_window->is_shown();
  const auto presented = platform_window->presented();
  const gfx::Size presented_size = platform_window->presented_size();
  platform_window->send(close);
  const bool closed = window.wait_for_looper_quit(5s).has_value();

  // Then
  EXPECT_TRUE(shown);
  ASSERT_GE(presented.size(), 2U);
  EXPECT_EQ(presented[0], (std::vector<gfx::IntRect>{{0, 0, 400, 200}}));
  EXPECT_EQ(presented[1], (std::vector<gfx::IntRect>{{20, 20, 60, 40}}));
  EXPECT_EQ(presented_size, (gfx::Size{400, 200}));
  EXPECT_TRUE(locked_stays);
  EXPECT_TRUE(closed);

  (void)locked_window.send_message(msg_quit_requested);
  (void)locked_window.wait_for_looper_quit(5s);
  (void)app_messenger().send_message(msg_quit_requested);
  runner.join();
}

// A platform whose window system refuses the window titled "refused" and
// every popup.
class RefusingPlatform : public FakePlatform {
 public:
  std::expected<std::unique_ptr<platform::extension::PlatformWindow>, Error>
  create_platform_window(const platform::extension::WindowSpec& spec) override {
    if (spec.popup || spec.title == "refused") {
      return failure(ErrorCode::io_error, "no display");
    }
    return FakePlatform::create_platform_window(spec);
  }
};

TEST(WindowTest, APlatformWindowThatCannotBeMadeIsReported) {
  // What is tested: An application on a platform that refuses the window
  // titled "refused" and every popup; a window with that title is made,
  // and a window titled "main" opens a popup.
  // Success criteria: Both windows and the popup exist as without a
  // platform; stderr holds one line for the window and one for the popup,
  // each with the window's title and the platform's reason "no display".
  // Why it matters: The error of the platform was dropped: the application
  // went on with a window that nobody could ever see, and nothing said
  // why.
  //
  // Given
  Application app("application/x-vnd.ngui-window-test");
  app.set_pulse_rate(Clock::Time::zero());
  ASSERT_TRUE(
      app.use_platform(std::make_unique<RefusingPlatform>()).has_value());
  std::thread runner([&] { (void)app.run(); });
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (platform::extension::current() == nullptr &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }
  ASSERT_NE(platform::extension::current(), nullptr);

  // When
  testing::internal::CaptureStderr();
  std::int32_t children = 0;
  std::int32_t popups = 0;
  {
    Window refused(gfx::Rect{0, 0, 100, 50}, "refused");
    refused.add_child(
        std::make_unique<View>(gfx::Rect{0, 0, 10, 10}, "content"));
    children = refused.count_children();
    Window main_window(gfx::Rect{0, 0, 100, 50}, "main");
    (void)main_window.open_popup(
        std::make_unique<View>(gfx::Rect{10, 10, 60, 40}, "popup"));
    popups = main_window.count_popups();
  }
  const std::string told = testing::internal::GetCapturedStderr();
  (void)app_messenger().send_message(msg_quit_requested);
  runner.join();

  // Then
  EXPECT_EQ(children, 1);
  EXPECT_EQ(popups, 1);
  EXPECT_EQ(told,
            "ngui: window \"refused\": no platform window: no display\n"
            "ngui: window \"main\": no platform window for a popup: no "
            "display\n");
}

TEST(WindowTest, ANotClosableWindowRefusesOnlyTheUsersCloseRequest) {
  // What is tested: A running window with WindowFlag::not_closable gets
  // msg_quit_requested twice: as the user's request (with user_close_field,
  // as the window system's close event and the close button of NewGUI's
  // frame send it), then as a program sends it from a control, a menu item
  // or a shortcut, which all add the int64 "when".
  // Success criteria: The window still answers after the user's request;
  // the program's request quits it.
  // Why it matters: not_closable takes the close button from the user, not
  // the "Close" button or menu item from the program. The window told the
  // two apart by "when", which controls, menu items and shortcuts stamp as
  // well, so a program could not close its own window with them.
  //
  // Given
  auto owned = std::make_unique<TestWindow>(gfx::Rect{0, 0, 10, 10},
                                            WindowFlag::not_closable);
  const Messenger window = *Looper::run(std::move(owned));
  Message from_user(msg_quit_requested);
  (void)from_user.add_int64("when", 1);
  (void)from_user.add_bool(user_close_field, true);
  Message from_program(msg_quit_requested);
  (void)from_program.add_int64("when", 2);

  // When
  ASSERT_TRUE(window.send_message(from_user).has_value());
  Message answer;
  const bool answered =
      window.send_message(Message(msg_ask), &answer, 5s).has_value();
  ASSERT_TRUE(window.send_message(from_program).has_value());
  const bool closed = window.wait_for_looper_quit(5s).has_value();

  // Then
  EXPECT_TRUE(answered);
  EXPECT_EQ(answer.what, msg_reply);
  EXPECT_TRUE(closed);
}

constexpr std::uint32_t msg_open_popup = four_char_code("OPOP");
constexpr std::uint32_t msg_move_popup = four_char_code("MPOP");
constexpr std::uint32_t msg_invalidate_popup = four_char_code("IPOP");
constexpr std::uint32_t msg_close_popup = four_char_code("CPOP");

// A window that opens, moves, invalidates and closes a popup with an
// EventView "P" at (120, 130, 180, 170) on the screen when asked, in its own
// thread; msg_ask also answers the number of popups and P's screen origin.
class PopupWindow : public TestWindow {
 public:
  PopupWindow(gfx::Rect frame, std::shared_ptr<LooperRecord> record)
      : TestWindow(frame), record_(std::move(record)) {}

  void message_received(Message* message) override {
    switch (message->what) {
      case msg_open_popup: {
        auto view = std::make_unique<EventView>(gfx::Rect{120, 130, 180, 170},
                                                "P", record_);
        view->track_mouse = true;
        (void)open_popup(std::move(view));
        return;
      }
      case msg_move_popup:
        popup_at(0)->move_to({140, 130});
        return;
      case msg_invalidate_popup:
        popup_at(0)->invalidate();
        return;
      case msg_close_popup:
        closed_ = close_popup(popup_at(0));
        return;
      case msg_ask: {
        update_if_needed();
        Message reply(msg_reply);
        (void)reply.add_int32("popups", count_popups());
        if (count_popups() > 0) {
          (void)reply.add_point("origin",
                                popup_at(0)->convert_to_screen({0, 0}));
        }
        (void)reply.add_bool("closed", closed_ != nullptr);
        (void)message->send_reply(reply);
        return;
      }
      default:
        TestWindow::message_received(message);
    }
  }

 private:
  std::shared_ptr<LooperRecord> record_;
  std::unique_ptr<View> closed_;
};

TEST(WindowTest, PopupsAreSurfacesOfTheWindow) {
  // What is tested: A window at (50, 60) on a fake platform opens a popup
  // with a view P at (120, 130, 180, 170) on the screen; the mouse moves
  // into the popup and presses P, which tracks the mouse, moves over the
  // window and is released there; the popup is moved, P invalidated, the
  // popup closed.
  // Success criteria: The popup is a platform popup of the window's
  // platform window at P's frame, shown and presented whole (60 × 40). P
  // gets the popup's events in its coordinates; while it tracks, the
  // window's events reach it too: (20, 20) in the window is (-50, -50)
  // for P. Moving P moves the platform popup; invalidating P presents
  // only the popup, not the window again. Closing gives P back.
  // Why it matters: Menus and tooltips are popups of their window
  // (ADR-057): drawn and fed in its thread, across surfaces.
  //
  // Given
  auto platform = std::make_unique<FakePlatform>();
  FakePlatform* fake = platform.get();
  Application app("application/x-vnd.ngui-popup-test");
  app.set_pulse_rate(Clock::Time::zero());
  ASSERT_TRUE(app.use_platform(std::move(platform)).has_value());
  std::thread runner([&] { (void)app.run(); });
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (platform::extension::current() == nullptr &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }
  ASSERT_NE(platform::extension::current(), nullptr);

  auto record = std::make_shared<LooperRecord>();
  auto owned =
      std::make_unique<PopupWindow>(gfx::Rect{50, 60, 250, 160}, record);
  ASSERT_TRUE(owned->use_backend(std::make_unique<PixelBackend>()).has_value());
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  FakeWindow* main = fake->windows()[0];
  ASSERT_TRUE(main->wait_for_presents(1));

  // When
  ASSERT_TRUE(window.send_message(msg_open_popup).has_value());
  const Message opened = ask(window);
  ASSERT_EQ(fake->windows().size(), 2U);
  FakeWindow* popup = fake->windows()[1];
  ASSERT_TRUE(popup->wait_for_presents(1));
  const std::size_t main_presents = main->presented().size();
  popup->send(mouse(msg_mouse_moved, {10, 10}, 0));
  popup->send(mouse(msg_mouse_down, {10, 10}, 1));
  main->send(mouse(msg_mouse_moved, {20, 20}, 1));
  main->send(mouse(msg_mouse_up, {20, 20}, 0));
  ASSERT_TRUE(window.send_message(msg_move_popup).has_value());
  const Message moved = ask(window);
  const gfx::Rect moved_frame = popup->frame();
  ASSERT_TRUE(window.send_message(msg_invalidate_popup).has_value());
  ASSERT_TRUE(popup->wait_for_presents(3));
  (void)ask(window);
  const bool popup_is_popup = popup->is_popup();
  const bool parent_is_main = popup->parent() == main;
  const bool popup_shown = popup->is_shown();
  const auto popup_presented = popup->presented();
  // The popup's platform window dies with the popup: read it before.
  ASSERT_TRUE(window.send_message(msg_close_popup).has_value());
  const Message closed = ask(window);
  const std::size_t main_presents_after = main->presented().size();
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  (void)app_messenger().send_message(msg_quit_requested);
  runner.join();

  // Then
  EXPECT_EQ(opened.get_int32("popups", -1), 1);
  EXPECT_EQ(opened.get_point("origin", {}), (gfx::Point{120, 130}));
  EXPECT_TRUE(popup_is_popup);
  EXPECT_TRUE(parent_is_main);
  EXPECT_TRUE(popup_shown);
  ASSERT_GE(popup_presented.size(), 3U);
  EXPECT_EQ(popup_presented[0], (std::vector<gfx::IntRect>{{0, 0, 60, 40}}));
  EXPECT_EQ(moved_frame, (gfx::Rect{140, 130, 200, 170}));
  EXPECT_EQ(moved.get_point("origin", {}), (gfx::Point{140, 130}));
  EXPECT_EQ(main_presents_after, main_presents);
  EXPECT_EQ(closed.get_int32("popups", -1), 0);
  EXPECT_TRUE(closed.get_bool("closed", false));
  EXPECT_EQ(
      record->all_received(),
      (std::vector<std::string>{"P attached", "P entered 10,10", "P down 10,10",
                                "P outside -50,-50", "P up -50,-50"}));
}

// A text system with fixed metrics and two fonts of the given ids; with
// a third id, it loads that font as it shapes text for the first time,
// as a fallback.
class FontsTextSystem : public FixedTextSystem {
 public:
  FontsTextSystem(gfx::FontId first, gfx::FontId second, gfx::FontId loaded = 0)
      : fonts_{text::FontFile{.id = first,
                              .role = text::FontRole::plain,
                              .data = std::as_bytes(std::span(bytes))},
               text::FontFile{.id = second,
                              .role = text::FontRole::bold,
                              .data = std::as_bytes(std::span(bytes))}},
        loaded_(loaded) {}

  std::vector<text::FontFile> fonts() const override {
    const std::scoped_lock lock(lock_);
    return fonts_;
  }

  text::ShapedText shape(std::string_view text,
                         text::FontRole role) const override {
    {
      const std::scoped_lock lock(lock_);
      if (loaded_ != 0 && fonts_.size() == 2) {
        fonts_.push_back(
            {loaded_, text::FontRole::plain, std::as_bytes(std::span(bytes))});
      }
    }
    return FixedTextSystem::shape(text, role);
  }

 private:
  static constexpr auto bytes = std::to_array("font");
  mutable std::mutex lock_;
  mutable std::vector<text::FontFile> fonts_;
  gfx::FontId loaded_;
};

TEST(WindowTest, TheBackendGetsTheFontsOfTheTextSystem) {
  // What is tested: A window with a backend that records add_font(): its
  // first frame with a default text system of the fonts 1 and 2 that
  // loads font 9 as it shapes the label of a Label, as a fallback; a
  // second frame, and a frame after the default has been replaced by one
  // with the fonts 7 and 8.
  // Success criteria: The fonts 1, 2 and 9 are added before the first
  // frame is rendered, 9 although it came while the frame was recorded;
  // none again for the second; after the replacement 7 and 8 are added.
  // Why it matters: The backend draws the glyph runs the text system
  // shapes, so it must have the same font files (specification 13.4); a
  // run in a font it does not know is not drawn.
  //
  // Given
  const FontsTextSystem first(1, 2, 9);
  const FontsTextSystem second(7, 8);
  text::TextSystem::set_default(&first);
  auto added = std::make_shared<std::vector<gfx::FontId>>();
  auto backend = std::make_unique<PixelBackend>();
  backend->added_fonts = added;
  backend->mark_renders = true;
  auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<TestWindow>(gfx::Rect{0, 0, 100, 50});
  ASSERT_TRUE(owned->use_backend(std::move(backend)).has_value());
  const Messenger to_view(owned->add_child(
      std::make_unique<EventView>(gfx::Rect{0, 0, 10, 10}, "v", record)));
  owned->add_child(std::make_unique<widgets::Label>(gfx::Rect{0, 20, 60, 40},
                                                    "label", "Label"));
  const Messenger window = *Looper::run(std::move(owned));

  // When
  (void)ask(window);
  ASSERT_TRUE(to_view.send_message(msg_invalidate).has_value());
  const Message second_frame = ask(window);
  text::TextSystem::set_default(&second);
  ASSERT_TRUE(to_view.send_message(msg_invalidate).has_value());
  const Message third_frame = ask(window);
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(second_frame.get_int64("frames", 0), 2);
  EXPECT_EQ(third_frame.get_int64("frames", 0), 3);
  EXPECT_EQ(*added, (std::vector<gfx::FontId>{1, 2, 9, 0, 0, 7, 8, 0}));
}

TEST(WindowTest, TheWindowLaysOutItsViews) {
  // What is tested: A window of 200 × 100 with auto_update_size_limits and a
  // stack layout holding a view of 60 × 40 to 80 × 50, preferred 70 × 45:
  // its first frame; resized by the platform to 300 × 150; resize_to()
  // 30 × 20, below the minimum; then resize_to_preferred().
  // Success criteria: Before the first frame the view is laid out,
  // centered at (60, 25) with its maximum 80 × 50, and the size limits
  // are the root view's: 60 × 40 up to unlimited. The resize lays out
  // again: the view moves to (110, 50). resize_to() stays within the
  // limits, as Haiku's app_server: 60 × 40. resize_to_preferred() gives the
  // window the preferred size 70 × 45.
  // Why it matters: Windows lay out their views and keep the
  // user from making them smaller than their content, as Haiku's
  // B_AUTO_UPDATE_SIZE_LIMITS.
  //
  // Given
  auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<TestWindow>(
      gfx::Rect{0, 0, 200, 100}, WindowFlag::auto_update_size_limits);
  (void)owned->set_layout(std::make_unique<StackLayout>());
  View* view = owned->add_child(
      std::make_unique<EventView>(gfx::Rect{0, 0, 10, 10}, "v", record));
  view->set_explicit_min_size({60, 40});
  view->set_explicit_max_size({80, 50});
  view->set_explicit_preferred_size({70, 45});
  const Messenger window = *Looper::run(std::move(owned));

  // When
  const Message first = ask(window);
  Message resized(msg_window_resized);
  (void)resized.add_float("width", 300);
  (void)resized.add_float("height", 150);
  ASSERT_TRUE(window.send_message(resized).has_value());
  const Message larger = ask(window);
  Message too_small(msg_resize_to);
  (void)too_small.add_float("width", 30);
  (void)too_small.add_float("height", 20);
  ASSERT_TRUE(window.send_message(too_small).has_value());
  const Message corrected = ask(window);
  ASSERT_TRUE(window.send_message(msg_resize_to_preferred).has_value());
  const Message preferred = ask(window);
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(first.find_rect("frame").value_or(gfx::Rect{}),
            (gfx::Rect{60, 25, 140, 75}));
  EXPECT_EQ(first.get_float("minWidth", 0), 60);
  EXPECT_EQ(first.get_float("minHeight", 0), 40);
  EXPECT_EQ(first.get_float("maxWidth", 0), layout::size_unlimited);
  EXPECT_EQ(larger.find_rect("frame").value_or(gfx::Rect{}),
            (gfx::Rect{110, 50, 190, 100}));
  EXPECT_EQ(corrected.find_rect("bounds").value_or(gfx::Rect{}),
            (gfx::Rect{0, 0, 60, 40}));
  EXPECT_EQ(preferred.find_rect("bounds").value_or(gfx::Rect{}),
            (gfx::Rect{0, 0, 70, 45}));
}

TEST(WindowTest, SizeLimitsReachThePlatformWindow) {
  // What is tested: A window with auto_update_size_limits on a platform,
  // with a stack layout holding a view of at least 120 × 80 and at most
  // 400 × 300.
  // Success criteria: After the first frame the platform window has the
  // limits 120 × 80 to unlimited (the layout itself has no maximum).
  // Why it matters: The window system must not let the user shrink the
  // window below its content (SDL_SetWindowMinimumSize()).
  //
  // Given
  auto platform = std::make_unique<FakePlatform>();
  FakePlatform* fake = platform.get();
  Application app("application/x-vnd.ngui-window-limits-test");
  app.set_pulse_rate(Clock::Time::zero());
  ASSERT_TRUE(app.use_platform(std::move(platform)).has_value());
  std::thread runner([&] { (void)app.run(); });
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (platform::extension::current() == nullptr &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }
  ASSERT_NE(platform::extension::current(), nullptr);
  auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<TestWindow>(
      gfx::Rect{0, 0, 200, 100}, WindowFlag::auto_update_size_limits);
  ASSERT_TRUE(owned->use_backend(std::make_unique<PixelBackend>()).has_value());
  (void)owned->set_layout(std::make_unique<StackLayout>());
  View* view = owned->add_child(
      std::make_unique<EventView>(gfx::Rect{0, 0, 10, 10}, "v", record));
  view->set_explicit_min_size({120, 80});
  view->set_explicit_max_size({400, 300});
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  FakeWindow* platform_window = fake->windows()[0];

  // When
  ASSERT_TRUE(platform_window->wait_for_presents(1));
  const auto limits = platform_window->size_limits();
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  (void)window.wait_for_looper_quit(5s);
  (void)app_messenger().send_message(msg_quit_requested);
  runner.join();

  // Then
  EXPECT_EQ(limits.first, (gfx::Size{120, 80}));
  EXPECT_EQ(limits.second,
            (gfx::Size{layout::size_unlimited, layout::size_unlimited}));
}

// A view that may get the focus, with or without its own use of keys.
class FocusView : public View {
 public:
  FocusView(std::string_view name, ViewFlags flags, bool uses_keys = false)
      : View(gfx::Rect{0, 0, 10, 10}, name, follow_left_top, flags),
        uses_keys_(uses_keys) {}

  void key_down(std::string_view bytes) override {
    if (!uses_keys_) {
      View::key_down(bytes);
    }
  }

 private:
  bool uses_keys_;
};

Message tab(ModifierFlags modifiers = {}) {
  Message key(msg_key_down);
  (void)key.add_string("bytes", "\t");
  (void)key.add_int32("modifiers", static_cast<std::int32_t>(modifiers.raw()));
  return key;
}

TEST(WindowTest, TabMovesTheFocus) {
  // What is tested: Tab, Shift+Tab and Option+Tab in a window with the
  // navigable views A, C (inside the plain view B) and a hidden D, a jump
  // group E, and a navigable view F that uses Tab itself.
  // Success criteria: Without a focus, Tab focuses A; Tab goes on to C,
  // skipping B and the hidden D, then to F; at F the Tab stays, since F
  // uses it; Option+Tab moves to the jump group E even from F, and stays
  // there, as it is the only one; Shift+Tab goes back from E to C (past
  // the hidden D) and A, then wraps around to F.
  // Why it matters: Haiku's keyboard navigation (_KeyboardNavigation(),
  // _FindNextNavigable()), on which every dialog relies.
  //
  // Given
  auto owned = std::make_unique<TestWindow>(gfx::Rect{0, 0, 100, 100});
  owned->add_child(std::make_unique<FocusView>("A", ViewFlag::navigable));
  View* b = owned->add_child(std::make_unique<FocusView>("B", ViewFlags()));
  b->add_child(std::make_unique<FocusView>("C", ViewFlag::navigable));
  owned->add_child(std::make_unique<FocusView>("D", ViewFlag::navigable))
      ->hide();
  owned->add_child(std::make_unique<FocusView>("E", ViewFlag::navigable_jump));
  owned->add_child(std::make_unique<FocusView>("F", ViewFlag::navigable, true));
  const Messenger window = *Looper::run(std::move(owned));
  std::vector<std::string> focus;
  const auto press = [&](ModifierFlags modifiers) {
    ASSERT_TRUE(window.send_message(tab(modifiers)).has_value());
    focus.emplace_back(ask(window).get_string("focus", "?"));
  };

  // When
  press({});
  press({});
  press({});
  press({});
  press(Modifier::option);
  press(Modifier::option);
  press(Modifier::shift);
  press(Modifier::shift);
  press(Modifier::shift);
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(focus, (std::vector<std::string>{"A", "C", "F", "F", "E", "E", "C",
                                             "A", "F"}));
}

TEST(WindowTest, ShiftTabWithoutANavigableViewEnds) {
  // What is tested: Shift+Tab and Option+Shift+Tab without a focus in a
  // window whose views are all not navigable (a label and a plain view
  // with a child); Shift+Tab without a focus in a window with the
  // navigable views A and B.
  // Success criteria: The first window still answers within 5 s and has
  // no focus. In the second, Shift+Tab focuses the last navigable view,
  // B.
  // Why it matters: The backward walk wrapped around at the top view for
  // ever when nothing qualified: one key press hung the window (an about
  // box, a form whose controls are all disabled).
  //
  // Given
  auto plain = std::make_unique<TestWindow>(gfx::Rect{0, 0, 100, 100});
  plain->add_child(std::make_unique<FocusView>("label", ViewFlags()));
  plain->add_child(std::make_unique<FocusView>("box", ViewFlags()))
      ->add_child(std::make_unique<FocusView>("inner", ViewFlags()));
  const Messenger window = *Looper::run(std::move(plain));
  auto navigable = std::make_unique<TestWindow>(gfx::Rect{0, 0, 100, 100});
  navigable->add_child(std::make_unique<FocusView>("A", ViewFlag::navigable));
  navigable->add_child(std::make_unique<FocusView>("B", ViewFlag::navigable));
  const Messenger second = *Looper::run(std::move(navigable));

  // When
  ASSERT_TRUE(window.send_message(tab(Modifier::shift)).has_value());
  ASSERT_TRUE(
      window.send_message(tab(Modifier::shift | Modifier::option)).has_value());
  Message reply;
  const auto answered = window.send_message(Message(msg_ask), &reply, 5s);
  ASSERT_TRUE(second.send_message(tab(Modifier::shift)).has_value());
  const std::string last(ask(second).get_string("focus", "?"));
  ASSERT_TRUE(second.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(second.wait_for_looper_quit(5s).has_value());

  // Then
  ASSERT_TRUE(answered.has_value()) << "the window hangs after Shift+Tab";
  EXPECT_EQ(reply.get_string("focus", "?"), "");
  EXPECT_EQ(last, "B");
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
}

constexpr std::uint32_t msg_focus_in_popup = four_char_code("FPOP");

// A window that opens a popup with the navigable views P1 and P2 on
// msg_focus_in_popup and focuses the view named in its "focus".
class PopupFocusWindow : public TestWindow {
 public:
  PopupFocusWindow() : TestWindow(gfx::Rect{0, 0, 100, 100}) {}

  void message_received(Message* message) override {
    if (message->what != msg_focus_in_popup) {
      TestWindow::message_received(message);
      return;
    }
    auto root = std::make_unique<FocusView>("popup", ViewFlags());
    root->add_child(std::make_unique<FocusView>("P1", ViewFlag::navigable));
    root->add_child(std::make_unique<FocusView>("P2", ViewFlag::navigable));
    View* popup = open_popup(std::move(root));
    if (popup == nullptr) {
      return;
    }
    if (View* focus = popup->find_view(message->get_string("focus", ""))) {
      focus->make_focus(true);
    }
  }
};

TEST(WindowTest, TabStaysInThePopupOfTheFocus) {
  // What is tested: A window with the focus in a popup of navigable views
  // P1 and P2: once without a navigable view of its own, pressed
  // Shift+Tab and Option+Shift+Tab from P1, Tab from P2; once with the
  // navigable views A and B, pressed Shift+Tab from P1 and Tab from P2.
  // Success criteria: The window still answers within 5 s each time. The
  // focus goes round in the popup: Shift+Tab from P1 and Tab from P2 go
  // to the other one, also when the window has navigable views;
  // Option+Shift+Tab (to a jump group, of which there is none) leaves the
  // focus where it is.
  // Why it matters: Finding 2 of the defect analysis of 2026-12-06: the
  // backward walk left the popup at its root and went round the window's
  // own views for ever, looking for the focus (a hang of the window with
  // the focus in a color well's picker); in Haiku a popup is a window
  // of its own.
  //
  // Given
  const Messenger plain = *Looper::run(std::make_unique<PopupFocusWindow>());
  auto with_views = std::make_unique<PopupFocusWindow>();
  with_views->add_child(std::make_unique<FocusView>("A", ViewFlag::navigable));
  with_views->add_child(std::make_unique<FocusView>("B", ViewFlag::navigable));
  const Messenger navigable = *Looper::run(std::move(with_views));
  const auto focus_and_press = [](const Messenger& window, const char* focus,
                                  ModifierFlags modifiers) -> std::string {
    Message open(msg_focus_in_popup);
    (void)open.add_string("focus", focus);
    EXPECT_TRUE(window.send_message(open).has_value());
    EXPECT_TRUE(window.send_message(tab(modifiers)).has_value());
    Message reply;
    if (!window.send_message(Message(msg_ask), &reply, 5s).has_value()) {
      return "hangs";
    }
    return std::string(reply.get_string("focus", "?"));
  };

  // When
  std::vector<std::string> focus;
  focus.push_back(focus_and_press(plain, "P1", Modifier::shift));
  if (focus.back() != "hangs") {
    focus.push_back(
        focus_and_press(plain, "P1", Modifier::shift | Modifier::option));
  }
  if (focus.back() != "hangs") {
    focus.push_back(focus_and_press(plain, "P2", {}));
  }
  focus.push_back(focus_and_press(navigable, "P1", Modifier::shift));
  if (focus.back() != "hangs") {
    focus.push_back(focus_and_press(navigable, "P2", {}));
  }

  // Then
  ASSERT_EQ(focus, (std::vector<std::string>{"P2", "P1", "P1", "P2", "P1"}))
      << "\"hangs\": the window did not answer within 5 s";
  for (const Messenger& window : {plain, navigable}) {
    ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
    ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  }
}

// What views heard while they were out of the window, for the test thread.
struct OutOfWindow {
  std::mutex lock;
  std::vector<std::string> heard;
  // kept alive, so that a call to a removed view is seen, not a crash
  std::vector<std::unique_ptr<View>> removed;

  void add(std::string entry) {
    const std::scoped_lock guard(lock);
    heard.push_back(std::move(entry));
  }
};

// A view that notes the mouse transits it hears while out of the window.
class OutsideView : public View {
 public:
  OutsideView(gfx::Rect frame, std::string_view name,
              std::shared_ptr<OutOfWindow> record)
      : View(frame, name, follow_left_top, ViewFlags()),
        record_(std::move(record)) {}

  void mouse_moved(gfx::Point /*where*/, MouseTransit transit,
                   const Message* /*dragged*/) override {
    if (window() == nullptr) {
      record_->add(name() + " " + ::name(transit));
    }
  }

 protected:
  std::shared_ptr<OutOfWindow> record_;
};

// An OutsideView that removes the view \a victim from the window when it
// hears \a trigger, a transit, with the mouse at \a from_y or below in the
// window; a listener (set_event_mask(EventMask::pointer)) if \a listens.
class RemovingView : public OutsideView {
 public:
  RemovingView(gfx::Rect frame, std::string_view name,
               std::shared_ptr<OutOfWindow> record, MouseTransit trigger,
               float from_y, std::string_view victim, bool listens)
      : OutsideView(frame, name, std::move(record)),
        trigger_(trigger),
        from_y_(from_y),
        victim_(victim),
        listens_(listens) {}

  void attached_to_window() override {
    if (listens_) {
      set_event_mask(EventMask::pointer);
    }
  }

  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* drag) override {
    OutsideView::mouse_moved(where, transit, drag);
    if (transit != trigger_ || window() == nullptr ||
        convert_to_window(where).y < from_y_) {
      return;
    }
    if (View* victim = window()->find_view(victim_)) {
      std::unique_ptr<View> removed = victim->remove_self();
      const std::scoped_lock guard(record_->lock);
      record_->removed.push_back(std::move(removed));
    }
  }

 private:
  MouseTransit trigger_;
  float from_y_;
  std::string victim_;
  bool listens_;
};

TEST(WindowTest, AMouseHookMayRemoveTheViewUnderTheMouse) {
  // What is tested: A window with A {0, 0, 50, 50}, which removes X when
  // the mouse exits it, X {50, 0, 100, 50}, a pointer listener L
  // {0, 90, 10, 100}, which removes Y when it hears the mouse outside it
  // below y 60, and Y {50, 60, 100, 90}. The mouse moves to (25, 25) in A, to
  // (75, 25), where X was, to (80, 25), then to (75, 75) and (76, 76) in
  // Y.
  // Success criteria: Both views are removed, and no removed view hears
  // a transit after it left the window (they are kept alive to see
  // that): not X entered when A's exit removed it, nor exited on the
  // next move, nor Y entered after L removed it.
  // Why it matters: A hook that removed the view the mouse just entered
  // left the window calling a destroyed view and keeping a dangling mouse
  // view.
  //
  // Given
  auto record = std::make_shared<OutOfWindow>();
  auto owned = std::make_unique<TestWindow>(gfx::Rect{0, 0, 100, 100});
  owned->add_child(std::make_unique<RemovingView>(gfx::Rect{0, 0, 50, 50}, "A",
                                                  record, MouseTransit::exited,
                                                  0.0F, "X", false));
  owned->add_child(
      std::make_unique<OutsideView>(gfx::Rect{50, 0, 100, 50}, "X", record));
  owned->add_child(
      std::make_unique<RemovingView>(gfx::Rect{0, 90, 10, 100}, "L", record,
                                     MouseTransit::outside, 60.0F, "Y", true));
  owned->add_child(
      std::make_unique<OutsideView>(gfx::Rect{50, 60, 100, 90}, "Y", record));
  const Messenger window = *Looper::run(std::move(owned));

  // When
  for (const gfx::Point where :
       {gfx::Point{25, 25}, gfx::Point{75, 25}, gfx::Point{80, 25},
        gfx::Point{75, 75}, gfx::Point{76, 76}}) {
    ASSERT_TRUE(
        window.send_message(mouse(msg_mouse_moved, where, 0)).has_value());
  }
  Message reply;
  ASSERT_TRUE(window.send_message(Message(msg_ask), &reply, 5s).has_value());
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  const std::scoped_lock guard(record->lock);
  EXPECT_EQ(record->removed.size(), 2U);
  EXPECT_EQ(record->heard, std::vector<std::string>());
  // The removed views hold the record that holds them: released here,
  // or neither is ever freed (LeakSanitizer, preset asan).
  record->removed.clear();
}

constexpr std::uint32_t msg_open_menu = four_char_code("OMNU");
constexpr std::uint32_t msg_close_all_popups = four_char_code("CAPU");
constexpr std::uint32_t msg_quit_directly = four_char_code("QDIR");

// What a MenuWindow did, kept beyond the window.
struct MenuWindowRecord {
  std::mutex lock;
  std::vector<std::string> events;

  void add(std::string event) {
    const std::scoped_lock guard(lock);
    events.push_back(std::move(event));
  }
};

// A window that opens a pop-up menu at (20, 20) on msg_open_menu, whose done
// callback notes "done"; msg_close_all_popups asks close_popup() for each popup
// and answers how many it gave back and how many are still open;
// msg_quit_directly calls quit() and notes "quit called" after it. Its
// destructor notes "subclass gone".
class MenuWindow : public Window {
 public:
  explicit MenuWindow(std::shared_ptr<MenuWindowRecord> record)
      : Window({0, 0, 200, 200}, "menus", WindowLook::titled),
        record_(std::move(record)) {}

  ~MenuWindow() override { record_->add("subclass gone"); }
  MenuWindow(const MenuWindow&) = delete;
  MenuWindow& operator=(const MenuWindow&) = delete;
  MenuWindow(MenuWindow&&) = delete;
  MenuWindow& operator=(MenuWindow&&) = delete;

  void message_received(Message* message) override {
    switch (message->what) {
      case msg_open_menu: {
        auto menu = std::make_unique<widgets::PopUpMenu>("menu");
        menu->add_item(std::make_unique<widgets::MenuItem>(
            "One", std::make_unique<Message>(four_char_code("ONE_"))));
        const bool opened =
            widgets::PopUpMenu::go(
                std::move(menu), {20, 20}, {},
                [record = record_](widgets::MenuItem*) { record->add("done"); })
                .has_value();
        Message reply(msg_reply);
        (void)reply.add_bool("opened", opened);
        (void)reply.add_int32("popups", count_popups());
        (void)message->send_reply(reply);
        return;
      }
      case msg_close_all_popups: {
        std::int32_t given = 0;
        for (std::int32_t i = count_popups() - 1; i >= 0; i--) {
          std::unique_ptr<View> closed = close_popup(popup_at(i));
          if (closed != nullptr) {
            given++;
            // kept, so that a wrong answer shows as one, not as
            // a crash
            given_back_.push_back(std::move(closed));
          }
        }
        Message reply(msg_reply);
        (void)reply.add_int32("given", given);
        (void)reply.add_int32("popups", count_popups());
        (void)message->send_reply(reply);
        return;
      }
      case msg_quit_directly:
        quit();
        record_->add("quit called");
        return;
      default:
        Window::message_received(message);
    }
  }

 private:
  std::shared_ptr<MenuWindowRecord> record_;
  std::vector<std::unique_ptr<View>> given_back_;
};

TEST(WindowTest, TheWindowsOwnPopupsCloseWithTheirOwners) {
  // What is tested: A window opens a pop-up menu (go()) and then asks
  // close_popup() for every popup; afterwards it quits with the menu open.
  // Success criteria: The menu opens in one popup. close_popup() gives no
  // popup back and the menu's popup stays open. When the window quits,
  // the menu's done callback runs before the window's subclass is
  // destroyed.
  // Why it matters: The menu keeps a pointer to its popup: one closed by
  // the application left it with freed memory. Done callbacks may use the
  // window's subclass; they ran on a half-destroyed window when the menus
  // closed only in ~Window.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  auto record = std::make_shared<MenuWindowRecord>();
  const Messenger window = *Looper::run(std::make_unique<MenuWindow>(record));

  // When
  Message opened;
  ASSERT_TRUE(
      window.send_message(Message(msg_open_menu), &opened, 5s).has_value());
  Message closed;
  ASSERT_TRUE(window.send_message(Message(msg_close_all_popups), &closed, 5s)
                  .has_value());
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_TRUE(opened.get_bool("opened", false));
  EXPECT_EQ(opened.get_int32("popups", -1), 1);
  EXPECT_EQ(closed.get_int32("given", -1), 0);
  EXPECT_EQ(closed.get_int32("popups", -1), 1);
  const std::scoped_lock guard(record->lock);
  EXPECT_EQ(record->events,
            (std::vector<std::string>{"done", "subclass gone"}));
}

TEST(WindowTest, ADirectQuitClosesTheMenusAtOnce) {
  // What is tested: A window opens a pop-up menu (go()) and then calls
  // quit() itself, in message_received(), with the menu open.
  // Success criteria: The menu's done callback runs within quit(),
  // before the code after it and before the window's subclass is
  // destroyed.
  // Why it matters: Only a quit by msg_quit_requested or quit_now closed the
  // menus while the window was whole; a window that called quit() itself
  // closed them in ~Window, where done callbacks and menus_ended() ran on
  // a half-destroyed window. In Haiku BWindow::Quit() is the place.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  auto record = std::make_shared<MenuWindowRecord>();
  const Messenger window = *Looper::run(std::make_unique<MenuWindow>(record));
  Message opened;
  ASSERT_TRUE(
      window.send_message(Message(msg_open_menu), &opened, 5s).has_value());

  // When
  ASSERT_TRUE(window.send_message(msg_quit_directly).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(opened.get_int32("popups", -1), 1);
  const std::scoped_lock guard(record->lock);
  EXPECT_EQ(record->events,
            (std::vector<std::string>{"done", "quit called", "subclass gone"}));
}

TEST(WindowTest, AShortcutGoesWithItsTargetView) {
  // What is tested: Shortcuts Command+S for a view and Command+D for
  // another; the first view is removed from the window.
  // Success criteria: Command+S is gone, Command+D is still there.
  // Why it matters: The shortcut kept a pointer to its target; pressing
  // it after the view was destroyed posted to freed memory.
  //
  // Given
  Window window({0, 0, 100, 100}, "shortcuts", WindowLook::titled);
  View* saved = window.add_child(std::make_unique<View>(
      gfx::Rect{0, 0, 10, 10}, "saved", follow_left_top, ViewFlags()));
  View* kept = window.add_child(std::make_unique<View>(
      gfx::Rect{0, 10, 10, 20}, "kept", follow_left_top, ViewFlags()));
  window.add_shortcut('S', Modifier::command,
                      std::make_unique<Message>(four_char_code("SAVE")), saved);
  window.add_shortcut('D', Modifier::command,
                      std::make_unique<Message>(four_char_code("DUPL")), kept);

  // When
  const std::unique_ptr<View> removed = window.remove_child(saved);

  // Then
  ASSERT_NE(removed, nullptr);
  EXPECT_FALSE(window.has_shortcut('S', Modifier::command));
  EXPECT_TRUE(window.has_shortcut('D', Modifier::command));
}

// A view whose first draw() resizes its window to 300 × 200.
class ResizesWindowWhenDrawn : public View {
 public:
  ResizesWindowWhenDrawn() : View(gfx::Rect{0, 0, 50, 50}, "resizer") {}

  void draw(look::DrawContext& /*context*/) override {
    draws++;
    if (draws == 1) {
      window()->resize_to(300, 200);
    }
  }

  int draws = 0;
};

TEST(WindowTest, ADrawHookMayResizeItsWindow) {
  // What is tested: A window of 200 × 100 that does not run, with a view
  // whose first draw() resizes the window to 300 × 200; the frame that is
  // due, then the one the resize asked for.
  // Success criteria: The first update ends without a frame and asks for
  // another one; that one draws the window at 300 × 200, and nothing more
  // is due.
  // Why it matters: A resize drops the window's surface. The frame checked
  // the surface only before the views' draw() and used it afterwards (a
  // null dereference).
  //
  // Given
  Window window({100, 100, 300, 200}, "Resized");
  ASSERT_TRUE(window.use_backend(std::make_unique<PixelBackend>()).has_value());
  window.show();
  auto* resizer = dynamic_cast<ResizesWindowWhenDrawn*>(
      window.add_child(std::make_unique<ResizesWindowWhenDrawn>()));

  // When
  window.update_if_needed();
  const std::uint64_t frames_while_resized = window.frame_count();
  const bool another_frame = window.needs_update();
  window.update_if_needed();

  // Then
  EXPECT_EQ(resizer->draws, 1);
  EXPECT_EQ(window.bounds(), (gfx::Rect{0, 0, 300, 200}));
  EXPECT_EQ(frames_while_resized, 0U);
  EXPECT_TRUE(another_frame);
  EXPECT_EQ(window.frame_count(), 1U);
  EXPECT_FALSE(window.needs_update());
  ASSERT_NE(window.display_list(), nullptr);
  EXPECT_EQ(gfx::dump_text(*window.display_list())
                .rfind("DisplayList bounds=[0 0 300 200]", 0),
            0U);
}

TEST(WindowTest, OnlyAButtonOfTheWindowBecomesItsDefaultButton) {
  // What is tested: set_default_button() with a button of the window, then
  // with a button that is in no window and with a button of another window.
  // Success criteria: The window's own button becomes the default button.
  // With the other two, a programming error, the assertion fires in a
  // debug build; in a release build the call does nothing, the default
  // button stays and the strangers are not marked as default.
  // Why it matters: The window forgets its default button when that leaves
  // the window. A button that never was in it is never forgotten: Enter
  // went to it after it was destroyed.
  //
  // Given
  Window window({0, 0, 200, 100}, "Default");
  Window other({0, 0, 200, 100}, "Other");
  auto* own = dynamic_cast<widgets::Button*>(
      window.add_child(std::make_unique<widgets::Button>("own")));
  auto* in_other = dynamic_cast<widgets::Button*>(
      other.add_child(std::make_unique<widgets::Button>("in other")));
  const auto loose = std::make_unique<widgets::Button>("loose");

  // When / Then
  window.set_default_button(own);
  EXPECT_EQ(window.default_button(), own);
  EXPECT_TRUE(own->is_default());
#ifdef NDEBUG
  window.set_default_button(loose.get());
  window.set_default_button(in_other);
  EXPECT_EQ(window.default_button(), own);
  EXPECT_TRUE(own->is_default());
  EXPECT_FALSE(loose->is_default());
  EXPECT_FALSE(in_other->is_default());
#else
  EXPECT_DEATH(window.set_default_button(loose.get()), "set_default_button");
  EXPECT_DEATH(window.set_default_button(in_other), "set_default_button");
#endif
}

TEST(WindowTest, TheFrameKeepsItsValueForOneThatIsNoNumber) {
  // What is tested: A window of 200 × 100 at (100, 100) with a view that
  // follows its size, resized and moved with NaN in one coordinate and in
  // both, moved by and to infinity, and given size limits of which two are
  // NaN; then moved and resized with numbers.
  // Success criteria: A coordinate or a limit that is NaN, or a position
  // that is infinite, keeps its old value, the other one is applied, and
  // the view follows; the calls with numbers work as before.
  // Why it matters: ADR-138: NaN keeps the old value. The limits of the
  // size let NaN through, and the root view then got a size that is no
  // number, which it never left again: an empty window.
  //
  // Given
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float infinity = std::numeric_limits<float>::infinity();
  Window window({100, 100, 300, 200}, "Numbers");
  View* content = window.add_child(
      std::make_unique<View>(gfx::Rect{0, 0, 200, 100}, "content", follow_all));

  // When
  window.resize_to(nan, 150);
  window.resize_by(nan, nan);
  window.move_to({nan, 120});
  window.move_by(infinity, nan);
  window.move_to({-infinity, infinity});
  const gfx::Rect kept = window.frame();
  const gfx::Rect kept_content = content->frame();
  window.set_size_limits(nan, 400, 50, nan);
  const SizeLimits limits = window.size_limits();
  window.move_to({10, 20});
  window.resize_to(50, 60);

  // Then
  EXPECT_EQ(kept, (gfx::Rect{100, 120, 300, 270}));
  EXPECT_EQ(kept_content, (gfx::Rect{0, 0, 200, 150}));
  EXPECT_EQ(limits, (SizeLimits{.min_width = 0,
                                .max_width = 400,
                                .min_height = 50,
                                .max_height = layout::size_unlimited}));
  EXPECT_EQ(window.frame(), (gfx::Rect{10, 20, 60, 80}));
}

TEST(WindowTest, AScriptedFrameKeepsItsValueForOneThatIsNoNumber) {
  // What is tested: A running window of 200 × 100 at (100, 100) with a view
  // of 100 × 50 at (10, 20); scripting sets the "Frame" of the window to
  // (NaN, 130, NaN, 290) and that of the view to (NaN, 30, NaN, 90), then
  // asks for both.
  // Success criteria: Both requests succeed. The left edge and the width,
  // which the request gave no number for, keep their values; the top edge
  // and the height are applied: (100, 130, 300, 290) for the window,
  // (10, 30, 110, 90) for the view.
  // Why it matters: A scripting request comes from another process and may
  // hold any bits; a NaN in it went into the frame, which never became a
  // number again (ADR-138 keeps the old value).
  //
  // Given
  const float nan = std::numeric_limits<float>::quiet_NaN();
  auto owned = std::make_unique<TestWindow>(gfx::Rect{100, 100, 300, 200});
  owned->add_child(
      std::make_unique<View>(gfx::Rect{10, 20, 110, 70}, "content"));
  const Messenger window = *Looper::run(std::move(owned));
  Message set_window(msg_set_property);
  (void)set_window.add_specifier("Frame");
  (void)set_window.add_rect("data", {nan, 130, nan, 290});
  Message set_view(msg_set_property);
  (void)set_view.add_specifier("Frame");
  (void)set_view.add_specifier("View", "content");
  (void)set_view.add_rect("data", {nan, 30, nan, 90});
  Message get_window(msg_get_property);
  (void)get_window.add_specifier("Frame");
  Message get_view(msg_get_property);
  (void)get_view.add_specifier("Frame");
  (void)get_view.add_specifier("View", "content");

  // When
  Message window_set;
  Message view_set;
  Message window_frame;
  Message view_frame;
  ASSERT_TRUE(window.send_message(set_window, &window_set, 5s).has_value());
  ASSERT_TRUE(window.send_message(set_view, &view_set, 5s).has_value());
  ASSERT_TRUE(window.send_message(get_window, &window_frame, 5s).has_value());
  ASSERT_TRUE(window.send_message(get_view, &view_frame, 5s).has_value());
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(window_set.get_int32("error", -1), 0);
  EXPECT_EQ(view_set.get_int32("error", -1), 0);
  EXPECT_EQ(window_frame.find_rect("result").value_or(gfx::Rect{0, 0, 0, 0}),
            (gfx::Rect{100, 130, 300, 290}));
  EXPECT_EQ(view_frame.find_rect("result").value_or(gfx::Rect{0, 0, 0, 0}),
            (gfx::Rect{10, 30, 110, 90}));
}

// A view that takes the window's current message in key_down() and when it
// hears msg_colors_updated, and destroys it at once.
class TakesTheMessage : public View {
 public:
  TakesTheMessage(std::string_view name, std::shared_ptr<LooperRecord> record)
      : View(gfx::Rect{0, 0, 10, 10}, name), record_(std::move(record)) {}

  void key_down(std::string_view bytes) override {
    record_->add(name() + " key " + std::string(bytes));
    (void)window()->detach_current_message();
  }

  void message_received(Message* message) override {
    if (message->what != msg_colors_updated) {
      View::message_received(message);
      return;
    }
    record_->add(name() + " colors");
    (void)window()->detach_current_message();
  }

 private:
  std::shared_ptr<LooperRecord> record_;
};

// A view that notes when it hears msg_colors_updated.
class NotesColors : public View {
 public:
  NotesColors(std::string_view name, std::shared_ptr<LooperRecord> record)
      : View(gfx::Rect{20, 0, 30, 10}, name), record_(std::move(record)) {}

  void message_received(Message* message) override {
    if (message->what == msg_colors_updated) {
      record_->add(name() + " colors");
    }
    View::message_received(message);
  }

 private:
  std::shared_ptr<LooperRecord> record_;
};

// A window whose frame_resized() takes the current message and destroys it
// at once.
class TakesWhenResized : public TestWindow {
 public:
  using TestWindow::TestWindow;

  void frame_resized(float /*width*/, float /*height*/) override {
    (void)detach_current_message();
  }
};

TEST(WindowTest, AKeyHookMayTakeTheCurrentMessage) {
  // What is tested: A running window with the focus view "taker", whose
  // key_down() takes the window's current message
  // (detach_current_message()) and destroys it, and the view "listener",
  // which hears the keys besides the focus (set_event_mask()); a key "x" is
  // sent.
  // Success criteria: The message is not read after it was destroyed (the
  // address sanitizer tells); the listener hears the key "x" after the
  // focus view.
  // Why it matters: Any hook may take the current message, which is the
  // caller's then. The window went on reading the message, and the typed
  // text inside it, for the views that hear the key after the focus view.
  //
  // Given
  auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<TestWindow>(gfx::Rect{0, 0, 200, 100});
  View* taker =
      owned->add_child(std::make_unique<TakesTheMessage>("taker", record));
  View* listener = owned->add_child(std::make_unique<EventView>(
      gfx::Rect{20, 0, 30, 10}, "listener", record));
  listener->set_event_mask(EventMask::keyboard);
  taker->make_focus();
  const Messenger window = *Looper::run(std::move(owned));

  // When
  Message key(msg_key_down);
  (void)key.add_string("bytes", "x");
  ASSERT_TRUE(window.send_message(key).has_value());
  (void)ask(window);
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(record->all_received(),
            (std::vector<std::string>{"listener attached", "taker key x",
                                      "listener key x"}));
}

TEST(WindowTest, AViewMayTakeAMessageThatEveryViewHears) {
  // What is tested: A running window with the views "taker" and "after";
  // msg_colors_updated is sent, which every view hears, and "taker" takes
  // the window's current message as it hears it and destroys it.
  // Success criteria: The message is not read after it was destroyed (the
  // address sanitizer tells); "after" hears the message too.
  // Why it matters: The window handed the same message to one view after
  // the other and then to its own message_received(); a view that took it
  // left the rest with a destroyed message.
  //
  // Given
  auto record = std::make_shared<LooperRecord>();
  auto owned = std::make_unique<TestWindow>(gfx::Rect{0, 0, 200, 100});
  owned->add_child(std::make_unique<TakesTheMessage>("taker", record));
  owned->add_child(std::make_unique<NotesColors>("after", record));
  const Messenger window = *Looper::run(std::move(owned));

  // When
  ASSERT_TRUE(window.send_message(msg_colors_updated).has_value());
  (void)ask(window);
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(record->all_received(),
            (std::vector<std::string>{"taker colors", "after colors"}));
}

TEST(WindowTest, AHookMayTakeTheMessageOfAScriptingRequest) {
  // What is tested: A running window of 200 × 100 whose frame_resized()
  // takes the current message and destroys it; the scripting request to
  // set its "Frame" to 300 × 150 is sent.
  // Success criteria: The message is not read after it was destroyed (the
  // address sanitizer tells); the window has the new size.
  // Why it matters: The window answered a scripting request through the
  // request's message after the setter ran, whose hooks may take that
  // message; the answer is then the business of whoever took it.
  //
  // Given
  auto owned = std::make_unique<TakesWhenResized>(gfx::Rect{0, 0, 200, 100});
  const Messenger window = *Looper::run(std::move(owned));
  Message set_frame(msg_set_property);
  (void)set_frame.add_specifier("Frame");
  (void)set_frame.add_rect("data", {0, 0, 300, 150});

  // When
  ASSERT_TRUE(window.send_message(set_frame).has_value());
  const Message state = ask(window);
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(state.get_rect("bounds", {}), (gfx::Rect{0, 0, 300, 150}));
}

// A view that, when it loses the focus, takes the view named "next" out of
// the window and keeps it.
class RemovesNextFocus : public View {
 public:
  RemovesNextFocus() : View(gfx::Rect{0, 0, 10, 10}, "old") {}

  void make_focus(bool focus) override {
    View::make_focus(focus);
    if (!focus && window() != nullptr) {
      if (View* next = window()->find_view("next")) {
        removed = next->remove_self();
      }
    }
  }

  std::unique_ptr<View> removed;
};

TEST(WindowTest, AFocusHookMayRemoveTheViewThatGainsTheFocus) {
  // What is tested: A window with the focus view "old", whose
  // make_focus(false) takes the view "next" out of the window, and "next";
  // "next" is given the focus.
  // Success criteria: "old" lost the focus, "next" is out of the window and
  // the window has no focus view.
  // Why it matters: make_focus(true) first takes the focus from the old
  // focus view through its make_focus(false), a hook. It then set the focus
  // through the window of the new view without looking whether the view
  // still had one (a null dereference), or made a view outside the window
  // its focus.
  //
  // Given
  Window window({0, 0, 200, 100}, "Focus");
  auto* old = dynamic_cast<RemovesNextFocus*>(
      window.add_child(std::make_unique<RemovesNextFocus>()));
  View* next = window.add_child(
      std::make_unique<View>(gfx::Rect{20, 0, 30, 10}, "next"));
  old->make_focus(true);
  ASSERT_EQ(window.current_focus(), old);

  // When
  next->make_focus();

  // Then
  ASSERT_EQ(old->removed.get(), next);
  EXPECT_EQ(next->window(), nullptr);
  EXPECT_EQ(window.current_focus(), nullptr);
}

constexpr std::uint32_t msg_huge_band = four_char_code("HUGB");

// A TestWindow that starts a rubber band of {0, 0, 1e8, 10} in its first
// view on msg_huge_band.
class BandWindow : public TestWindow {
 public:
  using TestWindow::TestWindow;

  void message_received(Message* message) override {
    if (message->what == msg_huge_band) {
      child_at(0)->begin_rect_tracking({0, 0, 1e8F, 10},
                                       ngui::RectTracking::corner);
      return;
    }
    TestWindow::message_received(message);
  }
};

TEST(WindowTest, AHugeRubberBandIsDrawnInTheWindow) {
  // What is tested: A window of 100 × 100 draws a frame while a rubber
  // band of {0, 0, 1e8, 10} is tracked.
  // Success criteria: The frame is drawn within 5 s. It has the band's
  // top edge clipped to the window ({0, 0, 100, 1}) with its first dash
  // ({0, 0, 2, 1}), and no more fills than the dashes of the visible
  // edges, the edges and the background.
  // Why it matters: The dash loop counted in floats over the whole
  // rectangle: beyond 2^26 pixels it never ended and hung the window.
  //
  // Given
  auto owned = std::make_unique<BandWindow>(gfx::Rect{0, 0, 100, 100});
  (void)owned->use_backend(std::make_unique<PixelBackend>());
  owned->add_child(std::make_unique<View>(gfx::Rect{0, 0, 100, 100}, "view",
                                          follow_all, ViewFlags()));
  const Messenger window = *Looper::run(std::move(owned));

  // When
  ASSERT_TRUE(window.send_message(msg_huge_band).has_value());
  Message reply;
  const auto answered = window.send_message(Message(msg_ask), &reply, 5s);
  ASSERT_TRUE(answered.has_value())
      << "the window hangs drawing the rubber band";
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  const std::string dump(reply.get_string("dump", ""));
  std::size_t fills = 0;
  for (std::size_t at = dump.find("FillRect"); at != std::string::npos;
       at = dump.find("FillRect", at + 1)) {
    fills++;
  }
  EXPECT_NE(dump.find("FillRect rect=[0 0 100 1]"), std::string::npos) << dump;
  EXPECT_NE(dump.find("FillRect rect=[0 0 2 1]"), std::string::npos);
  EXPECT_LE(fills, (3U * 25U) + 3U + 4U);
}

}  // namespace
