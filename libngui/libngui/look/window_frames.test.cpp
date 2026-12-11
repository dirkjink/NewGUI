/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The frames NewGUI draws around windows (BWindowFrames::Look, specification
// 24 point 9): the look's decorator (Haiku's BeDecorator for "be") around
// the content, on the headless platform, and what the mouse does on it, as
// Haiku's DefaultWindowBehaviour. Text metrics are FixedTextSystem's (size
// 12, ascent 9, descent 3, 7 pixels per byte), so the frame has Haiku's
// sizes: a border of 5, a tab of 20 rows above it.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <expected>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/cursor.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/looper.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <libngui/look/private/decorator.hpp>
#include "look/stub_decorator.hpp"
#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"
#include "support/scoped_environment.hpp"
#include "support/scoped_look.hpp"

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;
using Region = ngui::WindowDecorator::Region;

// The frames of the look for the windows of a test.
class LookFrames {
 public:
  LookFrames() { BApplication::SetWindowFrames(BWindowFrames::Look); }

  ~LookFrames() { BApplication::SetWindowFrames(BWindowFrames::System); }

  LookFrames(const LookFrames&) = delete;
  LookFrames& operator=(const LookFrames&) = delete;
};

// The look "stub-frame" (StubFrameLook, whose frame is the StubDecorator)
// current for the duration of a test; registered with the process's
// registry on first use.
class StubFrame {
 public:
  StubFrame() : fLook((_Register(), "stub-frame")) {}

 private:
  static bool _Register() {
    static const bool registered = LookRegistry::Default().Register(
        "stub-frame", [] { return std::make_shared<const StubFrameLook>(); });
    return registered;
  }

  ScopedLook fLook;
};

// A window "Frames" of 200 × 100 at (100, 100) with \a flags, drawing into
// pixel buffers, with an empty view "probe"; it counts its quit requests
// that were granted.
class FramedWindow : public BWindow {
 public:
  explicit FramedWindow(BWindowFlags flags = {},
                        BWindowLook look = BWindowLook::Titled)
      : BWindow({100, 100, 300, 200}, "Frames", look, flags) {
    (void)UseBackend(std::make_unique<PixelBackend>());
    // an empty view to run code on the window's thread with
    AddChild(std::make_unique<BView>(gfx::Rect{0, 0, 0, 0}, "probe",
                                     kFollowLeftTop, BViewFlags()));
  }

  // kChangeLook: SetLook() with the int32 "look", or SetType() with the
  // int32 "type"; the reply tells WindowLook(), Feel() and Type().
  void MessageReceived(BMessage* message) override {
    if (message->what != kChangeLook) {
      BWindow::MessageReceived(message);
      return;
    }
    if (message->HasInt32("look")) {
      SetLook(static_cast<BWindowLook>(message->GetInt32("look", 0)));
    }
    if (message->HasInt32("type")) {
      SetType(static_cast<BWindowType>(message->GetInt32("type", 0)));
    }
    BMessage reply(kChangeLook);
    (void)reply.AddInt32("look", static_cast<std::int32_t>(WindowLook()));
    (void)reply.AddInt32("feel", static_cast<std::int32_t>(Feel()));
    (void)reply.AddInt32("type", static_cast<std::int32_t>(Type()));
    (void)message->SendReply(reply);
  }

  static constexpr std::uint32_t kChangeLook = FourCharCode("CHLK");
};

// The application on the headless platform with a framed window.
class FramedApp {
 public:
  explicit FramedApp(BWindowFlags flags = {},
                     BWindowLook look = BWindowLook::Titled,
                     const HeadlessPlatform::Options& options = {})
      : fApp("application/x-vnd.ngui-window-frames-test") {
    text::TextSystem::set_default(&fText);
    auto owned = std::make_unique<HeadlessPlatform>(options);
    fPlatform = owned.get();
    (void)fApp.UsePlatform(std::move(owned));
    fDriver = std::make_unique<Driver>(fApp);
    auto window = std::make_unique<FramedWindow>(flags, look);
    window->Show();
    fWindow = *BLooper::Run(std::move(window));
    (void)fDriver->wait_for_idle();
  }

  ~FramedApp() {
    (void)fWindow.SendMessage(kQuitRequested);
    (void)fWindow.WaitForLooperQuit(5s);
    fDriver.reset();
    text::TextSystem::set_default(nullptr);
  }

  Driver& Drive() { return *fDriver; }

  WindowRef Window() { return fDriver->window("Frames"); }

  HeadlessPlatform& Host() { return *fPlatform; }

  HeadlessWindow* Platform() { return Window().platform_window(); }

  gfx::Rect Frame() {
    (void)fDriver->wait_for_idle();
    return Window().frame();
  }

  // A mouse event in the content's coordinates, with \a buttons and
  // \a modifiers, as the window system sends it (in the window).
  void Mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons,
             std::uint32_t modifiers = 0) {
    HeadlessWindow* window = Platform();
    const gfx::Point offset = window->FrameLayout().contentOffset;
    BMessage message(what);
    (void)message.AddPoint("where", {where.x + offset.x, where.y + offset.y});
    (void)message.AddInt32("buttons", buttons);
    (void)message.AddInt32("modifiers", static_cast<std::int32_t>(modifiers));
    if (what == kMouseDown) {
      (void)message.AddInt32("clicks", 1);
    }
    (void)window->Send(message);
    (void)fDriver->wait_for_idle();
  }

  BMessenger Messenger() const { return fWindow; }

  // SetLook(\a look) on the window's thread; the reply of kChangeLook.
  BMessage ChangeLook(BWindowLook look) {
    BMessage request(FramedWindow::kChangeLook);
    (void)request.AddInt32("look", static_cast<std::int32_t>(look));
    return _Change(request);
  }

  // SetType(\a type) on the window's thread; the reply of kChangeLook.
  BMessage ChangeType(BWindowType type) {
    BMessage request(FramedWindow::kChangeLook);
    (void)request.AddInt32("type", static_cast<std::int32_t>(type));
    return _Change(request);
  }

 private:
  BMessage _Change(const BMessage& request) {
    BMessage reply;
    (void)fWindow.SendMessage(request, &reply, 5s);
    (void)fDriver->wait_for_idle();
    return reply;
  }

 public:
 private:
  TestEnvironment fEnvironment;
  FixedTextSystem fText;
  BApplication fApp;
  HeadlessPlatform* fPlatform = nullptr;
  std::unique_ptr<Driver> fDriver;
  BMessenger fWindow;
};

