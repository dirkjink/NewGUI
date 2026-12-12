/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The window's smaller conveniences of Haiku's BWindow: moving and
// resizing by an amount, centering, converting to and from the screen,
// the feel queries, updates held back, the views' pulse and the view the
// mouse was last over.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/looper.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;

// A view that counts its Pulse() calls.
class PulseView : public BView {
 public:
  PulseView(gfx::Rect frame, std::string_view name, BViewFlags flags,
            std::atomic<int>& pulses)
      : BView(frame, name, kFollowLeftTop, flags), fPulses(pulses) {}

  void Pulse() override { fPulses++; }

 private:
  std::atomic<int>& fPulses;
};

// The application on the headless platform, a screen of 1920 × 1080 whose
// top 30 pixels are a panel, and the window "Place" at 100, 100 of
// 200 × 100 with a view "pulsing" (BViewFlag::PulseNeeded) and a view
// "still" without it.
class PlaceApp {
 public:
  PlaceApp() : app_("application/x-vnd.ngui-window-placement-test") {
    HeadlessPlatform::Options options;
    options.usable = {0, 30, 1920, 1080};
    (void)app_.use_platform(std::make_unique<HeadlessPlatform>(options));
    fDriver = std::make_unique<Driver>(app_);
    auto window = std::make_unique<BWindow>(gfx::Rect{100, 100, 300, 200},
                                            "Place", BWindowLook::Titled);
    (void)window->UseBackend(std::make_unique<PixelBackend>());
    window->AddChild(std::make_unique<PulseView>(
        gfx::Rect{0, 0, 100, 100}, "pulsing",
        BViewFlag::WillDraw | BViewFlag::PulseNeeded, fPulses));
    window->AddChild(std::make_unique<PulseView>(gfx::Rect{100, 0, 200, 100},
                                                 "still", BViewFlag::WillDraw,
                                                 fStillPulses));
    window->Show();
    fWindow = *Looper::run(std::move(window));
    (void)fDriver->wait_for_idle();
  }

  ~PlaceApp() {
    (void)fWindow.send_message(msg_quit_requested);
    (void)fWindow.wait_for_looper_quit(5s);
    fDriver.reset();
  }

  Driver& Drive() { return *fDriver; }

  // Runs \a work with the window on its thread and waits until idle.
  template <typename Work>
  void OnWindow(Work work) {
    (void)fDriver->window("Place").find("pulsing").run(
        [&work](BView& view) { work(*view.Window()); });
    (void)fDriver->wait_for_idle();
  }

  int Pulses() const { return fPulses; }

  int StillPulses() const { return fStillPulses; }

 private:
  TestEnvironment fEnvironment;
  Application app_;
  std::unique_ptr<Driver> fDriver;
  Messenger fWindow;
  std::atomic<int> fPulses = 0;
  std::atomic<int> fStillPulses = 0;
};

TEST(WindowPlacementTest, WindowsMoveCenterAndConvert) {
  // What is tested: A window of 200 × 100 at 100, 100: MoveBy(10, 20);
  // ResizeBy(50, -10); ResizeBy() beyond its size limits; CenterIn() a
  // rectangle of odd width; CenterOnScreen() with a panel on top;
  // ConvertToScreen() and ConvertFromScreen() of a point and a rectangle.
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
  gfx::Rect moved;
  gfx::Rect grown;
  gfx::Rect limited;
  gfx::Rect inRect;
  gfx::Rect onScreen;
  gfx::Point toScreen;
  gfx::Point fromScreen;
  gfx::Rect rectToScreen;
  gfx::Rect rectFromScreen;

  // When
  app.OnWindow([&](BWindow& window) {
    window.MoveBy(10, 20);
    moved = window.Frame();
    window.ResizeBy(50, -10);
    grown = window.Frame();
    window.SetSizeLimits(10, 300, 10, 120);
    window.ResizeBy(500, 500);
    limited = window.Frame();
    window.ResizeTo(250, 90);
    window.CenterIn({0, 0, 1001, 500});
    inRect = window.Frame();
    window.CenterOnScreen();
    onScreen = window.Frame();
    toScreen = window.ConvertToScreen(gfx::Point{5, 6});
    fromScreen = window.ConvertFromScreen(toScreen);
    rectToScreen = window.ConvertToScreen(gfx::Rect{1, 2, 3, 4});
    rectFromScreen = window.ConvertFromScreen(rectToScreen);
  });
  const gfx::Rect platformFrame = app.Drive().window("Place").frame();

  // Then
  EXPECT_EQ(moved, (gfx::Rect{110, 120, 310, 220}));
  EXPECT_EQ(grown, (gfx::Rect{110, 120, 360, 210}));
  EXPECT_EQ(limited, (gfx::Rect{110, 120, 410, 240}));
  // (1001 - 250) / 2 = 375.5, (500 - 90) / 2 = 205
  EXPECT_EQ(inRect, (gfx::Rect{376, 205, 626, 295}));
  // 30 + (1050 - 90) / 2 = 510
  EXPECT_EQ(onScreen, (gfx::Rect{835, 510, 1085, 600}));
  EXPECT_EQ(toScreen, (gfx::Point{840, 516}));
  EXPECT_EQ(fromScreen, (gfx::Point{5, 6}));
  EXPECT_EQ(rectToScreen, (gfx::Rect{836, 512, 838, 514}));
  EXPECT_EQ(rectFromScreen, (gfx::Rect{1, 2, 3, 4}));
  EXPECT_EQ(platformFrame, onScreen);
}

