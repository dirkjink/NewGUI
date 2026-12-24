/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The window's smaller conveniences of Haiku's BWindow: moving and
// resizing by an amount, centering, converting to and from the screen,
// the feel queries, updates held back, the views' pulse and the view the
// mouse was last over.

#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"
#include "support/running_screens.hpp"
#include "support/scoped_default.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/text_view.hpp>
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
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

// A view that counts its pulse() calls.
class PulseView : public View {
 public:
  PulseView(gfx::Rect frame, std::string_view name, ViewFlags flags,
            std::atomic<int>& pulses)
      : View(frame, name, follow_left_top, flags), pulses_(pulses) {}

  void pulse() override { pulses_++; }

 private:
  std::atomic<int>& pulses_;
};

// A view that ends itself at its first pulse: it takes its sibling
// "doomed" and itself out of the window and destroys both.
class EndsAtItsPulse : public View {
 public:
  EndsAtItsPulse(gfx::Rect frame, std::atomic<int>& pulses)
      : View(frame, "ending", follow_left_top,
             ViewFlag::will_draw | ViewFlag::pulse_needed),
        pulses_(pulses) {}

  void pulse() override {
    pulses_++;
    if (View* doomed = parent()->find_view("doomed")) {
      (void)doomed->remove_self();
    }
    // the last statement: the view is destroyed with the owner returned
    (void)remove_self();
  }

 private:
  std::atomic<int>& pulses_;
};

// A view that counts what the window tells its views: that it was
// activated, that the colors changed and that the look changed. One that
// \a ends takes its sibling "doomed" and itself out of the window then and
// destroys both.
class ToldOfTheWindow : public View {
 public:
  ToldOfTheWindow(gfx::Rect frame, std::string_view name, bool ends,
                  std::atomic<int>& told)
      : View(frame, name, follow_left_top, ViewFlag::will_draw),
        ends_(ends),
        told_(told) {}

  void window_activated(bool /*active*/) override { told(); }

  void message_received(Message* message) override {
    if (message->what == msg_colors_updated ||
        message->what == msg_look_changed) {
      told();
      return;
    }
    View::message_received(message);
  }

 private:
  void told() {
    told_++;
    if (!ends_) {
      return;
    }
    if (View* doomed = parent()->find_view("doomed")) {
      (void)doomed->remove_self();
    }
    // the last statement: the view is destroyed with the owner returned
    (void)remove_self();
  }

  bool ends_;
  std::atomic<int>& told_;
};

// The application on the headless platform, a screen of 1920 × 1080 whose
// top 30 pixels are a panel, and the window "Place" at 100, 100 of
// 200 × 100 with a view "pulsing" (ViewFlag::pulse_needed) and a view
// "still" without it.
class PlaceApp {
 public:
  PlaceApp() : app_("application/x-vnd.ngui-window-placement-test") {
    HeadlessPlatform::Options options;
    options.usable = {0, 30, 1920, 1080};
    (void)app_.use_platform(std::make_unique<HeadlessPlatform>(options));
    driver_ = std::make_unique<Driver>(app_);
    auto window = std::make_unique<Window>(gfx::Rect{100, 100, 300, 200},
                                           "Place", WindowLook::titled);
    (void)window->use_backend(std::make_unique<PixelBackend>());
    window->add_child(std::make_unique<PulseView>(
        gfx::Rect{0, 0, 100, 100}, "pulsing",
        ViewFlag::will_draw | ViewFlag::pulse_needed, pulses_));
    window->add_child(std::make_unique<PulseView>(gfx::Rect{100, 0, 200, 100},
                                                  "still", ViewFlag::will_draw,
                                                  still_pulses_));
    window->show();
    window_ = *Looper::run(std::move(window));
    (void)driver_->wait_for_idle();
  }