TEST(WindowFramesTest, TheBeDecoratorHasHaikusGeometry) {
  // What is tested: The decorator of the look "be" (BeDecorator) around
  // content of 200 × 100 with the title "Frames"; then without the close
  // and zoom buttons; then as a bordered window.
  // Success criteria: The border is 5 wide; the tab spans -5 to 108 and
  // -24 to -4 (20 rows, ending on the border's top row), the bounds
  // {-5, -24, 205, 105}; the close button is {0, -19, 13, -6}, the zoom
  // button {90, -19, 103, -6}; the regions under points are the tab, the
  // buttons, the borders and the resize corner at the bottom right. Without
  // buttons the tab is narrower (to 74) and both button areas are tab. The
  // bordered window has a border of 1 and no tab.
  // Why it matters: These are the sizes of Haiku's TabDecorator with the
  // BeDecorator's buttons (offset 5, size tab height - 7); the window
  // system places the content and the mouse by them.
  //
  // Given
  FixedTextSystem text;
  std::unique_ptr<detail::Decorator> decorator =
      detail::MakeDecorator("be", text);
  ASSERT_NE(decorator, nullptr);

  // When
  decorator->SetTitle("Frames");
  decorator->SetContentSize({200, 100});
  const gfx::Rect bounds = decorator->Bounds();
  const gfx::Rect tab = decorator->TabRect();
  const gfx::Rect close = decorator->CloseRect();
  const gfx::Rect zoom = decorator->ZoomRect();
  const std::vector<Region> regions = {
      decorator->RegionAt({50, -15}),  decorator->RegionAt({5, -12}),
      decorator->RegionAt({95, -12}),  decorator->RegionAt({-3, 50}),
      decorator->RegionAt({202, 50}),  decorator->RegionAt({100, -2}),
      decorator->RegionAt({100, 102}), decorator->RegionAt({203, 103}),
      decorator->RegionAt({150, -15}), decorator->RegionAt({100, 50})};
  decorator->SetFlags(BWindowFlag::NotClosable | BWindowFlag::NotZoomable);
  const gfx::Rect plainTab = decorator->TabRect();
  const Region formerClose = decorator->RegionAt({5, -12});
  std::unique_ptr<detail::Decorator> bordered =
      detail::MakeDecorator("be", text);
  bordered->SetWindowLook(BWindowLook::Bordered);
  bordered->SetContentSize({200, 100});

  // Then
  EXPECT_EQ(decorator->BorderWidth(), 5);
  EXPECT_EQ(tab, (gfx::Rect{-5, -24, 108, -4}));
  EXPECT_EQ(bounds, (gfx::Rect{-5, -24, 205, 105}));
  EXPECT_EQ(close, (gfx::Rect{0, -19, 13, -6}));
  EXPECT_EQ(zoom, (gfx::Rect{90, -19, 103, -6}));
  EXPECT_EQ(regions,
            (std::vector<Region>{
                Region::TitleBar, Region::CloseButton, Region::ZoomButton,
                Region::LeftBorder, Region::RightBorder, Region::TopBorder,
                Region::BottomBorder, Region::RightBottomCorner, Region::None,
                Region::None}));
  EXPECT_EQ(plainTab, (gfx::Rect{-5, -24, 74, -4}));
  EXPECT_EQ(formerClose, Region::TitleBar);
  EXPECT_EQ(bordered->BorderWidth(), 1);
  EXPECT_EQ(bordered->Bounds(), (gfx::Rect{-1, -1, 201, 101}));
  EXPECT_EQ(bordered->TabRect(), (gfx::Rect{0, 0, 0, 0}));
}

TEST(WindowFramesTest, AWindowGetsTheFrameOfItsLook) {
  // What is tested: An application on the headless platform (which has
  // transparent windows) asks for the frames of the look; a titled window
  // "Frames" of 200 × 100 at (100, 100) in the look "be". Then a window
  // without that wish.
  // Success criteria: The platform's window is the content with the
  // frame: {95, 76, 305, 205}; the content lies at (5, 24) in it; the
  // frame's shape has the four borders and the tab. Frame() stays the
  // content, {100, 100, 300, 200}; a click into the content reaches the
  // content's coordinates as before (the driver places it by the layout).
  // Without the wish the platform's window is the content itself.
  // Why it matters: Programs keep Haiku's meaning of Frame() and of view
  // coordinates, while the window system gets the whole window and knows
  // where the content is.
  //
  // Given
  std::optional<gfx::Rect> outer;
  WindowFrameLayout layout;
  gfx::Rect content;
  {
    const LookFrames frames;
    FramedApp app;

    // When
    outer = app.Platform()->Frame();
    layout = app.Platform()->FrameLayout();
    content = app.Frame();
  }
  FramedApp plain;
  const gfx::Rect plainOuter = plain.Platform()->Frame();
  const WindowFrameLayout plainLayout = plain.Platform()->FrameLayout();

  // Then
  ASSERT_TRUE(outer.has_value());
  EXPECT_EQ(*outer, (gfx::Rect{95, 76, 305, 205}));
  EXPECT_EQ(layout.contentOffset, (gfx::Point{5, 24}));
  EXPECT_EQ(layout.shape.size(), 5u);
  EXPECT_EQ(content, (gfx::Rect{100, 100, 300, 200}));
  EXPECT_EQ(plainOuter, (gfx::Rect{100, 100, 300, 200}));
  EXPECT_EQ(plainLayout.contentOffset, (gfx::Point{0, 0}));
  EXPECT_TRUE(plainLayout.shape.empty());
}

TEST(WindowFramesTest, TheTabMovesTheWindow) {
  // What is tested: A framed window; the tab is dragged by 40, 30 (from
  // (50, -15) of the content); then, with Shift, by 60 to the right.
  // Success criteria: The first drag moves the window by 40, 30: content
  // at {140, 130, 340, 230}. With Shift the tab slides along the top
  // instead (Haiku's SlideTabState): the window stays, the tab begins 60
  // further right.
  // Why it matters: Without the window system's frame the window must be
  // moved by its own tab, and Haiku's sliding tabs come with it.
  //
  // Given
  const LookFrames frames;
  FramedApp app;
  WindowRef window = app.Window();

  // When
  ASSERT_TRUE(app.Drive().drag(window, {50, -15}, {90, 15}, 1).has_value());
  const gfx::Rect moved = app.Frame();
  const float tabBefore = app.Platform()->FrameLayout().shape.back().x0;
  app.Mouse(kMouseDown, {50, -15}, 1,
            static_cast<std::uint32_t>(BModifier::Shift));
  app.Mouse(kMouseMoved, {110, -15}, 1,
            static_cast<std::uint32_t>(BModifier::Shift));
  app.Mouse(kMouseUp, {110, -15}, 0,
            static_cast<std::uint32_t>(BModifier::Shift));
  const gfx::Rect slid = app.Frame();
  const float tabAfter = app.Platform()->FrameLayout().shape.back().x0;

  // Then
  EXPECT_EQ(moved, (gfx::Rect{140, 130, 340, 230}));
  EXPECT_EQ(slid, moved);
  EXPECT_FLOAT_EQ(tabAfter - tabBefore, 60);
}

TEST(WindowFramesTest, TheBordersResizeTheWindow) {
  // What is tested: A framed window; the resize corner at the bottom right
  // is dragged by 50, 20; then the left border is dragged with the
  // secondary button by -30 (Haiku's ResizeBorderState).
  // Success criteria: The corner gives content of 250 × 120 at (100, 100);
  // the left border keeps the right edge (350) and makes the content 280
  // wide from x = 70. The platform's window follows with the frame.
  // Why it matters: Windows without the system's frame must still be
  // resized by the user, as on Haiku.
  //
  // Given
  const LookFrames frames;
  FramedApp app;
  WindowRef window = app.Window();

  // When
  ASSERT_TRUE(app.Drive().drag(window, {203, 103}, {253, 123}).has_value());
  const gfx::Rect cornered = app.Frame();
  app.Mouse(kMouseDown, {-3, 50}, 2);
  app.Mouse(kMouseMoved, {-33, 50}, 2);
  app.Mouse(kMouseUp, {-33, 50}, 0);
  const gfx::Rect bordered = app.Frame();
  const gfx::Rect outer = app.Platform()->Frame();

  // Then
  EXPECT_EQ(cornered, (gfx::Rect{100, 100, 350, 220}));
  EXPECT_EQ(bordered, (gfx::Rect{70, 100, 350, 220}));
  EXPECT_EQ(outer, (gfx::Rect{65, 76, 355, 225}));
}