TEST(WindowPlacementTest, TheFeelTellsModalAndFloating) {
  // What is tested: IsModal() and IsFloating() of a normal window, then
  // of the same window made modal (SetFeel()).
  // Success criteria: It is modal only with the modal feel; it never
  // floats (there are no floating feels).
  // Why it matters: Haiku's code asks so instead of comparing feels.
  //
  // Given
  PlaceApp app;
  bool normalModal = true;
  bool normalFloating = true;
  bool modalModal = false;
  bool modalFloating = true;

  // When
  app.OnWindow([&](BWindow& window) {
    normalModal = window.IsModal();
    normalFloating = window.IsFloating();
    window.SetFeel(BWindowFeel::ModalApp);
    modalModal = window.IsModal();
    modalFloating = window.IsFloating();
    window.SetFeel(BWindowFeel::Normal);
  });

  // Then
  EXPECT_FALSE(normalModal);
  EXPECT_FALSE(normalFloating);
  EXPECT_TRUE(modalModal);
  EXPECT_FALSE(modalFloating);
}

TEST(WindowPlacementTest, UpdatesWaitWhileDisabled) {
  // What is tested: A view invalidated after DisableUpdates(), the
  // window waited for; another invalidation; then EnableUpdates(), and
  // once more without a change.
  // Success criteria: No frame is drawn while updates are disabled; one
  // frame (for both changes) follows EnableUpdates(); a second
  // EnableUpdates() draws nothing.
  // Why it matters: Haiku's code disables updates around many changes so
  // that they show at once instead of frame by frame.
  //
  // Given
  PlaceApp app;
  std::uint64_t before = 0;
  std::uint64_t whileDisabled = 0;
  std::uint64_t afterEnabled = 0;
  std::uint64_t afterSecond = 0;

  // When
  app.OnWindow([&](BWindow& window) {
    before = window.FrameCount();
    window.DisableUpdates();
    window.FindView("pulsing")->Invalidate();
  });
  app.OnWindow(
      [&](BWindow& window) { window.FindView("still")->Invalidate(); });
  app.OnWindow([&](BWindow& window) {
    whileDisabled = window.FrameCount();
    window.EnableUpdates();
  });
  app.OnWindow([&](BWindow& window) {
    afterEnabled = window.FrameCount();
    window.EnableUpdates();
  });
  app.OnWindow([&](BWindow& window) { afterSecond = window.FrameCount(); });

  // Then
  EXPECT_GT(before, 0u);
  EXPECT_EQ(whileDisabled, before);
  EXPECT_EQ(afterEnabled, before + 1);
  EXPECT_EQ(afterSecond, afterEnabled);
}