  ~PlaceApp() {
    (void)window_.send_message(msg_quit_requested);
    EXPECT_TRUE(window_.wait_for_looper_quit(5s).has_value());
    driver_.reset();
  }
  PlaceApp(const PlaceApp&) = delete;
  PlaceApp& operator=(const PlaceApp&) = delete;
  PlaceApp(PlaceApp&&) = delete;
  PlaceApp& operator=(PlaceApp&&) = delete;

  Driver& drive() { return *driver_; }

  // Runs \a work with the window on its thread and waits until idle.
  template <typename Work>
  void on_window(Work work) {
    (void)driver_->window("Place").find("pulsing").run(
        [&work](View& view) { work(*view.window()); });
    (void)driver_->wait_for_idle();
  }

  int pulses() const { return pulses_; }

  int still_pulses() const { return still_pulses_; }

 private:
  TestEnvironment environment_;
  Application app_;
  std::unique_ptr<Driver> driver_;
  Messenger window_;
  std::atomic<int> pulses_ = 0;
  std::atomic<int> still_pulses_ = 0;
};

TEST(WindowPlacementTest, WindowsMoveCenterAndConvert) {
  // What is tested: A window of 200 × 100 at 100, 100: move_by(10, 20);
  // resize_by(50, -10); resize_by() beyond its size limits; center_in() a
  // rectangle of odd width; center_on_screen() with a panel on top;
  // convert_to_screen() and convert_from_screen() of a point and a rectangle.
  // Success criteria: The frame moves to 110, 120, grows to 250 × 90 and
  // stops at the limits (300 × 120); it is centered on whole pixels
  // (half a pixel rounded) in the rectangle and in the part of the screen
  // below the panel; the conversions add and take off the frame's
  // corner, and the platform window follows.
  // Why it matters: Haiku's code places its windows so (MoveBy(),
  // CenterOnScreen() for dialogs); a dialog under the panel or on half
  // pixels would look wrong.
  //
  // Given
  PlaceApp app;
  gfx::Rect moved{};
  gfx::Rect grown{};
  gfx::Rect limited{};
  gfx::Rect in_rect{};
  gfx::Rect on_screen{};
  gfx::Point to_screen{};
  gfx::Point from_screen{};
  gfx::Rect rect_to_screen{};
  gfx::Rect rect_from_screen{};

  // When
  app.on_window([&](Window& window) {
    window.move_by(10, 20);
    moved = window.frame();
    window.resize_by(50, -10);
    grown = window.frame();
    window.set_size_limits(10, 300, 10, 120);
    window.resize_by(500, 500);
    limited = window.frame();
    window.resize_to(250, 90);
    window.center_in({0, 0, 1001, 500});
    in_rect = window.frame();
    window.center_on_screen();
    on_screen = window.frame();
    to_screen = window.convert_to_screen(gfx::Point{5, 6});
    from_screen = window.convert_from_screen(to_screen);
    rect_to_screen = window.convert_to_screen(gfx::Rect{1, 2, 3, 4});
    rect_from_screen = window.convert_from_screen(rect_to_screen);
  });
  const gfx::Rect platform_frame = app.drive().window("Place").frame();

  // Then
  EXPECT_EQ(moved, (gfx::Rect{110, 120, 310, 220}));
  EXPECT_EQ(grown, (gfx::Rect{110, 120, 360, 210}));
  EXPECT_EQ(limited, (gfx::Rect{110, 120, 410, 240}));
  // (1001 - 250) / 2 = 375.5, (500 - 90) / 2 = 205
  EXPECT_EQ(in_rect, (gfx::Rect{376, 205, 626, 295}));
  // 30 + (1050 - 90) / 2 = 510
  EXPECT_EQ(on_screen, (gfx::Rect{835, 510, 1085, 600}));
  EXPECT_EQ(to_screen, (gfx::Point{840, 516}));
  EXPECT_EQ(from_screen, (gfx::Point{5, 6}));
  EXPECT_EQ(rect_to_screen, (gfx::Rect{836, 512, 838, 514}));
  EXPECT_EQ(rect_from_screen, (gfx::Rect{1, 2, 3, 4}));
  EXPECT_EQ(platform_frame, on_screen);
}