TEST(WindowFramesTest, TheButtonsCloseAndZoom) {
  // What is tested: A framed window on the headless screen (1920 × 1080);
  // the zoom button is clicked, then again; the close button is pressed,
  // the mouse leaves it and is released; then the close button is
  // clicked.
  // Success criteria: The first zoom gives the screen without the frame:
  // content {5, 24, 1915, 1075}; the second puts it back to {100, 100,
  // 300, 200}. Leaving the close button before the release keeps the
  // window; the click closes it.
  // Why it matters: The tab's buttons are the window's close and zoom
  // (Haiku's DecoratorButtonState: only a release on the button counts).
  //
  // Given
  const LookFrames frames;
  FramedApp app;
  WindowRef window = app.Window();

  // When
  ASSERT_TRUE(app.Drive().click_at(window, {95, -12}).has_value());
  const gfx::Rect zoomed = app.Frame();
  ASSERT_TRUE(app.Drive().click_at(window, {95, -12}).has_value());
  const gfx::Rect back = app.Frame();
  app.Mouse(kMouseDown, {5, -12}, 1);
  app.Mouse(kMouseMoved, {50, 50}, 1);
  app.Mouse(kMouseUp, {50, 50}, 0);
  const bool kept = app.Messenger().IsValid();
  ASSERT_TRUE(app.Drive().click_at(window, {5, -12}).has_value());
  const bool closed = app.Messenger().WaitForLooperQuit(5s).has_value();

  // Then
  EXPECT_EQ(zoomed, (gfx::Rect{5, 24, 1915, 1075}));
  EXPECT_EQ(back, (gfx::Rect{100, 100, 300, 200}));
  EXPECT_TRUE(kept);
  EXPECT_TRUE(closed);
}

TEST(WindowFramesTest, TheFlagsShapeTheFrame) {
  // What is tested: A framed window that is not closable, not zoomable and
  // not resizable: clicks where the buttons would be, a drag of the
  // corner, a drag with the secondary button on the left border.
  // Success criteria: The window stays open, keeps its size and place
  // (the clicks are on the tab, which moves nothing without dragging).
  // Why it matters: B_NOT_CLOSABLE, B_NOT_ZOOMABLE and B_NOT_RESIZABLE
  // take the frame's buttons and resizing away, as on Haiku.
  //
  // Given
  const LookFrames frames;
  FramedApp app(BWindowFlag::NotClosable | BWindowFlag::NotZoomable |
                BWindowFlag::NotResizable);
  WindowRef window = app.Window();

  // When
  ASSERT_TRUE(app.Drive().click_at(window, {5, -12}).has_value());
  ASSERT_TRUE(app.Drive().click_at(window, {60, -12}).has_value());
  ASSERT_TRUE(app.Drive().drag(window, {203, 103}, {253, 123}, 1).has_value());
  const gfx::Rect afterCorner = app.Frame();
  app.Mouse(kMouseDown, {-3, 50}, 2);
  app.Mouse(kMouseMoved, {-33, 50}, 2);
  app.Mouse(kMouseUp, {-33, 50}, 0);
  const gfx::Rect afterBorder = app.Frame();
  const bool open = app.Messenger().IsValid();

  // Then
  EXPECT_TRUE(open);
  // the corner is a border without resizing: dragging it moves the window
  EXPECT_EQ(afterCorner, (gfx::Rect{150, 120, 350, 220}));
  EXPECT_EQ(afterBorder, afterCorner);
}

TEST(WindowFramesTest, TheHaikuAndFlatDecoratorsHaveTabDecoratorsButtons) {
  // What is tested: The decorators of the looks "haiku" (Haiku's
  // DefaultDecorator) and "flat" (FlatDecorator) around content of 200 ×
  // 100 with the title "Frames"; a look without a decorator.
  // Success criteria: Both have the border of 5 and TabDecorator's buttons
  // (offset 5, inset 2, size tab height - 10 + 2 = 11): the tab spans -5
  // to 110, the close button {0, -19, 12, -7}, the zoom button {93, -19,
  // 105, -7}. A look without a decorator gives none.
  // Why it matters: Haiku's own decorators keep TabDecorator's layout; only
  // the BeDecorator has buttons of its own size. A look that brings no
  // frame leaves the window system's.
  //
  // Given
  FixedTextSystem text;

  for (const char* look : {"haiku", "flat"}) {
    // When
    std::unique_ptr<detail::Decorator> decorator =
        detail::MakeDecorator(look, text);
    ASSERT_NE(decorator, nullptr) << look;
    decorator->SetTitle("Frames");
    decorator->SetContentSize({200, 100});

    // Then
    EXPECT_EQ(decorator->BorderWidth(), 5) << look;
    EXPECT_EQ(decorator->TabRect(), (gfx::Rect{-5, -24, 110, -4})) << look;
    EXPECT_EQ(decorator->CloseRect(), (gfx::Rect{0, -19, 12, -7})) << look;
    EXPECT_EQ(decorator->ZoomRect(), (gfx::Rect{93, -19, 105, -7})) << look;
  }
  EXPECT_EQ(detail::MakeDecorator("plugin", text), nullptr);
}

TEST(WindowFramesTest, TheFrameFollowsTheLook) {
  // What is tested: A framed window in the look "be"; the look "haiku"
  // becomes current, then "be" again.
  // Success criteria: In "haiku" the window's tab is Haiku's (115 pixels
  // wide instead of the BeDecorator's 113); the content stays at {100,
  // 100, 300, 200}. Back in "be" the tab is 113 wide again.
  // Why it matters: The demo and the user switch looks while windows are
  // open; the frame belongs to the look (as decided for this block).
  //
  // Given
  const LookFrames frames;
  FramedApp app;
  const auto tabWidth = [&app]() {
    const gfx::Rect tab = app.Platform()->FrameLayout().shape.back();
    return tab.x1 - tab.x0;
  };
  const float be = tabWidth();

  // When
  (void)LookRegistry::Default().SetCurrent("haiku");
  const gfx::Rect content = app.Frame();
  const float haiku = tabWidth();
  (void)LookRegistry::Default().SetCurrent("be");
  (void)app.Drive().wait_for_idle();
  const float back = tabWidth();

  // Then
  EXPECT_FLOAT_EQ(be, 113);
  EXPECT_FLOAT_EQ(haiku, 115);
  EXPECT_EQ(content, (gfx::Rect{100, 100, 300, 200}));
  EXPECT_FLOAT_EQ(back, 113);
}

TEST(WindowFramesTest, TheFrameCanBeAnotherLooksThanTheControls) {
  // What is tested: SetWindowFrames(Look, "haiku") while "be" is the
  // current look; a framed window; the current look becomes "haiku", then
  // "be" again. Then SetWindowFrames(Look, "no-such-look") and another
  // framed window.
  // Success criteria: WindowFramesLook() is "haiku"; the window's tab is
  // Haiku's (115 pixels wide, the BeDecorator's is 113) although its
  // controls are drawn in "be", and stays Haiku's through both look
  // changes. With a look that is not registered the window gets its own
  // look's frame (113).
  // Why it matters: As Haiku chooses its decorator apart from its control
  // look, an application may draw, say, Haiku's controls in macOS's frame;
  // a missing frame look must not leave a window without a frame.
  //
  // Given
  const LookFrames frames;
  BApplication::SetWindowFrames(BWindowFrames::Look, "haiku");
  const std::string chosen = BApplication::WindowFramesLook();
  float tab = 0;
  float afterHaiku = 0;
  float afterBe = 0;
  {
    FramedApp app;
    const auto tabWidth = [&app]() {
      const gfx::Rect bar = app.Platform()->FrameLayout().shape.back();
      return bar.x1 - bar.x0;
    };

    // When
    tab = tabWidth();
    (void)LookRegistry::Default().SetCurrent("haiku");
    (void)app.Drive().wait_for_idle();
    afterHaiku = tabWidth();
    (void)LookRegistry::Default().SetCurrent("be");
    (void)app.Drive().wait_for_idle();
    afterBe = tabWidth();
  }
  BApplication::SetWindowFrames(BWindowFrames::Look, "no-such-look");
  float fallback = 0;
  {
    FramedApp app;
    const gfx::Rect bar = app.Platform()->FrameLayout().shape.back();
    fallback = bar.x1 - bar.x0;
  }

  // Then
  EXPECT_EQ(chosen, "haiku");
  EXPECT_FLOAT_EQ(tab, 115);
  EXPECT_FLOAT_EQ(afterHaiku, 115);
  EXPECT_FLOAT_EQ(afterBe, 115);
  EXPECT_FLOAT_EQ(fallback, 113);
}