TEST(WindowPlacementTest, ViewTransactionsHoldTheFramesBack) {
  // What is tested: BeginViewTransaction(), a view invalidated and the
  // window waited for, another invalidation, EndViewTransaction(); then
  // NeedsUpdate() of a window right after an invalidation and after its
  // frame. Flush() and Sync() in between.
  // Success criteria: InViewTransaction() is true between the two; no
  // frame is drawn during the transaction, while NeedsUpdate() is true;
  // one frame follows its end. NeedsUpdate() is true right after an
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
  bool needsDuring = false;
  bool outside = true;
  bool needsAfterInvalidate = false;
  bool needsAfterFrame = true;

  // When
  app.OnWindow([&](BWindow& window) {
    before = window.FrameCount();
    window.BeginViewTransaction();
    window.FindView("pulsing")->Invalidate();
    window.Flush();
  });
  app.OnWindow([&](BWindow& window) {
    window.FindView("still")->Invalidate();
    window.Sync();
    inside = window.InViewTransaction();
    needsDuring = window.NeedsUpdate();
    during = window.FrameCount();
    window.EndViewTransaction();
    outside = window.InViewTransaction();
  });
  app.OnWindow([&](BWindow& window) {
    after = window.FrameCount();
    window.FindView("pulsing")->Invalidate();
    needsAfterInvalidate = window.NeedsUpdate();
  });
  app.OnWindow(
      [&](BWindow& window) { needsAfterFrame = window.NeedsUpdate(); });

  // Then
  EXPECT_TRUE(inside);
  EXPECT_TRUE(needsDuring);
  EXPECT_EQ(during, before);
  EXPECT_FALSE(outside);
  EXPECT_EQ(after, before + 1);
  EXPECT_TRUE(needsAfterInvalidate);
  EXPECT_FALSE(needsAfterFrame);
}