TEST(WindowPlacementTest, AWindowOffEveryScreenCountsAsOnThePrimaryOne) {
  // What is tested: center_on_screen() of a window 100 × 100 off every screen,
  //   with the screens (0, 0, 800, 600) and (1000, 0, 1800, 600), the second
  //   the primary one; the same of a window on the first screen.
  // Success criteria: The first window is centered on the primary screen, at
  //   (1350, 250), the second on its own, at (350, 250).
  // Why it matters: Alerts already chose the primary screen, windows and
  //   menus the first one the system named, which may be any.
  //
  // Given
  const RunningScreens screens(
      {{.frame = {0, 0, 800, 600}, .scale = 1, .primary = false},
       {.frame = {1000, 0, 1800, 600}, .scale = 1, .primary = true}});
  Window off({5000, 5000, 5100, 5100}, "off");
  Window on({10, 10, 110, 110}, "on");

  // When
  off.center_on_screen();
  on.center_on_screen();

  // Then
  EXPECT_EQ(off.frame().left_top(), (gfx::Point{1350, 250}));
  EXPECT_EQ(on.frame().left_top(), (gfx::Point{350, 250}));
}

TEST(WindowPlacementTest, TheFeelTellsModalAndFloating) {
  // What is tested: is_modal() and is_floating() of a normal window, then
  // of the same window made modal (set_feel()).
  // Success criteria: It is modal only with the modal feel; it never
  // floats (there are no floating feels).
  // Why it matters: Haiku's code asks so instead of comparing feels.
  //
  // Given
  PlaceApp app;
  bool normal_modal = true;
  bool normal_floating = true;
  bool modal_modal = false;
  bool modal_floating = true;

  // When
  app.on_window([&](Window& window) {
    normal_modal = window.is_modal();
    normal_floating = window.is_floating();
    window.set_feel(WindowFeel::modal_app);
    modal_modal = window.is_modal();
    modal_floating = window.is_floating();
    window.set_feel(WindowFeel::normal);
  });

  // Then
  EXPECT_FALSE(normal_modal);
  EXPECT_FALSE(normal_floating);
  EXPECT_TRUE(modal_modal);
  EXPECT_FALSE(modal_floating);
}

TEST(WindowPlacementTest, UpdatesWaitWhileDisabled) {
  // What is tested: A view invalidated after disable_updates(), the
  // window waited for; another invalidation; then enable_updates(), and
  // once more without a change.
  // Success criteria: No frame is drawn while updates are disabled; one
  // frame (for both changes) follows enable_updates(); a second
  // enable_updates() draws nothing.
  // Why it matters: Haiku's code disables updates around many changes so
  // that they show at once instead of frame by frame.
  //
  // Given
  PlaceApp app;
  std::uint64_t before = 0;
  std::uint64_t while_disabled = 0;
  std::uint64_t after_enabled = 0;
  std::uint64_t after_second = 0;

  // When
  app.on_window([&](Window& window) {
    before = window.frame_count();
    window.disable_updates();
    window.find_view("pulsing")->invalidate();
  });
  app.on_window(
      [&](Window& window) { window.find_view("still")->invalidate(); });
  app.on_window([&](Window& window) {
    while_disabled = window.frame_count();
    window.enable_updates();
  });
  app.on_window([&](Window& window) {
    after_enabled = window.frame_count();
    window.enable_updates();
  });
  app.on_window([&](Window& window) { after_second = window.frame_count(); });

  // Then
  EXPECT_GT(before, 0U);
  EXPECT_EQ(while_disabled, before);
  EXPECT_EQ(after_enabled, before + 1);
  EXPECT_EQ(after_second, after_enabled);
}