TEST(WindowFramesTest, TheEnvironmentChoosesTheFramesLook) {
  // What is tested: An application started with
  // NGUI_WINDOW_FRAMES=look:haiku while "be" is the current look, and a
  // framed window; SetWindowFrames(System) afterwards.
  // Success criteria: WindowFrames() is Look and WindowFramesLook()
  // "haiku"; the window's tab is Haiku's (115 pixels); after
  // SetWindowFrames(System) WindowFramesLook() is empty again.
  // Why it matters: As the other choices, the frame's look can be chosen
  // without changing the program.
  //
  // Given
  const ScopedEnvironment variable("NGUI_WINDOW_FRAMES", "look:haiku");
  BWindowFrames whose = BWindowFrames::System;
  std::string chosen;
  float tab = 0;
  {
    FramedApp app;
    whose = BApplication::WindowFrames();
    chosen = BApplication::WindowFramesLook();
    const gfx::Rect bar = app.Platform()->FrameLayout().shape.back();
    tab = bar.x1 - bar.x0;
  }
  BApplication::SetWindowFrames(BWindowFrames::System);

  // Then
  EXPECT_EQ(whose, BWindowFrames::Look);
  EXPECT_EQ(chosen, "haiku");
  EXPECT_FLOAT_EQ(tab, 115);
  EXPECT_TRUE(BApplication::WindowFramesLook().empty());
}

TEST(WindowFramesTest, ZoomLeavesTheSystemsPanelsFree) {
  // What is tested: A framed window on a headless screen of 1920 × 1080
  // whose top 32 rows are a panel of the system (usable {0, 32, 1920,
  // 1080}, as GNOME's top bar); the zoom button is clicked.
  // Success criteria: The content becomes {5, 56, 1915, 1075}: the window
  // with its frame fills the usable part, the tab right below the panel.
  // Why it matters: Haiku's Zoom() leaves Deskbar free; the window systems
  // of other platforms refuse a window larger than their usable area
  // (GNOME's Mutter kept the old size, the content no longer fitted).
  //
  // Given
  const LookFrames frames;
  HeadlessPlatform::Options options;
  options.usable = {0, 32, 1920, 1080};
  FramedApp app({}, BWindowLook::Titled, options);
  WindowRef window = app.Window();

  // When
  ASSERT_TRUE(app.Drive().click_at(window, {95, -12}).has_value());
  const gfx::Rect zoomed = app.Frame();

  // Then
  EXPECT_EQ(zoomed, (gfx::Rect{5, 56, 1915, 1075}));
}

TEST(WindowFramesTest, TheLookChangesWhileTheWindowIsThere) {
  // What is tested: A titled window with the look's frame (look "be"),
  // made bordered, then without a border, then titled again
  // (SetLook()).
  // Success criteria: The platform's window grows and shrinks around the
  // content: with the tab {95, 76, 305, 205}, bordered a border of one
  // pixel (Haiku's B_BORDERED_WINDOW_LOOK) without the tab
  // {99, 99, 301, 201}, without a border the content itself and no frame
  // layout, then the tab again. Frame() stays {100, 100, 300, 200} and
  // WindowLook() tells each look.
  // Why it matters: Haiku's code changes the look of a window it shows
  // (a palette that loses its tab, a full-screen view without border);
  // the content must not jump.
  //
  // Given
  const LookFrames frames;
  FramedApp app;
  struct Step {
    gfx::Rect outer;
    std::size_t shapes;
    gfx::Rect content;
    std::int32_t look;
  };
  const auto step = [&app](const BMessage& reply) {
    return Step{app.Platform()->Frame(),
                app.Platform()->FrameLayout().shape.size(), app.Frame(),
                reply.GetInt32("look", -1)};
  };

  // When
  const Step bordered = step(app.ChangeLook(BWindowLook::Bordered));
  const Step none = step(app.ChangeLook(BWindowLook::NoBorder));
  const WindowFrameLayout noneLayout = app.Platform()->FrameLayout();
  const Step titled = step(app.ChangeLook(BWindowLook::Titled));

  // Then
  EXPECT_EQ(bordered.outer, (gfx::Rect{99, 99, 301, 201}));
  EXPECT_EQ(bordered.shapes, 4u);
  EXPECT_EQ(bordered.content, (gfx::Rect{100, 100, 300, 200}));
  EXPECT_EQ(bordered.look, static_cast<std::int32_t>(BWindowLook::Bordered));
  EXPECT_EQ(none.outer, (gfx::Rect{100, 100, 300, 200}));
  EXPECT_EQ(none.shapes, 0u);
  EXPECT_EQ(noneLayout.contentSize, (gfx::Size{0, 0}));
  EXPECT_EQ(none.content, (gfx::Rect{100, 100, 300, 200}));
  EXPECT_EQ(none.look, static_cast<std::int32_t>(BWindowLook::NoBorder));
  EXPECT_EQ(titled.outer, (gfx::Rect{95, 76, 305, 205}));
  EXPECT_EQ(titled.shapes, 5u);
  EXPECT_EQ(titled.content, (gfx::Rect{100, 100, 300, 200}));
  EXPECT_EQ(titled.look, static_cast<std::int32_t>(BWindowLook::Titled));
}

TEST(WindowFramesTest, TheSystemsFrameFollowsTheLook) {
  // What is tested: A titled window with the window system's frame made
  // without a border and bordered again; a window made without a border
  // while the look's frames are asked for, then made titled.
  // Success criteria: The platform window loses its frame and gets it
  // back (SetDecorated()); its size stays the content's. The window made
  // without a border has no frame of NewGUI's (it is not transparent),
  // so titled it gets the system's frame and still no frame layout.
  // Why it matters: SetLook() must work whoever draws the frame; a window
  // cannot become transparent after it was made.
  //
  // Given
  bool decoratedAtStart = false;
  bool withoutBorder = true;
  bool borderedAgain = false;
  gfx::Rect outerWithout;
  {
    FramedApp app;
    decoratedAtStart = app.Platform()->IsDecorated();

    // When
    (void)app.ChangeLook(BWindowLook::NoBorder);
    withoutBorder = app.Platform()->IsDecorated();
    outerWithout = app.Platform()->Frame();
    (void)app.ChangeLook(BWindowLook::Bordered);
    borderedAgain = app.Platform()->IsDecorated();
  }
  const LookFrames frames;
  FramedApp borderless({}, BWindowLook::NoBorder);
  const bool borderlessAtStart = borderless.Platform()->IsDecorated();
  (void)borderless.ChangeLook(BWindowLook::Titled);
  const bool titled = borderless.Platform()->IsDecorated();
  const WindowFrameLayout titledLayout = borderless.Platform()->FrameLayout();

  // Then
  EXPECT_TRUE(decoratedAtStart);
  EXPECT_FALSE(withoutBorder);
  EXPECT_EQ(outerWithout, (gfx::Rect{100, 100, 300, 200}));
  EXPECT_TRUE(borderedAgain);
  EXPECT_FALSE(borderlessAtStart);
  EXPECT_TRUE(titled);
  EXPECT_TRUE(titledLayout.shape.empty());
}

