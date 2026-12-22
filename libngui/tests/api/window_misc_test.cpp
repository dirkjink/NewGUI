/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Window methods that need no events: zoom limits, alignment steps, the
// root view's layout items, the defaults of an unshown window and quit()
// from another thread.

#include "support/pixel_backend.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/handler.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/layout/layout_item.hpp>
#include <libngui/layout/space_layout_item.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

TEST(WindowMiscTest, ZoomStaysWithinTheZoomLimitsAndTogglesBack) {
  // What is tested: A running window of 100 × 80 with set_zoom_limits(300,
  // 200): zoom(), then zoom() again; an unshown window without a running
  // platform zoomed.
  // Success criteria: The first zoom() makes the window 300 × 200,
  // centered on the screen's usable area; the second puts it back where
  // and as large as it was. Without a platform there is no screen, and
  // zoom() leaves the window as it is.
  // Why it matters: Haiku's BWindow::Zoom() goes to the smallest of the
  // zoom limits, the size limits and the screen and toggles back; an
  // application sets the zoom limits for windows whose content has a
  // natural size.
  //
  // Given
  {
    Window unshown({10, 10, 110, 90}, "Unshown");
    unshown.zoom();
    EXPECT_EQ(unshown.frame(), (gfx::Rect{10, 10, 110, 90}));
  }
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-misc-test");
  Driver driver(app);
  auto owned = std::make_unique<Window>(gfx::Rect{100, 100, 200, 180}, "Zoom");
  (void)owned->use_backend(std::make_unique<PixelBackend>());
  owned->add_child(std::make_unique<View>(gfx::Rect{0, 0, 100, 80}, "content",
                                          follow_all, ViewFlags()));
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const auto with_window = [&driver](auto work) {
    (void)driver.window("Zoom").find("content").run(
        [&work](View& view) { work(*view.window()); });
    (void)driver.wait_for_idle();
  };
  gfx::Rect zoomed{0, 0, 0, 0};
  gfx::Rect back{0, 0, 0, 0};

  // When
  with_window([](Window& target) {
    target.set_zoom_limits(300, 200);
    target.zoom();
  });
  with_window([&zoomed](Window& target) { zoomed = target.frame(); });
  with_window([](Window& target) { target.zoom(); });
  with_window([&back](Window& target) { back = target.frame(); });
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(zoomed.width(), 300);
  EXPECT_EQ(zoomed.height(), 200);
  EXPECT_EQ(back, (gfx::Rect{100, 100, 200, 180}));
}