TEST(WindowPlacementTest, ViewTransactionsHoldTheFramesBack) {
  // What is tested: begin_view_transaction(), a view invalidated and the
  // window waited for, another invalidation, end_view_transaction(); then
  // needs_update() of a window right after an invalidation and after its
  // frame. flush() and sync() in between.
  // Success criteria: in_view_transaction() is true between the two; no
  // frame is drawn during the transaction, while needs_update() is true;
  // one frame follows its end. needs_update() is true right after an
  // invalidation and false once the frame is drawn.
  // Why it matters: Haiku's code groups changes to several views in a
  // transaction so that they show together.
  //
  // Given
  PlaceApp app;
  std::uint64_t before = 0;
  std::uint64_t during = 0;
  std::uint64_t after = 0;
  bool inside = false;
  bool needs_during = false;
  bool outside = true;
  bool needs_after_invalidate = false;
  bool needs_after_frame = true;

  // When
  app.on_window([&](Window& window) {
    before = window.frame_count();
    window.begin_view_transaction();
    window.find_view("pulsing")->invalidate();
    window.flush();
  });
  app.on_window([&](Window& window) {
    window.find_view("still")->invalidate();
    window.sync();
    inside = window.in_view_transaction();
    needs_during = window.needs_update();
    during = window.frame_count();
    window.end_view_transaction();
    outside = window.in_view_transaction();
  });
  app.on_window([&](Window& window) {
    after = window.frame_count();
    window.find_view("pulsing")->invalidate();
    needs_after_invalidate = window.needs_update();
  });
  app.on_window(
      [&](Window& window) { needs_after_frame = window.needs_update(); });

  // Then
  EXPECT_TRUE(inside);
  EXPECT_TRUE(needs_during);
  EXPECT_EQ(during, before);
  EXPECT_FALSE(outside);
  EXPECT_EQ(after, before + 1);
  EXPECT_TRUE(needs_after_invalidate);
  EXPECT_FALSE(needs_after_frame);
}

TEST(WindowPlacementTest, MoveOnScreenBringsTheWindowBack) {
  // What is tested: move_on_screen() of the window of 200 × 100 (frame of
  // the window system unknown: a border of 5 around it, as Haiku's
  // fallback) on a screen of 1920 × 1080 with a panel of 30 on top: partly
  // off at the right; partly off with move_if_partially_offscreen; wholly
  // off with it; larger than the screen with it; larger with
  // do_not_resize_to_fit and move_if_partially_offscreen.
  // Success criteria: Partly off without the flag, it is centered below
  // the panel; with the flag, moved just so far that its frame ends at the
  // right edge; wholly off, centered; too large, shrunk to the screen
  // without the panel (frame included) and placed at its left top; with
  // do_not_resize_to_fit it keeps its size and goes to that corner too.
  // Why it matters: Haiku's programs call MoveOnScreen() after restoring a
  // saved position that may lie on a screen that is gone.
  //
  // Given
  PlaceApp app;
  gfx::Rect centered{};
  gfx::Rect moved{};
  gfx::Rect away{};
  gfx::Rect shrunk{};
  gfx::Rect kept{};
  const MoveOnScreenFlags partly =
      MoveOnScreenFlag::move_if_partially_offscreen;

  // When
  app.on_window([&](Window& window) {
    window.move_to({1800, 500});
    window.move_on_screen();
    centered = window.frame();
    window.move_to({1800, 500});
    window.move_on_screen(partly);
    moved = window.frame();
    window.move_to({5000, 5000});
    window.move_on_screen(partly);
    away = window.frame();
    window.move_to({0, 40});
    window.resize_to(3000, 2000);
    window.move_on_screen(partly);
    shrunk = window.frame();
    window.resize_to(3000, 2000);
    window.move_to({100, 100});
    window.move_on_screen(partly | MoveOnScreenFlag::do_not_resize_to_fit);
    kept = window.frame();
  });

  // Then
  // (1920 - 200) / 2 = 860, 30 + (1050 - 100) / 2 = 505
  EXPECT_EQ(centered, (gfx::Rect{860, 505, 1060, 605}));
  // the frame (5 wide) ends at 1920: 1920 - 210 + 5 = 1715
  EXPECT_EQ(moved, (gfx::Rect{1715, 500, 1915, 600}));
  EXPECT_EQ(away, (gfx::Rect{860, 505, 1060, 605}));
  // the frame fills 0..1920 × 30..1080
  EXPECT_EQ(shrunk, (gfx::Rect{5, 35, 1915, 1075}));
  // it reaches over the right and bottom edges: its frame goes to the
  // left top corner below the panel, at its size
  EXPECT_EQ(kept, (gfx::Rect{5, 35, 3005, 2035}));
}