TEST(WindowFramesTest, TypesAreLooksAndFeels) {
  // What is tested: SetType() of a titled window to Modal, Document,
  // Bordered and Untyped; the type of a window without a border.
  // Success criteria: Modal has the modal look and feel, Document the
  // document look and the normal feel, Bordered is bordered and normal;
  // Untyped changes nothing; without a border the type is Untyped.
  // Why it matters: Haiku's code makes and changes windows by type
  // (B_MODAL_WINDOW for dialogs).
  //
  // Given
  FramedApp app;
  const auto look = [](const BMessage& reply) {
    return static_cast<BWindowLook>(reply.GetInt32("look", -1));
  };
  const auto feel = [](const BMessage& reply) {
    return static_cast<BWindowFeel>(reply.GetInt32("feel", -1));
  };
  const auto type = [](const BMessage& reply) {
    return static_cast<BWindowType>(reply.GetInt32("type", -1));
  };

  // When
  const BMessage modal = app.ChangeType(BWindowType::Modal);
  const BMessage document = app.ChangeType(BWindowType::Document);
  const BMessage bordered = app.ChangeType(BWindowType::Bordered);
  const BMessage untyped = app.ChangeType(BWindowType::Untyped);
  const BMessage borderless = app.ChangeLook(BWindowLook::NoBorder);

  // Then
  EXPECT_EQ(look(modal), BWindowLook::Modal);
  EXPECT_EQ(feel(modal), BWindowFeel::ModalApp);
  EXPECT_EQ(type(modal), BWindowType::Modal);
  EXPECT_EQ(look(document), BWindowLook::Document);
  EXPECT_EQ(feel(document), BWindowFeel::Normal);
  EXPECT_EQ(type(document), BWindowType::Document);
  EXPECT_EQ(look(bordered), BWindowLook::Bordered);
  EXPECT_EQ(feel(bordered), BWindowFeel::Normal);
  EXPECT_EQ(type(bordered), BWindowType::Bordered);
  EXPECT_EQ(look(untyped), BWindowLook::Bordered);
  EXPECT_EQ(type(untyped), BWindowType::Bordered);
  EXPECT_EQ(type(borderless), BWindowType::Untyped);
}

TEST(WindowFramesTest, FloatingModalAndDocumentFramesHaveTheirGeometry) {
  // What is tested: Windows "Frames" of 200 × 100 at (100, 100) with the
  // look "be"'s frames in the window looks Floating, Modal and Document;
  // for the document window a press on its resize knob inside the
  // content's corner.
  // Success criteria: Floating: a border of 3 and a smaller tab than the
  // titled one (outer frame {97, 84, 303, 203}); Modal: the titled border
  // of 5 without a tab ({95, 95, 305, 205}, four border areas); Document:
  // the titled frame and the knob as a sixth area of the frame's shape,
  // whose press resizes the window instead of reaching the views.
  // Why it matters: Haiku's palettes (floating), dialogs (modal) and
  // document windows (the knob where the scroll bars meet) keep their
  // frames.
  //
  // Given
  const LookFrames frames;
  gfx::Rect floating;
  gfx::Rect modal;
  std::size_t modalShapes = 0;
  std::size_t documentShapes = 0;
  gfx::Rect knob;
  std::vector<WindowFrameArea> documentAreas;

  // When
  {
    FramedApp app({}, BWindowLook::Floating);
    floating = app.Platform()->Frame();
  }
  {
    FramedApp app({}, BWindowLook::Modal);
    modal = app.Platform()->Frame();
    modalShapes = app.Platform()->FrameLayout().shape.size();
  }
  {
    FramedApp app({}, BWindowLook::Document);
    const WindowFrameLayout layout = app.Platform()->FrameLayout();
    documentShapes = layout.shape.size();
    knob = layout.shape.back();
    documentAreas = layout.areas;
  }

  // Then
  EXPECT_EQ(floating, (gfx::Rect{97, 84, 303, 203}));
  EXPECT_EQ(modal, (gfx::Rect{95, 95, 305, 205}));
  EXPECT_EQ(modalShapes, 4u);
  EXPECT_EQ(documentShapes, 6u);
  // the knob lies in the content's corner (content at {5, 24} in the window)
  EXPECT_GT(knob.x0, 5 + 200 - 20);
  EXPECT_EQ(knob.x1, 5 + 200);
  EXPECT_EQ(knob.y1, 24 + 100);
  const bool knobResizes =
      std::ranges::any_of(documentAreas, [&knob](const WindowFrameArea& area) {
        return area.hit == WindowFrameHit::ResizeBottomRight &&
               area.rect.x0 <= knob.x0 && area.rect.y0 <= knob.y0;
      });
  EXPECT_TRUE(knobResizes);
}

TEST(WindowFramesTest, TheFrameNewGUIDrawsHasDecoratorSettings) {
  // What is tested: A titled window "Frames" of 200 × 100 at (100, 100) in
  // the frame of the look "be": DecoratorFrame(), GetDecoratorSettings(),
  // then SetDecoratorSettings() with a "tab location" of 30 and the
  // settings again.
  // Success criteria: The frame is the platform's window, {95, 76, 305,
  // 205}; the settings have the tab on the desktop ({95, 76, 208, 96}),
  // border width 5 and tab location 0; afterwards the tab lies 30 pixels
  // further right and the tab location is 30.
  // Why it matters: Haiku's programs read the frame and the tab from the
  // decorator settings and move the tab with them (e.g. to stack windows
  // side by side).
  //
  // Given
  const LookFrames frames;
  FramedApp app;
  gfx::Rect frame;
  BMessage before;
  BMessage after;
  std::expected<void, Error> set = Failure(ErrorCode::NotFound);

  // When
  (void)app.Window().find("probe").run([&](BView& view) {
    BWindow& window = *view.Window();
    frame = window.DecoratorFrame();
    (void)window.GetDecoratorSettings(&before);
    BMessage settings;
    (void)settings.AddFloat("tab location", 30);
    set = window.SetDecoratorSettings(settings);
    (void)window.GetDecoratorSettings(&after);
  });
  const gfx::Rect outer = app.Platform()->Frame();

  // Then
  EXPECT_EQ(frame, (gfx::Rect{95, 76, 305, 205}));
  EXPECT_EQ(frame, outer);
  EXPECT_EQ(before.GetRect("tab frame", {}), (gfx::Rect{95, 76, 208, 96}));
  EXPECT_EQ(before.GetFloat("border width", 0), 5);
  EXPECT_EQ(before.GetFloat("tab location", -1), 0);
  EXPECT_TRUE(set.has_value());
  EXPECT_EQ(after.GetRect("tab frame", {}), (gfx::Rect{125, 76, 238, 96}));
  EXPECT_EQ(after.GetFloat("tab location", -1), 30);
}

TEST(WindowFramesTest, ATabLocationOfNaNLeavesTheTab) {
  // What is tested: The titled window "Frames" in the frame of the look
  // "be": SetDecoratorSettings() with a "tab location" of 30, then with
  // NaN, then with infinity, the settings read after each.
  // Success criteria: NaN leaves the tab where 30 put it ({125, 76, 238,
  // 96}, tab location 30); infinity moves it to the frame's right end,
  // the frame's 210 less the tab's 113 ({192, 76, 305, 96}, tab location
  // 97).
  // Why it matters: Finding 28 of the defect analysis of 2026-12-06: NaN
  // passed both clamps of the decorator, made the tab's frame NaN and was
  // converted to the unsigned offset (undefined); settings may come from a
  // damaged file.
  //
  // Given
  const LookFrames frames;
  FramedApp app;
  std::vector<BMessage> after(3);

  // When
  (void)app.Window().find("probe").run([&](BView& view) {
    BWindow& window = *view.Window();
    const float locations[] = {30.0f, std::numeric_limits<float>::quiet_NaN(),
                               std::numeric_limits<float>::infinity()};
    for (std::size_t i = 0; i < after.size(); i++) {
      BMessage settings;
      (void)settings.AddFloat("tab location", locations[i]);
      (void)window.SetDecoratorSettings(settings);
      (void)window.GetDecoratorSettings(&after[i]);
    }
  });

  // Then
  EXPECT_EQ(after[0].GetRect("tab frame", {}), (gfx::Rect{125, 76, 238, 96}));
  EXPECT_EQ(after[1].GetRect("tab frame", {}), (gfx::Rect{125, 76, 238, 96}));
  EXPECT_EQ(after[1].GetFloat("tab location", -1), 30);
  EXPECT_EQ(after[2].GetRect("tab frame", {}), (gfx::Rect{192, 76, 305, 96}));
  EXPECT_EQ(after[2].GetFloat("tab location", -1), 97);
}