TEST(WindowPlacementTest, MoveOnScreenBringsTheWindowBack) {
  // What is tested: MoveOnScreen() of the window of 200 × 100 (frame of
  // the window system unknown: a border of 5 around it, as Haiku's
  // fallback) on a screen of 1920 × 1080 with a panel of 30 on top: partly
  // off at the right; partly off with MoveIfPartiallyOffscreen; wholly
  // off with it; larger than the screen with it; larger with
  // DoNotResizeToFit and MoveIfPartiallyOffscreen.
  // Success criteria: Partly off without the flag, it is centered below
  // the panel; with the flag, moved just so far that its frame ends at the
  // right edge; wholly off, centered; too large, shrunk to the screen
  // without the panel (frame included) and placed at its left top; with
  // DoNotResizeToFit it keeps its size and goes to that corner too.
  // Why it matters: Haiku's programs call MoveOnScreen() after restoring a
  // saved position that may lie on a screen that is gone.
  //
  // Given
  PlaceApp app;
  gfx::Rect centered;
  gfx::Rect moved;
  gfx::Rect away;
  gfx::Rect shrunk;
  gfx::Rect kept;
  const BMoveOnScreenFlags partly = BMoveOnScreenFlag::MoveIfPartiallyOffscreen;

  // When
  app.OnWindow([&](BWindow& window) {
    window.MoveTo({1800, 500});
    window.MoveOnScreen();
    centered = window.Frame();
    window.MoveTo({1800, 500});
    window.MoveOnScreen(partly);
    moved = window.Frame();
    window.MoveTo({5000, 5000});
    window.MoveOnScreen(partly);
    away = window.Frame();
    window.MoveTo({0, 40});
    window.ResizeTo(3000, 2000);
    window.MoveOnScreen(partly);
    shrunk = window.Frame();
    window.ResizeTo(3000, 2000);
    window.MoveTo({100, 100});
    window.MoveOnScreen(partly | BMoveOnScreenFlag::DoNotResizeToFit);
    kept = window.Frame();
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

TEST(WindowPlacementTest, TheFrameAroundTheWindowAndItsAlignment) {
  // What is tested: DecoratorFrame() of the titled window, the window
  // made Bordered and NoBorder (in the window system's frame, whose size
  // the headless platform does not tell); the decorator settings;
  // IsOffscreenWindow(); SetWindowAlignment() valid and with an offset not
  // below its step, and GetWindowAlignment().
  // Success criteria: The frame is the content with a border of 5, 1 and
  // none, as Haiku's fallback; the decorator settings are not_supported;
  // the window is no offscreen window; the alignment is kept as set and a
  // wrong one is invalid_argument and changes nothing.
  // Why it matters: Haiku's code places windows by the frame around them
  // and asks for these when it is ported.
  //
  // Given
  PlaceApp app;
  gfx::Rect titled;
  gfx::Rect bordered;
  gfx::Rect none;
  std::expected<void, Error> setSettings;
  std::expected<void, Error> getSettings;
  bool offscreen = true;
  std::expected<void, Error> aligned;
  std::expected<void, Error> wrong;
  BWindowAlignmentInfo initial;
  BWindowAlignmentInfo alignment;

  // When
  app.OnWindow([&](BWindow& window) {
    titled = window.DecoratorFrame();
    window.SetLook(BWindowLook::Bordered);
    bordered = window.DecoratorFrame();
    window.SetLook(BWindowLook::NoBorder);
    none = window.DecoratorFrame();
    Message settings;
    (void)settings.add_float("tab location", 20);
    setSettings = window.SetDecoratorSettings(settings);
    getSettings = window.GetDecoratorSettings(&settings);
    offscreen = window.IsOffscreenWindow();
    initial = window.GetWindowAlignment();
    aligned =
        window.SetWindowAlignment(BWindowAlignment::Pixel, 8, 2, 4, 0, 16);
    wrong = window.SetWindowAlignment(BWindowAlignment::Byte, 8, 8);
    alignment = window.GetWindowAlignment();
  });

  // Then
  EXPECT_EQ(titled, (gfx::Rect{95, 95, 305, 205}));
  EXPECT_EQ(bordered, (gfx::Rect{99, 99, 301, 201}));
  EXPECT_EQ(none, (gfx::Rect{100, 100, 300, 200}));
  ASSERT_FALSE(setSettings.has_value());
  EXPECT_EQ(setSettings.error().code, ErrorCode::not_supported);
  ASSERT_FALSE(getSettings.has_value());
  EXPECT_EQ(getSettings.error().code, ErrorCode::not_supported);
  EXPECT_FALSE(offscreen);
  EXPECT_EQ(initial, BWindowAlignmentInfo{});
  EXPECT_TRUE(aligned.has_value());
  ASSERT_FALSE(wrong.has_value());
  EXPECT_EQ(wrong.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(alignment, (BWindowAlignmentInfo{BWindowAlignment::Pixel, 8, 2, 4,
                                             0, 16, 0, 0, 0}));
}

TEST(WindowPlacementTest, ViewsThatNeedItGetThePulse) {
  // What is tested: The window's pulse with the default rate over two
  // half seconds; at 100 ms over three tenths; after the view gave up
  // BViewFlag::PulseNeeded; after it took it back; SetPulseRate(0).
  // Success criteria: Only the view with the flag pulses: once per
  // 500 ms, then per 100 ms; without the flag nothing; with it again it
  // pulses again; at rate 0 nothing.
  // Why it matters: Haiku's views animate with Pulse() (B_PULSE_NEEDED);
  // a window without such views must not wake up for nothing.
  //
  // Given
  PlaceApp app;
  Clock::Time defaultRate{};
  app.OnWindow([&](BWindow& window) { defaultRate = window.PulseRate(); });

  // When
  (void)app.Drive().advance(500ms);
  (void)app.Drive().advance(500ms);
  const int atDefault = app.Pulses();
  app.OnWindow([](BWindow& window) { window.SetPulseRate(100ms); });
  for (int i = 0; i < 3; i++) {
    (void)app.Drive().advance(100ms);
  }
  const int atTenth = app.Pulses() - atDefault;
  app.OnWindow([](BWindow& window) {
    BView* view = window.FindView("pulsing");
    view->SetFlags(view->Flags() & ~BViewFlags(BViewFlag::PulseNeeded));
  });
  for (int i = 0; i < 3; i++) {
    (void)app.Drive().advance(100ms);
  }
  const int withoutFlag = app.Pulses() - atDefault - atTenth;
  app.OnWindow([](BWindow& window) {
    BView* view = window.FindView("pulsing");
    view->SetFlags(view->Flags() | BViewFlag::PulseNeeded);
  });
  (void)app.Drive().advance(100ms);
  const int flagAgain = app.Pulses() - atDefault - atTenth - withoutFlag;
  app.OnWindow(
      [](BWindow& window) { window.SetPulseRate(Clock::Time::zero()); });
  const int beforeStopped = app.Pulses();
  (void)app.Drive().advance(1s);
  const int stopped = app.Pulses() - beforeStopped;

  // Then
  EXPECT_EQ(defaultRate, Clock::Time(500ms));
  EXPECT_EQ(atDefault, 2);
  EXPECT_EQ(atTenth, 3);
  EXPECT_EQ(withoutFlag, 0);
  EXPECT_EQ(flagAgain, 1);
  EXPECT_EQ(stopped, 0);
  EXPECT_EQ(app.StillPulses(), 0);
}

// A text view that counts its Pulse() calls.
class PulseTextView : public widgets::TextView {
 public:
  explicit PulseTextView(std::atomic<int>& pulses)
      : widgets::TextView(gfx::Rect{0, 0, 200, 100}, "text",
                          gfx::Rect{0, 0, 200, 100}),
        fPulses(pulses) {}

  void Pulse() override { fPulses++; }

 private:
  std::atomic<int>& fPulses;
};

TEST(WindowPlacementTest, TextViewsNeedNoPulse) {
  // What is tested: The default flags of a text view; a window with a
  // text view whose Pulse() counts, over two seconds; the same after it
  // took BViewFlag::PulseNeeded.
  // Success criteria: The flags are WillDraw without PulseNeeded; the
  // window sends no pulse; with the flag the view pulses every 500 ms.
  // Why it matters: The caret blinks on a timer of its own; with Haiku's
  // B_PULSE_NEEDED every window with a text field woke up twice a second
  // for nothing. A subclass that wants Pulse() still gets it.
  //
  // Given
  TestEnvironment environment;
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  Application app("application/x-vnd.ngui-window-placement-test");
  Driver driver(app);
  std::atomic<int> pulses = 0;
  auto window = std::make_unique<BWindow>(gfx::Rect{100, 100, 300, 200}, "Text",
                                          BWindowLook::Titled);
  (void)window->UseBackend(std::make_unique<PixelBackend>());
  window->AddChild(std::make_unique<PulseTextView>(pulses));
  window->Show();
  const Messenger messenger = *Looper::run(std::move(window));
  (void)driver.wait_for_idle();
  BViewFlags flags;

  // When
  (void)driver.window("Text").find("text").run(
      [&flags](BView& view) { flags = view.Flags(); });
  (void)driver.advance(1s);
  (void)driver.advance(1s);
  const int withoutFlag = pulses;
  (void)driver.window("Text").find("text").run([](BView& view) {
    view.SetFlags(view.Flags() | BViewFlag::PulseNeeded);
  });
  (void)driver.wait_for_idle();
  (void)driver.advance(500ms);
  (void)driver.advance(500ms);
  const int withFlag = pulses - withoutFlag;
  (void)messenger.send_message(msg_quit_requested);
  (void)messenger.wait_for_looper_quit(5s);
  text::TextSystem::set_default(nullptr);

  // Then
  EXPECT_EQ(flags, BViewFlags(BViewFlag::WillDraw));
  EXPECT_EQ(withoutFlag, 0);
  EXPECT_EQ(withFlag, 2);
}

TEST(WindowPlacementTest, TheWindowKnowsTheViewTheMouseWasLastOver) {
  // What is tested: LastMouseMovedView() before the mouse came, after a
  // click in the view "pulsing", after one in "still", and after "still"
  // was removed.
  // Success criteria: nullptr, then "pulsing", then "still", then nullptr
  // again.
  // Why it matters: Haiku's code asks the window which view the mouse is
  // over (tool tips, status lines); a removed view must not be returned.
  //
  // Given
  PlaceApp app;
  bool noneAtFirst = false;
  std::string afterFirst;
  std::string afterSecond;
  bool noneAfterRemoval = false;
  app.OnWindow([&](BWindow& window) {
    noneAtFirst = window.LastMouseMovedView() == nullptr;
  });

  // When
  ASSERT_TRUE(
      app.Drive().click_at(app.Drive().window("Place"), {50, 50}).has_value());
  ASSERT_TRUE(app.Drive().wait_for_idle().has_value());
  app.OnWindow([&](BWindow& window) {
    const BView* view = window.LastMouseMovedView();
    afterFirst = view != nullptr ? view->name() : "none";
  });
  ASSERT_TRUE(
      app.Drive().click_at(app.Drive().window("Place"), {150, 50}).has_value());
  ASSERT_TRUE(app.Drive().wait_for_idle().has_value());
  app.OnWindow([&](BWindow& window) {
    const BView* view = window.LastMouseMovedView();
    afterSecond = view != nullptr ? view->name() : "none";
    std::unique_ptr<BView> removed =
        window.RemoveChild(window.FindView("still"));
    noneAfterRemoval = window.LastMouseMovedView() == nullptr;
  });

  // Then
  EXPECT_TRUE(noneAtFirst);
  EXPECT_EQ(afterFirst, "pulsing");
  EXPECT_EQ(afterSecond, "still");
  EXPECT_TRUE(noneAfterRemoval);
}

}  // namespace