TEST(WindowMiscTest, AlignmentStepsAndLayoutItemsAreChecked) {
  // What is tested: set_window_alignment() with a negative step, a
  // negative offset, an offset as large as its step, an offset without a
  // step, and valid steps, among them a step without an offset (the
  // default arguments); flags(); find_view() at a point; add_child() of a
  // layout item
  // without and with a layout; invalidate_layout(); screen_changed() of
  // Window itself.
  // Success criteria: The invalid steps are invalid_argument and keep
  // the alignment; valid ones are kept as given; flags() are those of the
  // constructor; find_view() finds the child under a point and the root
  // view elsewhere; a layout item needs a layout of the root view, which
  // takes in the child as well;
  // screen_changed() by default changes nothing.
  // Why it matters: Haiku's BWindow::SetWindowAlignment() refuses
  // the same steps; ported code adds glue and struts to a window's layout
  // directly.
  //
  // Given
  Window window({0, 0, 200, 100}, "Misc", WindowLook::titled,
                WindowFlag::not_zoomable);
  View* child = window.add_child(std::make_unique<View>(
      gfx::Rect{10, 10, 50, 50}, "child", follow_left_top, ViewFlags()));

  // When
  const auto negative = window.set_window_alignment(WindowAlignment::pixel, -1);
  const auto negative_offset =
      window.set_window_alignment(WindowAlignment::pixel, 4, -1);
  const auto step_alone =
      window.set_window_alignment(WindowAlignment::pixel, 4);
  const auto offset_too_large =
      window.set_window_alignment(WindowAlignment::pixel, 4, 4);
  const auto offset_without_step =
      window.set_window_alignment(WindowAlignment::pixel, 0, 1);
  const auto bad_height = window.set_window_alignment(WindowAlignment::pixel, 0,
                                                      0, 0, 0, 0, 0, 2, 5);
  const auto valid = window.set_window_alignment(WindowAlignment::byte, 8, 2, 4,
                                                 1, 2, 1, 2, 0);
  View* under = window.find_view(gfx::Point{20, 20});
  View* outside = window.find_view(gfx::Point{150, 80});
  layout::LayoutItem* without_layout =
      window.add_child(layout::SpaceLayoutItem::create_glue());
  window.set_layout(
      std::make_unique<layout::GroupLayout>(layout::Orientation::vertical));
  layout::LayoutItem* with_layout =
      window.add_child(layout::SpaceLayoutItem::create_glue());
  window.invalidate_layout(true);
  window.screen_changed({0, 0, 800, 600}, 2);

  // Then
  EXPECT_EQ(negative.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(negative_offset.has_value());
  EXPECT_EQ(negative_offset.error().code, ErrorCode::invalid_argument);
  EXPECT_TRUE(step_alone.has_value());
  EXPECT_EQ(offset_too_large.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(offset_without_step.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(bad_height.error().code, ErrorCode::invalid_argument);
  ASSERT_TRUE(valid.has_value());
  const WindowAlignmentInfo alignment = window.get_window_alignment();
  EXPECT_EQ(alignment.mode, WindowAlignment::byte);
  EXPECT_EQ(alignment.h, 8);
  EXPECT_EQ(alignment.h_offset, 2);
  EXPECT_EQ(alignment.height, 2);
  EXPECT_TRUE(window.flags().has(WindowFlag::not_zoomable));
  EXPECT_FALSE(window.flags().has(WindowFlag::not_resizable));
  EXPECT_EQ(under, child);
  EXPECT_EQ(outside, window.root_view());
  EXPECT_EQ(without_layout, nullptr);
  EXPECT_NE(with_layout, nullptr);
  // the child view, which set_layout() took in, and the glue
  EXPECT_EQ(window.get_layout()->count_items(), 2);
  EXPECT_EQ(window.frame(), (gfx::Rect{0, 0, 200, 100}));
}

// An application that counts the quit requests of the Command+Q shortcut
// and refuses them.
class QuitCountingApp : public Application {
 public:
  QuitCountingApp() : Application("application/x-vnd.ngui-window-misc-test") {}

  bool quit_requested() override {
    const Message* message = current_message();
    if (message != nullptr && message->get_bool("shortcut", false)) {
      shortcut_quits++;
      return false;
    }
    return Application::quit_requested();
  }

  std::atomic<int> shortcut_quits = 0;
};

TEST(WindowMiscTest, CommandQAsksTheApplicationUnlessItsShortcutIsRemoved) {
  // What is tested: Command+Q typed in a window; then remove_shortcut()
  // of Command+Q on the window, which has no such shortcut of its own,
  // twice, and Command+Q typed again.
  // Success criteria: The first Command+Q sends the application one
  // msg_quit_requested marked as from the shortcut; the first removal
  // succeeds, the second is not_found (ADR-138); after the shortcut is removed,
  // Command+Q sends nothing more.
  // Why it matters: Haiku's BWindow quits the application on Command+Q,
  // a fake shortcut that RemoveShortcut('Q', B_COMMAND_KEY) turns off;
  // programs that must not quit that way (a kiosk, an editor that asks
  // first) rely on it.
  //
  // Given
  const TestEnvironment environment;
  QuitCountingApp app;
  Driver driver(app);
  auto owned = std::make_unique<Window>(gfx::Rect{100, 100, 200, 180}, "Quit");
  (void)owned->use_backend(std::make_unique<PixelBackend>());
  owned->add_child(std::make_unique<View>(gfx::Rect{0, 0, 100, 80}, "content",
                                          follow_all, ViewFlags()));
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());

  // When
  ASSERT_TRUE(driver.key('q', Modifier::command).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const int first = app.shortcut_quits;
  std::expected<void, Error> removed;
  std::expected<void, Error> removed_again;
  (void)driver.window("Quit").find("content").run([&](View& view) {
    removed = view.window()->remove_shortcut('q', Modifier::command);
    removed_again = view.window()->remove_shortcut('q', Modifier::command);
  });
  ASSERT_TRUE(driver.key('q', Modifier::command).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const int second = app.shortcut_quits;
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(first, 1);
  EXPECT_TRUE(removed.has_value());
  ASSERT_FALSE(removed_again.has_value());
  EXPECT_EQ(removed_again.error().code, ErrorCode::not_found);
  EXPECT_EQ(second, 1);
}

// A handler that counts the messages it gets.
class CountingHandler : public Handler {
 public:
  explicit CountingHandler(std::atomic<int>& received)
      : Handler("counting"), received_(received) {}

  void message_received(Message* /*unused*/) override { received_++; }

 private:
  std::atomic<int>& received_;
};

TEST(WindowMiscTest, AShortcutOutlivesItsTargetHandler) {
  // What is tested: A window with a handler of its own (no view) as the
  // target of the shortcut Command+T: the keys typed; the handler taken
  // out of the window and destroyed, and the keys typed again.
  // Success criteria: The first Command+T reaches the handler; the second
  // sends nothing and reads no destroyed handler (the sanitizer build
  // would stop there).
  // Why it matters: Open question 18 of the defect analysis
  // 2026-12-19T12-40-14: the shortcut kept the pointer to a handler that
  // remove_handler() had released; the next key read the destroyed object (a
  // heap use after free). Only views took their shortcuts with them.
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-misc-test");
  Driver driver(app);
  std::atomic<int> received = 0;
  auto handler = std::make_unique<CountingHandler>(received);
  auto owned =
      std::make_unique<Window>(gfx::Rect{100, 100, 200, 180}, "Shortcut");
  (void)owned->use_backend(std::make_unique<PixelBackend>());
  owned->add_child(std::make_unique<View>(gfx::Rect{0, 0, 100, 80}, "content",
                                          follow_all, ViewFlags()));
  owned->add_handler(handler.get());
  owned->add_shortcut('T', Modifier::command,
                      std::make_unique<Message>(four_char_code("TARG")),
                      handler.get());
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());

  // When
  ASSERT_TRUE(driver.key('t', Modifier::command).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const int first = received;
  (void)driver.window("Shortcut").find("content").run([&](View& view) {
    (void)view.window()->remove_handler(handler.get());
    handler.reset();
  });
  ASSERT_TRUE(driver.key('t', Modifier::command).has_value());
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const int second = received;
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(first, 1);
  EXPECT_EQ(second, 1);
}

TEST(WindowMiscTest, ATitleMayBePartOfTheOldOne) {
  // What is tested: A shown window titled "ABC" on the headless platform:
  // set_title() with the last two characters of its own title().
  // Success criteria: The window's title and the platform window's are
  // both "BC".
  // Why it matters: Finding 14 of the defect analysis 2026-12-19T12-40-14: the
  // window took the new title over and then gave the platform the caller's
  // view, which now showed the moved characters ("C").
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-misc-test");
  Driver driver(app);
  auto owned = std::make_unique<Window>(gfx::Rect{100, 100, 200, 180}, "ABC");
  (void)owned->use_backend(std::make_unique<PixelBackend>());
  owned->add_child(std::make_unique<View>(gfx::Rect{0, 0, 100, 80}, "content",
                                          follow_all, ViewFlags()));
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  std::string title;

  // When
  (void)driver.window("ABC").find("content").run([&](View& view) {
    Window* target = view.window();
    target->set_title(std::string_view(target->title()).substr(1));
    title = target->title();
  });
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const auto windows = driver.platform().windows();
  const std::string native = windows.empty() ? "" : windows[0]->title();
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(title, "BC");
  EXPECT_EQ(native, "BC");
}

// A view that needs the pulse and counts it.
class PulsingView : public View {
 public:
  PulsingView()
      : View({0, 0, 10, 10}, "pulsing", follow_left_top,
             ViewFlag::pulse_needed) {}

  void pulse() override { pulses++; }

  int pulses = 0;
};

TEST(WindowMiscTest, PulseRatesAndSizeLimitsAreKeptAsGiven) {
  // What is tested: On the thread of a window with a view that needs the
  // pulse: set_pulse_rate() of -1, of 0 and of 100 ms, the pulse then
  // given by the test clock; set_type() to document and back to titled;
  // size_limits().
  // Success criteria: A negative rate (a programming error, asserted, so
  // tried only without assertions; API consistency analysis
  // 2026-12-16T15-02-14, finding 61) is refused and the rate stays; 0 stops the
  // pulse; 100 ms starts it again for the view that needs it, which pulses
  // after 100 ms; set_type(titled) gives the titled look and the normal feel
  // back; size_limits() gives the limits.
  // Why it matters: Haiku's BWindow::SetPulseRate() restarts the pulse
  // for views that need it (a clock, a blinking caret).
  //
  // Given
  const TestEnvironment environment;
  Application app("application/x-vnd.ngui-window-misc-test");
  Driver driver(app);
  auto owned = std::make_unique<Window>(gfx::Rect{100, 100, 200, 180}, "Pulse");
  (void)owned->use_backend(std::make_unique<PixelBackend>());
  owned->add_child(std::make_unique<PulsingView>());
  owned->set_size_limits(50, 500, 40, 400);
  owned->show();
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver.wait_for_idle().has_value());
  const auto with_window = [&driver](auto work) {
    (void)driver.window("Pulse").find("pulsing").run(
        [&work](View& view) { work(view); });
    (void)driver.wait_for_idle();
  };
  Clock::Time refused{};
  WindowLook look = WindowLook::no_border;
  WindowFeel feel = WindowFeel::modal_all;
  float min_width = -1;
  float max_width = -1;
  float min_height = -1;
  float max_height = -1;
  int pulses = 0;

  // When
  with_window([&](View& view) {
    Window& target = *view.window();
#ifdef NDEBUG
    target.set_pulse_rate(Clock::Time(-1));
#endif
    refused = target.pulse_rate();
    target.set_pulse_rate(Clock::Time::zero());
    target.set_pulse_rate(std::chrono::milliseconds(100));
    target.set_type(WindowType::document);
    target.set_type(WindowType::titled);
    look = target.window_look();
    feel = target.feel();
    min_width = target.size_limits().min_width;
    max_width = target.size_limits().max_width;
    min_height = target.size_limits().min_height;
    max_height = target.size_limits().max_height;
  });
  ASSERT_TRUE(driver.advance(std::chrono::milliseconds(100)).has_value());
  with_window([&pulses](View& view) {
    pulses = dynamic_cast<PulsingView&>(view).pulses;
  });
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(refused, std::chrono::milliseconds(500));
  EXPECT_EQ(look, WindowLook::titled);
  EXPECT_EQ(feel, WindowFeel::normal);
  EXPECT_EQ(min_width, 50.0F);
  EXPECT_EQ(max_width, 500.0F);
  EXPECT_EQ(min_height, 40.0F);
  EXPECT_EQ(max_height, 400.0F);
  EXPECT_GE(pulses, 1);
}

constexpr std::uint32_t msg_count_popups = four_char_code("CPOP");

// A window with one open popup that answers msg_count_popups with the int32
// "count" of its open popups.
class PopupCountingWindow : public Window {
 public:
  PopupCountingWindow() : Window({100, 100, 200, 180}, "Counting") {
    (void)use_backend(std::make_unique<PixelBackend>());
    (void)open_popup(std::make_unique<View>(
        gfx::Rect{120, 120, 160, 150}, "popup", follow_left_top, ViewFlags()));
  }

  void message_received(Message* message) override {
    if (message->what != msg_count_popups) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_reply);
    (void)reply.add_int32("count", count_popups());
    (void)message->send_reply(reply);
  }
};

TEST(WindowMiscTest, QuitFromAnotherThreadIsIgnored) {
  // What is tested: quit() of a running window with an open popup, called
  // from the test thread, which is not the window's.
  // Success criteria: Without assertions the call does nothing: the window
  // still answers and its popup is still open; a quit request through its
  // messenger then ends it. With assertions the call stops the program.
  // Why it matters: quit() belongs to the window's thread. Looper::quit()
  // ignored the call from another thread, but Window::quit() went on to
  // close the popups, the menus and a drag on the calling thread, a data
  // race with the window's dispatch; a programming error is ignored as a
  // whole (ADR-138).
  //
  // Given
  auto owned = std::make_unique<PopupCountingWindow>();
  Window* const raw = owned.get();
  const Messenger window = *Looper::run(std::move(owned));

#ifdef NDEBUG
  // When
  raw->quit();
  Message reply;
  const bool answered =
      window.send_message(Message(msg_count_popups), &reply, 5s).has_value();

  // Then
  EXPECT_TRUE(answered);
  EXPECT_EQ(reply.get_int32("count", -1), 1);
#else
  // When / Then
  EXPECT_DEATH(raw->quit(), "from another thread");
#endif
  (void)window.send_message(msg_quit_requested);
  EXPECT_TRUE(window.wait_for_looper_quit(5s).has_value());
}

}  // namespace