TEST(WindowFramesTest, AnOuterSizeBelowTheFrameLeavesAnEmptyContent) {
  // What is tested: A framed window (the frame adds 10 × 29 to the
  // content) whose root view lays out the view "probe"; the window system
  // reports an outer size of 2 × 2, then of 0 × 0, both smaller than the
  // frame (GNOME may report such a size for a transparent window).
  // Success criteria: After each, the content is empty, not negative:
  // Bounds() and the root view's bounds are {0, 0, 0, 0}, the layout puts
  // "probe" at {0, 0, 0, 0}, the window system is told a content size of
  // 0 × 0, and the window still shows its frame: 53 × 29, as wide as the
  // tab with room for its two buttons.
  // Why it matters: The content size is the outer size less the frame;
  // unclamped, it became negative and reached the views, the layout and
  // the window system (open question Q20 of the defect analysis).
  //
  // Given
  const LookFrames frames;
  FramedApp app;
  const ViewRef probe = app.Window().find("probe");
  ASSERT_TRUE(probe
                  .run([](BView& view) {
                    (void)view.Window()->SetLayout(
                        std::make_unique<BGroupLayout>(BOrientation::Vertical));
                  })
                  .has_value());

  for (const gfx::Size outer : {gfx::Size{2, 2}, gfx::Size{0, 0}}) {
    // When
    HeadlessWindow* window = app.Platform();
    ASSERT_NE(window, nullptr);
    window->ResizeTo(outer);
    BMessage resized(kWindowResized);
    (void)resized.AddFloat("width", outer.w);
    (void)resized.AddFloat("height", outer.h);
    ASSERT_TRUE(window->Send(resized).has_value());
    (void)app.Drive().wait_for_idle();
    gfx::Rect bounds = {-1, -1, -1, -1};
    gfx::Rect root = {-1, -1, -1, -1};
    ASSERT_TRUE(probe
                    .run([&](BView& view) {
                      bounds = view.Window()->Bounds();
                      if (const BView* parent = view.Parent()) {
                        root = parent->Bounds();
                      }
                    })
                    .has_value());
    const std::optional<gfx::Rect> laidOut = probe.frame();
    const gfx::Size content = window->FrameLayout().contentSize;
    const std::expected<BBitmap, Error> shown = app.Window().capture_frame();

    // Then
    EXPECT_EQ(bounds, (gfx::Rect{0, 0, 0, 0})) << outer.w << " x " << outer.h;
    EXPECT_EQ(root, (gfx::Rect{0, 0, 0, 0})) << outer.w << " x " << outer.h;
    EXPECT_EQ(laidOut, (gfx::Rect{0, 0, 0, 0})) << outer.w << " x " << outer.h;
    EXPECT_EQ(content.w, 0) << outer.w << " x " << outer.h;
    EXPECT_EQ(content.h, 0) << outer.w << " x " << outer.h;
    ASSERT_TRUE(shown.has_value()) << outer.w << " x " << outer.h;
    EXPECT_EQ(shown->Bounds(), (gfx::Rect{0, 0, 53, 29}))
        << outer.w << " x " << outer.h;
  }
}

TEST(WindowFramesTest, ZoomOnAScreenBelowTheFrameGivesAnEmptyContent) {
  // What is tested: A framed window on a headless screen whose usable part
  // is 4 × 4, smaller than the frame (10 × 29 around the content); Zoom()
  // is called twice.
  // Success criteria: The first Zoom() makes the content empty (0 × 0),
  // not negative; the second finds the size it gave and puts the window
  // back to {100, 100, 300, 200}.
  // Why it matters: The zoom size is the screen less the frame; a negative
  // one went to the Zoom() hook and never matched the window's size, so
  // the window could not be zoomed back.
  //
  // Given
  const LookFrames frames;
  HeadlessPlatform::Options options;
  options.usable = {0, 0, 4, 4};
  FramedApp app({}, BWindowLook::Titled, options);
  const ViewRef probe = app.Window().find("probe");

  // When
  ASSERT_TRUE(
      probe.run([](BView& view) { view.Window()->Zoom(); }).has_value());
  const gfx::Rect zoomed = app.Frame();
  ASSERT_TRUE(
      probe.run([](BView& view) { view.Window()->Zoom(); }).has_value());
  const gfx::Rect back = app.Frame();

  // Then
  EXPECT_EQ(zoomed.Width(), 0);
  EXPECT_EQ(zoomed.Height(), 0);
  EXPECT_EQ(back, (gfx::Rect{100, 100, 300, 200}));
}

TEST(WindowFramesTest, TheTabOfANarrowWindowStaysAtItsLeftEdge) {
  // What is tested: A framed window resized to 4 × 4, narrower than its
  // tab; SetDecoratorSettings() with a "tab location" of 30.
  // Success criteria: The tab stays where it begins, at the frame's left
  // edge: "tab frame" starts at x = 95 before and after, and the "tab
  // location" stays 0.
  // Why it matters: The room for the tab is the frame's width less the
  // tab's; for a window narrower than its tab it was negative, the tab
  // moved off the window and its offset was a negative float cast to an
  // unsigned integer.
  //
  // Given
  const LookFrames frames;
  FramedApp app;
  const ViewRef probe = app.Window().find("probe");
  BMessage before;
  BMessage after;
  std::expected<void, Error> set = Failure(ErrorCode::NotFound);
  ASSERT_TRUE(probe
                  .run([&](BView& view) {
                    BWindow& window = *view.Window();
                    window.ResizeTo(4, 4);
                    (void)window.GetDecoratorSettings(&before);
                  })
                  .has_value());

  // When
  ASSERT_TRUE(probe
                  .run([&](BView& view) {
                    BWindow& window = *view.Window();
                    BMessage settings;
                    (void)settings.AddFloat("tab location", 30);
                    set = window.SetDecoratorSettings(settings);
                    (void)window.GetDecoratorSettings(&after);
                  })
                  .has_value());

  // Then
  EXPECT_TRUE(set.has_value());
  EXPECT_EQ(before.GetRect("tab frame", {}).x0, 95);
  EXPECT_EQ(after.GetRect("tab frame", {}).x0, 95);
  EXPECT_EQ(after.GetFloat("tab location", -1), 0);
}