TEST(WindowPlacementTest, MoveOnScreenBringsEveryEdgeBack) {
  // What is tested: move_on_screen(move_if_partially_offscreen) of the
  // window of 200 × 100 (a border of 5 around it) on a screen of
  // 1920 × 1080 with a panel of 30 on top: partly off at the left, at the
  // bottom and under the panel.
  // Success criteria: Each edge comes back just so far that the frame
  // touches the screen's edge: x = 5 at the left, a bottom of 1075 below,
  // y = 35 under the panel.
  // Why it matters: Haiku's programs restore positions saved on another
  // screen; any side may be off.
  //
  // Given
  PlaceApp app;
  gfx::Rect left{};
  gfx::Rect below{};
  gfx::Rect under_panel{};
  const MoveOnScreenFlags partly =
      MoveOnScreenFlag::move_if_partially_offscreen;

  // When
  app.on_window([&](Window& window) {
    window.move_to({-50, 500});
    window.move_on_screen(partly);
    left = window.frame();
    window.move_to({500, 1050});
    window.move_on_screen(partly);
    below = window.frame();
    window.move_to({500, 10});
    window.move_on_screen(partly);
    under_panel = window.frame();
  });

  // Then
  EXPECT_EQ(left, (gfx::Rect{5, 500, 205, 600}));
  EXPECT_EQ(below, (gfx::Rect{500, 975, 700, 1075}));
  EXPECT_EQ(under_panel, (gfx::Rect{500, 35, 700, 135}));
}