TEST(WindowFramesTest, NegativeSizeLimitsKeepTheContentEmpty) {
  // What is tested: A framed window gets size limits of -50 to -10 (both
  // dimensions); then ResizeTo(-20, -20).
  // Success criteria: GetSizeLimits() gives 0 to 0 (Haiku's app_server
  // keeps the minimum at 0 or more and the maximum at the minimum or
  // more); the content is 0 × 0 after either call, and the window system
  // is told a content size of 0 × 0.
  // Why it matters: The limits bound every size the window takes (resize,
  // border drags, zoom); a negative one let a negative size through.
  //
  // Given
  const LookFrames frames;
  FramedApp app;
  const ViewRef probe = app.Window().find("probe");
  float minWidth = -1;
  float maxWidth = -1;
  float minHeight = -1;
  float maxHeight = -1;
  gfx::Rect limited = {-1, -1, -1, -1};
  gfx::Rect resized = {-1, -1, -1, -1};

  // When
  ASSERT_TRUE(probe
                  .run([&](BView& view) {
                    BWindow& window = *view.Window();
                    window.SetSizeLimits(-50, -10, -50, -10);
                    window.GetSizeLimits(&minWidth, &maxWidth, &minHeight,
                                         &maxHeight);
                    limited = window.Bounds();
                    window.ResizeTo(-20, -20);
                    resized = window.Bounds();
                  })
                  .has_value());
  (void)app.Drive().wait_for_idle();
  const gfx::Size content = app.Platform()->FrameLayout().contentSize;

  // Then
  EXPECT_EQ(minWidth, 0);
  EXPECT_EQ(maxWidth, 0);
  EXPECT_EQ(minHeight, 0);
  EXPECT_EQ(maxHeight, 0);
  EXPECT_EQ(limited, (gfx::Rect{0, 0, 0, 0}));
  EXPECT_EQ(resized, (gfx::Rect{0, 0, 0, 0}));
  EXPECT_EQ(content.w, 0);
  EXPECT_EQ(content.h, 0);
}

TEST(WindowFramesTest, ALookSuppliesTheWindowsFrame) {
  // What is tested: A framed window in the look "stub-frame", whose frame
  //   (StubDecorator) is a title bar of 24 with the close, minimize and zoom
  //   buttons at its left; the same window with BWindowFlag::NotMinimizable.
  // Success criteria: The content keeps its place {100, 100, 300, 200} and
  //   lies 24 below the window's top; the window system is told the three
  //   buttons as areas the window gets the mouse in, in window coordinates
  //   ({4, 4, 20, 20}, {24, 4, 40, 20}, {44, 4, 60, 20}); without the
  //   minimize button when the window is not minimizable.
  // Why it matters: A look outside NewGUI (the macOS look, a plugin) draws
  //   its own frame through CreateWindowDecorator(); under Wayland the
  //   window system moves the window by itself and passes on clicks only
  //   in the areas it was told of, so a button missing there could not be
  //   clicked.
  //
  // Given
  const LookFrames frames;
  const StubFrame look;
  const auto buttons = [](const WindowFrameLayout& layout) {
    std::vector<gfx::Rect> normal;
    for (const WindowFrameArea& area : layout.areas) {
      if (area.hit == WindowFrameHit::Normal) {
        normal.push_back(area.rect);
      }
    }
    return normal;
  };

  // When
  std::vector<gfx::Rect> all;
  gfx::Point offset;
  gfx::Rect content;
  {
    FramedApp app;
    content = app.Frame();
    offset = app.Platform()->FrameLayout().contentOffset;
    all = buttons(app.Platform()->FrameLayout());
  }
  FramedApp notMinimizable(BWindowFlag::NotMinimizable);
  const std::vector<gfx::Rect> two =
      buttons(notMinimizable.Platform()->FrameLayout());

  // Then
  EXPECT_EQ(content, (gfx::Rect{100, 100, 300, 200}));
  EXPECT_EQ(offset, (gfx::Point{0, 24}));
  EXPECT_EQ(all, (std::vector<gfx::Rect>{
                     {4, 4, 20, 20}, {44, 4, 60, 20}, {24, 4, 40, 20}}));
  EXPECT_EQ(two, (std::vector<gfx::Rect>{{4, 4, 20, 20}, {44, 4, 60, 20}}));
}

// The StubDecorator with strips of 4 left and right of the content where
// the primary button resizes the window (ResizeAreas()).
class EdgeDecorator : public StubDecorator {
 public:
  using StubDecorator::StubDecorator;

  gfx::Rect Bounds() const override {
    const gfx::Rect bounds = StubDecorator::Bounds();
    return {bounds.x0 - 4, bounds.y0, bounds.x1 + 4, bounds.y1};
  }

  std::vector<gfx::Rect> Footprint() const override {
    std::vector<gfx::Rect> footprint = StubDecorator::Footprint();
    for (const ResizeArea& area : _Strips()) {
      footprint.push_back(area.rect);
    }
    return footprint;
  }

  std::vector<ResizeArea> ResizeAreas() const override { return _Strips(); }

 private:
  std::vector<ResizeArea> _Strips() const {
    const gfx::Size size = ContentSize();
    return {{{-4, 0, 0, size.h}, Region::LeftBorder},
            {{size.w, 0, size.w + 4, size.h}, Region::RightBorder}};
  }
};

// The look "edge-frame", whose frame is the EdgeDecorator, current for the
// duration of a test.
class EdgeFrame {
 public:
  EdgeFrame() : fLook((_Register(), "edge-frame")) {}

 private:
  class Look : public StubLook {
   public:
    LookInfo Info() const override {
      return {"edge-frame", "Stub with edges", 1, ConformanceLevel::C1, {}};
    }

    std::unique_ptr<WindowDecorator> CreateWindowDecorator(
        const text::TextSystem& text) const override {
      return std::make_unique<EdgeDecorator>(text);
    }
  };

  static bool _Register() {
    static const bool registered = LookRegistry::Default().Register(
        "edge-frame", [] { return std::make_shared<const Look>(); });
    return registered;
  }

  ScopedLook fLook;
};

TEST(WindowFramesTest, AFrameMayResizeAtItsEdges) {
  // What is tested: A framed window of 200 x 100 at (100, 100) whose frame
  //   has strips of 4 left and right of the content where the primary
  //   button resizes it (ResizeAreas()); the right strip dragged 30 to the
  //   right, then the left strip 20 to the left; the same window not
  //   resizable.
  // Success criteria: The window system is told the strips as areas that
  //   resize at the left and right side, in window coordinates
  //   ({0, 24, 4, 124}, {204, 24, 208, 124}). The first drag makes the
  //   content 230 wide at the same place, the second 250 wide from x = 80.
  //   Not resizable, the strips are no such areas.
  // Why it matters: macOS's windows resize at every edge with the primary
  //   button, where Haiku's move; SDL does not resize them by itself under
  //   macOS, so NewGUI does (18.9).
  //
  // Given
  const LookFrames frames;
  const EdgeFrame look;
  const auto resizing = [](const WindowFrameLayout& layout) {
    std::vector<std::pair<gfx::Rect, WindowFrameHit>> areas;
    for (const WindowFrameArea& area : layout.areas) {
      if (area.hit == WindowFrameHit::ResizeLeft ||
          area.hit == WindowFrameHit::ResizeRight) {
        areas.emplace_back(area.rect, area.hit);
      }
    }
    return areas;
  };

  // When
  std::vector<std::pair<gfx::Rect, WindowFrameHit>> areas;
  gfx::Rect wider;
  gfx::Rect leftward;
  {
    FramedApp app;
    areas = resizing(app.Platform()->FrameLayout());
    (void)app.Drive().drag(app.Window(), {202, 50}, {232, 50});
    wider = app.Frame();
    // one step: the driver gives its points relative to the window, which
    // moves left as it grows
    (void)app.Drive().drag(app.Window(), {-2, 50}, {-22, 50}, 1);
    leftward = app.Frame();
  }
  FramedApp fixed(BWindowFlag::NotResizable);
  const auto none = resizing(fixed.Platform()->FrameLayout());

  // Then
  const std::vector<std::pair<gfx::Rect, WindowFrameHit>> expected = {
      {{0, 24, 4, 124}, WindowFrameHit::ResizeLeft},
      {{204, 24, 208, 124}, WindowFrameHit::ResizeRight}};
  EXPECT_EQ(areas, expected);
  EXPECT_EQ(wider, (gfx::Rect{100, 100, 330, 200}));
  EXPECT_EQ(leftward, (gfx::Rect{80, 100, 330, 200}));
  EXPECT_TRUE(none.empty());
}

TEST(WindowFramesTest, TheFrameShowsTheResizeCursorWhereItResizes) {
  // What is tested: The mouse moved over a framed window whose frame
  //   resizes at strips of 4 left and right of the content (EdgeDecorator):
  //   onto the right strip, into the content, onto the left strip, out of
  //   the window; the same window not resizable, the mouse on the right
  //   strip.
  // Success criteria: On a strip the cursor is the resize cursor between
  //   east and west; in the content and outside the window the arrow. Not
  //   resizable, the arrow on the strip too.
  // Why it matters: Under macOS the window system resizes nothing at
  //   NewGUI's frame (SDL only moves there), so it shows no resize cursor
  //   either; the frame showed none in the macOS look's desktop test.
  //
  // Given
  const LookFrames frames;
  const EdgeFrame look;
  const auto cursor = [](FramedApp& app) {
    return static_cast<BCursorID>(app.Host().Cursor().system);
  };

  // When
  std::vector<BCursorID> shown;
  {
    FramedApp app;
    app.Mouse(kMouseMoved, {202, 50}, 0);
    shown.push_back(cursor(app));
    app.Mouse(kMouseMoved, {100, 50}, 0);
    shown.push_back(cursor(app));
    app.Mouse(kMouseMoved, {-2, 50}, 0);
    shown.push_back(cursor(app));
    BMessage left(kMouseMoved);
    (void)left.AddPoint("where", {1, 50});
    (void)left.AddBool("be:exited", true);
    (void)app.Platform()->Send(left);
    (void)app.Drive().wait_for_idle();
    shown.push_back(cursor(app));
  }
  FramedApp fixed(BWindowFlag::NotResizable);
  fixed.Mouse(kMouseMoved, {202, 50}, 0);
  const BCursorID notResizable = cursor(fixed);

  // Then
  EXPECT_EQ(shown, (std::vector<BCursorID>{
                       BCursorID::ResizeEastWest, BCursorID::SystemDefault,
                       BCursorID::ResizeEastWest, BCursorID::SystemDefault}));
  EXPECT_EQ(notResizable, BCursorID::SystemDefault);
}

TEST(WindowFramesTest, AWindowWithoutBorderLeavesItsFrameBehind) {
  // What is tested: A framed window of 200 x 100 at (100, 100) whose frame
  //   resizes at strips of 4 left and right of the content (EdgeDecorator):
  //   the mouse moved onto the right strip, then the window made NoBorder;
  //   in a second window the right strip pressed, the window made NoBorder
  //   and Titled again, the mouse moved 30 to the right and released.
  // Success criteria: On the strip the cursor is the resize cursor;
  //   without the frame it is the arrow at once. The window made Titled
  //   again keeps its size: the press on the frame that went away resizes
  //   nothing.
  // Why it matters: Finding 30 of the defect analysis of 2026-12-06:
  //   SetLook(NoBorder) dropped the frame but kept its cursor and its
  //   drag, so the resize cursor stayed for good (a borderless toggle)
  //   and a later frame went on with the old drag.
  //
  // Given
  const LookFrames frames;
  const EdgeFrame look;
  const auto cursor = [](FramedApp& app) {
    return static_cast<BCursorID>(app.Host().Cursor().system);
  };

  // When
  BCursorID onStrip = BCursorID::SystemDefault;
  BCursorID withoutBorder = BCursorID::SystemDefault;
  {
    FramedApp app;
    app.Mouse(kMouseMoved, {202, 50}, 0);
    onStrip = cursor(app);
    (void)app.ChangeLook(BWindowLook::NoBorder);
    withoutBorder = cursor(app);
  }
  gfx::Rect after;
  {
    FramedApp app;
    app.Mouse(kMouseMoved, {202, 50}, 0);
    app.Mouse(kMouseDown, {202, 50}, 1);
    (void)app.ChangeLook(BWindowLook::NoBorder);
    (void)app.ChangeLook(BWindowLook::Titled);
    app.Mouse(kMouseMoved, {232, 50}, 1);
    app.Mouse(kMouseUp, {232, 50}, 0);
    after = app.Frame();
  }

  // Then
  EXPECT_EQ(onStrip, BCursorID::ResizeEastWest);
  EXPECT_EQ(withoutBorder, BCursorID::SystemDefault);
  EXPECT_EQ(after, (gfx::Rect{100, 100, 300, 200}));
}

TEST(WindowFramesTest, TheMinimizeButtonMinimizes) {
  // What is tested: A framed window in the look "stub-frame"; its minimize
  //   button is pressed, the mouse leaves it and is released; then it is
  //   clicked. A window with BWindowFlag::NotMinimizable is clicked at the
  //   same place.
  // Success criteria: Leaving the button before the release keeps the
  //   window shown; the click minimizes it. The window that is not
  //   minimizable stays shown (there the title bar is, which moves it).
  // Why it matters: Haiku's frames have no minimize button, the macOS
  //   frame has one; like close and zoom, only a release on the button
  //   counts (Haiku's DecoratorButtonState).
  //
  // Given
  const LookFrames frames;
  const StubFrame look;

  // When
  bool keptShown = false;
  bool minimized = false;
  {
    FramedApp app;
    app.Mouse(kMouseDown, {32, -12}, 1);
    app.Mouse(kMouseMoved, {100, 50}, 1);
    app.Mouse(kMouseUp, {100, 50}, 0);
    keptShown = !app.Platform()->IsMinimized();
    ASSERT_TRUE(app.Drive().click_at(app.Window(), {32, -12}).has_value());
    (void)app.Drive().wait_for_idle();
    minimized = app.Platform()->IsMinimized();
  }
  FramedApp notMinimizable(BWindowFlag::NotMinimizable);
  ASSERT_TRUE(notMinimizable.Drive()
                  .click_at(notMinimizable.Window(), {32, -12})
                  .has_value());
  (void)notMinimizable.Drive().wait_for_idle();

  // Then
  EXPECT_TRUE(keptShown);
  EXPECT_TRUE(minimized);
  EXPECT_FALSE(notMinimizable.Platform()->IsMinimized());
}

TEST(WindowFramesTest, TheFrameShowsWhatTheMouseIsOver) {
  // What is tested: A framed window in the look "stub-frame"; the mouse
  //   moves onto the close button, onto the minimize button, into the
  //   content, onto the close button again, and leaves the window.
  // Success criteria: After each move the window has drawn its frame anew
  //   with the part under the mouse: the close button, the minimize button,
  //   none in the content and none once the mouse has left the window.
  // Why it matters: The macOS frame shows the symbols of its buttons only
  //   while the mouse is over them; a frame the window did not draw anew,
  //   or a hover it did not clear on leaving, would keep them shown.
  //
  // Given
  const LookFrames frames;
  const StubFrame look;
  FramedApp app;
  const auto drawn = []() { return StubDecorator::LastDrawnHover().load(); };

  // When
  app.Mouse(kMouseMoved, {12, -12}, 0);
  const Region onClose = drawn();
  app.Mouse(kMouseMoved, {32, -12}, 0);
  const Region onMinimize = drawn();
  app.Mouse(kMouseMoved, {100, 50}, 0);
  const Region inContent = drawn();
  app.Mouse(kMouseMoved, {12, -12}, 0);
  BMessage left(kMouseMoved);
  (void)left.AddPoint("where", {12, 12});
  (void)left.AddInt32("buttons", 0);
  (void)left.AddBool("be:exited", true);
  ASSERT_TRUE(app.Platform()->Send(left).has_value());
  (void)app.Drive().wait_for_idle();
  const Region outside = drawn();

  // Then
  EXPECT_EQ(onClose, Region::CloseButton);
  EXPECT_EQ(onMinimize, Region::MinimizeButton);
  EXPECT_EQ(inContent, Region::None);
  EXPECT_EQ(outside, Region::None);
}

}  // namespace