TEST(WindowPlacementTest, TheFrameAroundTheWindowAndItsAlignment) {
  // What is tested: decorator_frame() of the titled window, the window
  // made Bordered and no_border (in the window system's frame, whose size
  // the headless platform does not tell); the decorator settings;
  // is_offscreen_window(); set_window_alignment() valid and with an offset not
  // below its step, and get_window_alignment().
  // Success criteria: The frame is the content with a border of 5, 1 and
  // none, as Haiku's fallback; the decorator settings are not_supported;
  // the window is no offscreen window; the alignment is kept as set and a
  // wrong one is invalid_argument and changes nothing.
  // Why it matters: Haiku's code places windows by the frame around them
  // and asks for these when it is ported.
  //
  // Given
  PlaceApp app;
  gfx::Rect titled{};
  gfx::Rect bordered{};
  gfx::Rect none{};
  std::expected<void, Error> set_settings;
  std::expected<void, Error> get_settings;
  bool offscreen = true;
  std::expected<void, Error> aligned;
  std::expected<void, Error> wrong;
  WindowAlignmentInfo initial;
  WindowAlignmentInfo alignment;

  // When
  app.on_window([&](Window& window) {
    titled = window.decorator_frame();
    window.set_look(WindowLook::bordered);
    bordered = window.decorator_frame();
    window.set_look(WindowLook::no_border);
    none = window.decorator_frame();
    Message settings;
    (void)settings.add_float("tab location", 20);
    set_settings = window.set_decorator_settings(settings);
    get_settings = window.get_decorator_settings(&settings);
    offscreen = ngui::Window::is_offscreen_window();
    initial = window.get_window_alignment();
    aligned =
        window.set_window_alignment(WindowAlignment::pixel, 8, 2, 4, 0, 16);
    wrong = window.set_window_alignment(WindowAlignment::byte, 8, 8);
    alignment = window.get_window_alignment();
  });

  // Then
  EXPECT_EQ(titled, (gfx::Rect{95, 95, 305, 205}));
  EXPECT_EQ(bordered, (gfx::Rect{99, 99, 301, 201}));
  EXPECT_EQ(none, (gfx::Rect{100, 100, 300, 200}));
  ASSERT_FALSE(set_settings.has_value());
  EXPECT_EQ(set_settings.error().code, ErrorCode::not_supported);
  ASSERT_FALSE(get_settings.has_value());
  EXPECT_EQ(get_settings.error().code, ErrorCode::not_supported);
  EXPECT_FALSE(offscreen);
  EXPECT_EQ(initial, WindowAlignmentInfo{});
  EXPECT_TRUE(aligned.has_value());
  ASSERT_FALSE(wrong.has_value());
  EXPECT_EQ(wrong.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(alignment, (WindowAlignmentInfo{WindowAlignment::pixel, 8, 2, 4, 0,
                                            16, 0, 0, 0}));
}

TEST(WindowPlacementTest, AViewMayEndItselfInItsPulse) {
  // What is tested: The window "Place" with two more views before
  // "pulsing": "ending", which at its pulse removes and destroys the next
  // view "doomed" (a pulsing view too) and then itself, with a child of
  // its own; two pulses of 500 ms.
  // Success criteria: "ending" pulses once and is gone with "doomed",
  // which never pulses; "pulsing" behind them pulses in the same round and
  // in the next.
  // Why it matters: Finding 1 of the defect analysis 2026-12-19T12-40-14: the
  // walk over the views went on with the view after its pulse() (a heap use
  // after free for a view that ended there, as a display that ran out does).
  //
  // Given
  PlaceApp app;
  std::atomic<int> ending_pulses = 0;
  std::atomic<int> doomed_pulses = 0;
  app.on_window([&](Window& window) {
    View* pulsing = window.find_view("pulsing");
    View* ending = window.add_child(std::make_unique<EndsAtItsPulse>(
                                        gfx::Rect{0, 0, 10, 10}, ending_pulses),
                                    pulsing);
    ending->add_child(std::make_unique<PulseView>(
        gfx::Rect{0, 0, 5, 5}, "inner",
        ViewFlag::will_draw | ViewFlag::pulse_needed, ending_pulses));
    window.add_child(
        std::make_unique<PulseView>(
            gfx::Rect{10, 0, 20, 10}, "doomed",
            ViewFlag::will_draw | ViewFlag::pulse_needed, doomed_pulses),
        pulsing);
  });

  // When
  (void)app.drive().advance(500ms);
  const int first_round = app.pulses();
  bool ending_left = true;
  bool doomed_left = true;
  app.on_window([&](Window& window) {
    ending_left = window.find_view("ending") != nullptr;
    doomed_left = window.find_view("doomed") != nullptr;
  });
  (void)app.drive().advance(500ms);

  // Then
  EXPECT_EQ(ending_pulses, 1);
  EXPECT_EQ(doomed_pulses, 0);
  EXPECT_FALSE(ending_left);
  EXPECT_FALSE(doomed_left);
  EXPECT_EQ(first_round, 1);
  EXPECT_EQ(app.pulses(), 2);
}

TEST(WindowPlacementTest, AViewMayEndItselfWhenToldOfTheWindow) {
  // What is tested: Three times, a view "ending" with a child "inner" and,
  // after it, a sibling "doomed" are added to the window; then the window
  // hears msg_window_activated, msg_colors_updated or msg_look_changed. At
  // that, "ending" takes "doomed" and itself out of the window and
  // destroys both.
  // Success criteria: "ending" is told once each time, "inner" and "doomed"
  // never; both are gone from the window afterwards, and nothing reads a
  // destroyed view (the sanitizer build would stop there).
  // Why it matters: Systemic pattern 1 of the defect analysis
  // 2026-12-19T12-40-14: as the pulse (finding 1), these three walks called a
  // hook of each view from inside the walk over the tree and went on with the
  // children of a view the hook had destroyed (a heap use after free). A view
  // that closes itself when the window loses the activation does just that.
  //
  // Given
  PlaceApp app;
  std::atomic<int> ending_told = 0;
  std::atomic<int> others_told = 0;
  int left = 0;

  // When
  for (const std::uint32_t what :
       {msg_window_activated, msg_colors_updated, msg_look_changed}) {
    app.on_window([&](Window& window) {
      View* parent = window.find_view("pulsing");
      View* ending = window.add_child(
          std::make_unique<ToldOfTheWindow>(gfx::Rect{0, 0, 10, 10}, "ending",
                                            true, ending_told),
          parent);
      ending->add_child(std::make_unique<ToldOfTheWindow>(
          gfx::Rect{0, 0, 5, 5}, "inner", false, others_told));
      window.add_child(
          std::make_unique<ToldOfTheWindow>(gfx::Rect{10, 0, 20, 10}, "doomed",
                                            false, others_told),
          parent);
      Message message(what);
      (void)message.add_bool("active", false);
      (void)Messenger(&window).send_message(message);
    });
    app.on_window([&](Window& window) {
      left += window.find_view("ending") != nullptr ? 1 : 0;
      left += window.find_view("doomed") != nullptr ? 1 : 0;
    });
  }

  // Then
  EXPECT_EQ(ending_told, 3);
  EXPECT_EQ(others_told, 0);
  EXPECT_EQ(left, 0);
}

TEST(WindowPlacementTest, ViewsThatNeedItGetThePulse) {
  // What is tested: The window's pulse with the default rate over two
  // half seconds; at 100 ms over three tenths; after the view gave up
  // ViewFlag::pulse_needed; after it took it back; set_pulse_rate(0).
  // Success criteria: Only the view with the flag pulses: once per
  // 500 ms, then per 100 ms; without the flag nothing; with it again it
  // pulses again; at rate 0 nothing.
  // Why it matters: Haiku's views animate with pulse() (B_PULSE_NEEDED);
  // a window without such views must not wake up for nothing.
  //
  // Given
  PlaceApp app;
  Clock::Time default_rate{};
  app.on_window([&](Window& window) { default_rate = window.pulse_rate(); });

  // When
  (void)app.drive().advance(500ms);
  (void)app.drive().advance(500ms);
  const int at_default = app.pulses();
  app.on_window([](Window& window) { window.set_pulse_rate(100ms); });
  for (int i = 0; i < 3; i++) {
    (void)app.drive().advance(100ms);
  }
  const int at_tenth = app.pulses() - at_default;
  app.on_window([](Window& window) {
    View* view = window.find_view("pulsing");
    view->set_flags(view->flags() & ~ViewFlags(ViewFlag::pulse_needed));
  });
  for (int i = 0; i < 3; i++) {
    (void)app.drive().advance(100ms);
  }
  const int without_flag = app.pulses() - at_default - at_tenth;
  app.on_window([](Window& window) {
    View* view = window.find_view("pulsing");
    view->set_flags(view->flags() | ViewFlag::pulse_needed);
  });
  (void)app.drive().advance(100ms);
  const int flag_again = app.pulses() - at_default - at_tenth - without_flag;
  app.on_window(
      [](Window& window) { window.set_pulse_rate(Clock::Time::zero()); });
  const int before_stopped = app.pulses();
  (void)app.drive().advance(1s);
  const int stopped = app.pulses() - before_stopped;

  // Then
  EXPECT_EQ(default_rate, Clock::Time(500ms));
  EXPECT_EQ(at_default, 2);
  EXPECT_EQ(at_tenth, 3);
  EXPECT_EQ(without_flag, 0);
  EXPECT_EQ(flag_again, 1);
  EXPECT_EQ(stopped, 0);
  EXPECT_EQ(app.still_pulses(), 0);
}

// A text view that counts its pulse() calls.
class PulseTextView : public widgets::TextView {
 public:
  explicit PulseTextView(std::atomic<int>& pulses)
      : widgets::TextView(gfx::Rect{0, 0, 200, 100}, "text",
                          gfx::Rect{0, 0, 200, 100}),
        pulses_(pulses) {}

  void pulse() override { pulses_++; }

 private:
  std::atomic<int>& pulses_;
};

TEST(WindowPlacementTest, TextViewsNeedNoPulse) {
  // What is tested: The default flags of a text view; a window with a
  // text view whose pulse() counts, over two seconds; the same after it
  // took ViewFlag::pulse_needed.
  // Success criteria: The flags are will_draw without pulse_needed; the
  // window sends no pulse; with the flag the view pulses every 500 ms.
  // Why it matters: The caret blinks on a timer of its own; with Haiku's
  // B_PULSE_NEEDED every window with a text field woke up twice a second
  // for nothing. A subclass that wants pulse() still gets it.
  //
  // Given
  const TestEnvironment environment;
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  Application app("application/x-vnd.ngui-window-placement-test");
  Driver driver(app);
  std::atomic<int> pulses = 0;
  auto window = std::make_unique<Window>(gfx::Rect{100, 100, 300, 200}, "Text",
                                         WindowLook::titled);
  (void)window->use_backend(std::make_unique<PixelBackend>());
  window->add_child(std::make_unique<PulseTextView>(pulses));
  window->show();
  const Messenger messenger = *Looper::run(std::move(window));
  (void)driver.wait_for_idle();
  ViewFlags flags;

  // When
  (void)driver.window("Text").find("text").run(
      [&flags](View& view) { flags = view.flags(); });
  (void)driver.advance(1s);
  (void)driver.advance(1s);
  const int without_flag = pulses;
  (void)driver.window("Text").find("text").run([](View& view) {
    view.set_flags(view.flags() | ViewFlag::pulse_needed);
  });
  (void)driver.wait_for_idle();
  (void)driver.advance(500ms);
  (void)driver.advance(500ms);
  const int with_flag = pulses - without_flag;
  (void)messenger.send_message(msg_quit_requested);
  EXPECT_TRUE(messenger.wait_for_looper_quit(5s).has_value());

  // Then
  EXPECT_EQ(flags, ViewFlags(ViewFlag::will_draw));
  EXPECT_EQ(without_flag, 0);
  EXPECT_EQ(with_flag, 2);
}

TEST(WindowPlacementTest, TheWindowKnowsTheViewTheMouseWasLastOver) {
  // What is tested: last_mouse_moved_view() before the mouse came, after a
  // click in the view "pulsing", after one in "still", and after "still"
  // was removed.
  // Success criteria: nullptr, then "pulsing", then "still", then nullptr
  // again.
  // Why it matters: Haiku's code asks the window which view the mouse is
  // over (tool tips, status lines); a removed view must not be returned.
  //
  // Given
  PlaceApp app;
  bool none_at_first = false;
  std::string after_first;
  std::string after_second;
  bool none_after_removal = false;
  app.on_window([&](Window& window) {
    none_at_first = window.last_mouse_moved_view() == nullptr;
  });

  // When
  ASSERT_TRUE(
      app.drive().click_at(app.drive().window("Place"), {50, 50}).has_value());
  ASSERT_TRUE(app.drive().wait_for_idle().has_value());
  app.on_window([&](Window& window) {
    const View* view = window.last_mouse_moved_view();
    after_first = view != nullptr ? view->name() : "none";
  });
  ASSERT_TRUE(
      app.drive().click_at(app.drive().window("Place"), {150, 50}).has_value());
  ASSERT_TRUE(app.drive().wait_for_idle().has_value());
  app.on_window([&](Window& window) {
    const View* view = window.last_mouse_moved_view();
    after_second = view != nullptr ? view->name() : "none";
    const std::unique_ptr<View> removed =
        window.remove_child(window.find_view("still"));
    none_after_removal = window.last_mouse_moved_view() == nullptr;
  });

  // Then
  EXPECT_TRUE(none_at_first);
  EXPECT_EQ(after_first, "pulsing");
  EXPECT_EQ(after_second, "still");
  EXPECT_TRUE(none_after_removal);
}

}  // namespace
