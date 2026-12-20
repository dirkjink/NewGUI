/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The frames NewGUI draws around windows (WindowFrames::look, specification
// 24 point 9): the look's decorator (Haiku's BeDecorator for "be") around
// the content, on the headless platform, and what the mouse does on it, as
// Haiku's DefaultWindowBehaviour. Text metrics are FixedTextSystem's (size
// 12, ascent 9, descent 3, 7 pixels per byte), so the frame has Haiku's
// sizes: a border of 5, a tab of 20 rows above it.

#include "look/stub_decorator.hpp"
#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"
#include "support/scoped_environment.hpp"
#include "support/scoped_look.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/group_layout.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/decorator.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;
using Region = ngui::look::WindowDecorator::Region;

// The frames of the look for the windows of a test.
class LookFrames {
 public:
  LookFrames() { Application::set_window_frames(WindowFrames::look); }

  ~LookFrames() { Application::set_window_frames(WindowFrames::system); }

  LookFrames(const LookFrames&) = delete;
  LookFrames& operator=(const LookFrames&) = delete;
  LookFrames(LookFrames&&) = delete;
  LookFrames& operator=(LookFrames&&) = delete;
};

// The look "stub-frame" (StubFrameLook, whose frame is the StubDecorator)
// current for the duration of a test; registered with the process's
// registry on first use.
class StubFrame {
 public:
  StubFrame() : look_((register_look(), std::string_view("stub-frame"))) {}

 private:
  static bool register_look() {
    static const bool registered =
        look::LookRegistry::get_default()
            .add("stub-frame",
                 [] { return std::make_shared<const StubFrameLook>(); })
            .has_value();
    return registered;
  }

  ScopedLook look_;
};

// A window "Frames" of 200 × 100 at (100, 100) with \a flags, drawing into
// pixel buffers, with an empty view "probe"; it counts its quit requests
// that were granted.
class FramedWindow : public Window {
 public:
  explicit FramedWindow(WindowFlags flags = {},
                        WindowLook look = WindowLook::titled)
      : Window({100, 100, 300, 200}, "Frames", look, flags) {
    (void)use_backend(std::make_unique<PixelBackend>());
    // an empty view to run code on the window's thread with
    add_child(std::make_unique<View>(gfx::Rect{0, 0, 0, 0}, "probe",
                                     follow_left_top, ViewFlags()));
  }

  // change_look: set_look() with the int32 "look", or set_type() with the
  // int32 "type"; the reply tells window_look(), feel() and type().
  void message_received(Message* message) override {
    if (message->what != change_look) {
      Window::message_received(message);
      return;
    }
    if (message->has_int32("look")) {
      set_look(static_cast<WindowLook>(message->get_int32("look", 0)));
    }
    if (message->has_int32("type")) {
      set_type(static_cast<WindowType>(message->get_int32("type", 0)));
    }
    Message reply(change_look);
    (void)reply.add_int32("look", static_cast<std::int32_t>(window_look()));
    (void)reply.add_int32("feel", static_cast<std::int32_t>(feel()));
    (void)reply.add_int32("type", static_cast<std::int32_t>(type()));
    (void)message->send_reply(reply);
  }

  static constexpr std::uint32_t change_look = four_char_code("CHLK");
};

// The application on the headless platform with a framed window.
class FramedApp {
 public:
  explicit FramedApp(WindowFlags flags = {},
                     WindowLook look = WindowLook::titled,
                     const HeadlessPlatform::Options& options = {})
      : app_("application/x-vnd.ngui-window-frames-test") {
    text::TextSystem::set_default(&text_);
    auto owned = std::make_unique<HeadlessPlatform>(options);
    platform_ = owned.get();
    (void)app_.use_platform(std::move(owned));
    driver_ = std::make_unique<Driver>(app_);
    auto window = std::make_unique<FramedWindow>(flags, look);
    window->show();
    window_ = *Looper::run(std::move(window));
    (void)driver_->wait_for_idle();
  }

  ~FramedApp() {
    (void)window_.send_message(msg_quit_requested);
    (void)window_.wait_for_looper_quit(5s);
    driver_.reset();
    text::TextSystem::set_default(nullptr);
  }
  FramedApp(const FramedApp&) = delete;
  FramedApp& operator=(const FramedApp&) = delete;
  FramedApp(FramedApp&&) = delete;
  FramedApp& operator=(FramedApp&&) = delete;

  Driver& drive() { return *driver_; }

  WindowRef window() { return driver_->window("Frames"); }

  HeadlessPlatform& host() { return *platform_; }

  HeadlessWindow* platform() { return window().platform_window(); }

  gfx::Rect frame() {
    (void)driver_->wait_for_idle();
    return window().frame();
  }

  // A mouse event in the content's coordinates, with \a buttons and
  // \a modifiers, as the window system sends it (in the window).
  void mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons,
             std::uint32_t modifiers = 0) {
    HeadlessWindow* window = platform();
    const gfx::Point offset = window->frame_layout().content_offset;
    Message message(what);
    (void)message.add_point("where", {where.x + offset.x, where.y + offset.y});
    (void)message.add_int32("buttons", buttons);
    (void)message.add_int32("modifiers", static_cast<std::int32_t>(modifiers));
    if (what == msg_mouse_down) {
      (void)message.add_int32("clicks", 1);
    }
    (void)window->send(message);
    (void)driver_->wait_for_idle();
  }

  Messenger messenger() const { return window_; }

  // set_look(\a look) on the window's thread; the reply of change_look.
  Message change_look(WindowLook look) {
    Message request(FramedWindow::change_look);
    (void)request.add_int32("look", static_cast<std::int32_t>(look));
    return change(request);
  }

  // set_type(\a type) on the window's thread; the reply of change_look.
  Message change_type(WindowType type) {
    Message request(FramedWindow::change_look);
    (void)request.add_int32("type", static_cast<std::int32_t>(type));
    return change(request);
  }

 private:
  Message change(const Message& request) {
    Message reply;
    (void)window_.send_message(request, &reply, 5s);
    (void)driver_->wait_for_idle();
    return reply;
  }

 public:
 private:
  TestEnvironment environment_;
  FixedTextSystem text_;
  Application app_;
  HeadlessPlatform* platform_ = nullptr;
  std::unique_ptr<Driver> driver_;
  Messenger window_;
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
  const FixedTextSystem text;
  std::unique_ptr<look::details::Decorator> decorator =
      look::details::make_decorator("be", text);
  ASSERT_NE(decorator, nullptr);

  // When
  decorator->set_title("Frames");
  decorator->set_content_size({200, 100});
  const gfx::Rect bounds = decorator->bounds();
  const gfx::Rect tab = decorator->tab_rect();
  const gfx::Rect close = decorator->close_rect();
  const gfx::Rect zoom = decorator->zoom_rect();
  const std::vector<Region> regions = {
      decorator->region_at({50, -15}),  decorator->region_at({5, -12}),
      decorator->region_at({95, -12}),  decorator->region_at({-3, 50}),
      decorator->region_at({202, 50}),  decorator->region_at({100, -2}),
      decorator->region_at({100, 102}), decorator->region_at({203, 103}),
      decorator->region_at({150, -15}), decorator->region_at({100, 50})};
  decorator->set_flags(WindowFlag::not_closable | WindowFlag::not_zoomable);
  const gfx::Rect plain_tab = decorator->tab_rect();
  const Region former_close = decorator->region_at({5, -12});
  std::unique_ptr<look::details::Decorator> bordered =
      look::details::make_decorator("be", text);
  bordered->set_window_look(WindowLook::bordered);
  bordered->set_content_size({200, 100});

  // Then
  EXPECT_EQ(decorator->border_width(), 5);
  EXPECT_EQ(tab, (gfx::Rect{-5, -24, 108, -4}));
  EXPECT_EQ(bounds, (gfx::Rect{-5, -24, 205, 105}));
  EXPECT_EQ(close, (gfx::Rect{0, -19, 13, -6}));
  EXPECT_EQ(zoom, (gfx::Rect{90, -19, 103, -6}));
  EXPECT_EQ(regions,
            (std::vector<Region>{
                Region::title_bar, Region::close_button, Region::zoom_button,
                Region::left_border, Region::right_border, Region::top_border,
                Region::bottom_border, Region::right_bottom_corner,
                Region::none, Region::none}));
  EXPECT_EQ(plain_tab, (gfx::Rect{-5, -24, 74, -4}));
  EXPECT_EQ(former_close, Region::title_bar);
  EXPECT_EQ(bordered->border_width(), 1);
  EXPECT_EQ(bordered->bounds(), (gfx::Rect{-1, -1, 201, 101}));
  EXPECT_EQ(bordered->tab_rect(), (gfx::Rect{0, 0, 0, 0}));
}

TEST(WindowFramesTest, ANewDecoratorIsLaidOutWithItsOwnButtons) {
  // What is tested: The decorators of the looks "be", "haiku" and "flat"
  // as make_decorator() gives them, before a window tells them anything;
  // and each again after a title was set and taken back, which lays it out
  // anew in the same state.
  // Success criteria: The new decorator has the tab, the buttons and the
  // bounds of the one laid out anew.
  // Why it matters: The first layout ran in the constructor of the base
  // class, where a decorator's own button sizes (the BeDecorator's offset
  // of 5 and size of the tab's height - 7) are not used yet; a decorator
  // asked before the window's setters answered with the base geometry.
  //
  // Given
  const FixedTextSystem text;

  for (const char* id : {"be", "haiku", "flat"}) {
    SCOPED_TRACE(id);
    // When
    const std::unique_ptr<look::details::Decorator> fresh =
        look::details::make_decorator(id, text);
    const std::unique_ptr<look::details::Decorator> again =
        look::details::make_decorator(id, text);
    ASSERT_TRUE(fresh != nullptr && again != nullptr);
    again->set_title("x");
    again->set_title("");

    // Then
    EXPECT_EQ(fresh->tab_rect(), again->tab_rect());
    EXPECT_EQ(fresh->close_rect(), again->close_rect());
    EXPECT_EQ(fresh->zoom_rect(), again->zoom_rect());
    EXPECT_EQ(fresh->bounds(), again->bounds());
  }
}

TEST(WindowFramesTest, AWindowGetsTheFrameOfItsLook) {
  // What is tested: An application on the headless platform (which has
  // transparent windows) asks for the frames of the look; a titled window
  // "Frames" of 200 × 100 at (100, 100) in the look "be". Then a window
  // without that wish.
  // Success criteria: The platform's window is the content with the
  // frame: {95, 76, 305, 205}; the content lies at (5, 24) in it; the
  // frame's shape has the four borders and the tab. frame() stays the
  // content, {100, 100, 300, 200}; a click into the content reaches the
  // content's coordinates as before (the driver places it by the layout).
  // Without the wish the platform's window is the content itself.
  // Why it matters: Programs keep Haiku's meaning of frame() and of view
  // coordinates, while the window system gets the whole window and knows
  // where the content is.
  //
  // Given
  std::optional<gfx::Rect> outer;
  extension::WindowFrameLayout layout;
  gfx::Rect content{};
  {
    const LookFrames frames;
    FramedApp app;

    // When
    outer = app.platform()->frame();
    layout = app.platform()->frame_layout();
    content = app.frame();
  }
  FramedApp plain;
  const gfx::Rect plain_outer = plain.platform()->frame();
  const extension::WindowFrameLayout plain_layout =
      plain.platform()->frame_layout();

  // Then
  ASSERT_TRUE(outer.has_value());
  EXPECT_EQ(*outer, (gfx::Rect{95, 76, 305, 205}));
  EXPECT_EQ(layout.content_offset, (gfx::Point{5, 24}));
  EXPECT_EQ(layout.shape.size(), 5U);
  EXPECT_EQ(content, (gfx::Rect{100, 100, 300, 200}));
  EXPECT_EQ(plain_outer, (gfx::Rect{100, 100, 300, 200}));
  EXPECT_EQ(plain_layout.content_offset, (gfx::Point{0, 0}));
  EXPECT_TRUE(plain_layout.shape.empty());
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
  const WindowRef window = app.window();

  // When
  ASSERT_TRUE(app.drive().drag(window, {50, -15}, {90, 15}, 1).has_value());
  const gfx::Rect moved = app.frame();
  const float tab_before = app.platform()->frame_layout().shape.back().x0;
  app.mouse(msg_mouse_down, {50, -15}, 1,
            static_cast<std::uint32_t>(Modifier::shift));
  app.mouse(msg_mouse_moved, {110, -15}, 1,
            static_cast<std::uint32_t>(Modifier::shift));
  app.mouse(msg_mouse_up, {110, -15}, 0,
            static_cast<std::uint32_t>(Modifier::shift));
  const gfx::Rect slid = app.frame();
  const float tab_after = app.platform()->frame_layout().shape.back().x0;

  // Then
  EXPECT_EQ(moved, (gfx::Rect{140, 130, 340, 230}));
  EXPECT_EQ(slid, moved);
  EXPECT_FLOAT_EQ(tab_after - tab_before, 60);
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
  const WindowRef window = app.window();

  // When
  ASSERT_TRUE(app.drive().drag(window, {203, 103}, {253, 123}).has_value());
  const gfx::Rect cornered = app.frame();
  app.mouse(msg_mouse_down, {-3, 50}, 2);
  app.mouse(msg_mouse_moved, {-33, 50}, 2);
  app.mouse(msg_mouse_up, {-33, 50}, 0);
  const gfx::Rect bordered = app.frame();
  const gfx::Rect outer = app.platform()->frame();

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
  const WindowRef window = app.window();

  // When
  ASSERT_TRUE(app.drive().click_at(window, {95, -12}).has_value());
  const gfx::Rect zoomed = app.frame();
  ASSERT_TRUE(app.drive().click_at(window, {95, -12}).has_value());
  const gfx::Rect back = app.frame();
  app.mouse(msg_mouse_down, {5, -12}, 1);
  app.mouse(msg_mouse_moved, {50, 50}, 1);
  app.mouse(msg_mouse_up, {50, 50}, 0);
  const bool kept = app.messenger().is_valid();
  ASSERT_TRUE(app.drive().click_at(window, {5, -12}).has_value());
  const bool closed = app.messenger().wait_for_looper_quit(5s).has_value();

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
  FramedApp app(WindowFlag::not_closable | WindowFlag::not_zoomable |
                WindowFlag::not_resizable);
  const WindowRef window = app.window();

  // When
  ASSERT_TRUE(app.drive().click_at(window, {5, -12}).has_value());
  ASSERT_TRUE(app.drive().click_at(window, {60, -12}).has_value());
  ASSERT_TRUE(app.drive().drag(window, {203, 103}, {253, 123}, 1).has_value());
  const gfx::Rect after_corner = app.frame();
  app.mouse(msg_mouse_down, {-3, 50}, 2);
  app.mouse(msg_mouse_moved, {-33, 50}, 2);
  app.mouse(msg_mouse_up, {-33, 50}, 0);
  const gfx::Rect after_border = app.frame();
  const bool open = app.messenger().is_valid();

  // Then
  EXPECT_TRUE(open);
  // the corner is a border without resizing: dragging it moves the window
  EXPECT_EQ(after_corner, (gfx::Rect{150, 120, 350, 220}));
  EXPECT_EQ(after_border, after_corner);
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
  const FixedTextSystem text;

  for (const char* look : {"haiku", "flat"}) {
    // When
    std::unique_ptr<look::details::Decorator> decorator =
        look::details::make_decorator(look, text);
    ASSERT_NE(decorator, nullptr) << look;
    decorator->set_title("Frames");
    decorator->set_content_size({200, 100});

    // Then
    EXPECT_EQ(decorator->border_width(), 5) << look;
    EXPECT_EQ(decorator->tab_rect(), (gfx::Rect{-5, -24, 110, -4})) << look;
    EXPECT_EQ(decorator->close_rect(), (gfx::Rect{0, -19, 12, -7})) << look;
    EXPECT_EQ(decorator->zoom_rect(), (gfx::Rect{93, -19, 105, -7})) << look;
  }
  EXPECT_EQ(look::details::make_decorator("plugin", text), nullptr);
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
  const auto tab_width = [&app]() {
    const gfx::Rect tab = app.platform()->frame_layout().shape.back();
    return tab.x1 - tab.x0;
  };
  const float be = tab_width();

  // When
  (void)look::LookRegistry::get_default().set_current("haiku");
  const gfx::Rect content = app.frame();
  const float haiku = tab_width();
  (void)look::LookRegistry::get_default().set_current("be");
  (void)app.drive().wait_for_idle();
  const float back = tab_width();

  // Then
  EXPECT_FLOAT_EQ(be, 113);
  EXPECT_FLOAT_EQ(haiku, 115);
  EXPECT_EQ(content, (gfx::Rect{100, 100, 300, 200}));
  EXPECT_FLOAT_EQ(back, 113);
}

TEST(WindowFramesTest, TheFrameCanBeAnotherLooksThanTheControls) {
  // What is tested: set_window_frames(Look, "haiku") while "be" is the
  // current look; a framed window; the current look becomes "haiku", then
  // "be" again. Then set_window_frames(Look, "no-such-look") and another
  // framed window.
  // Success criteria: window_frames_look() is "haiku"; the window's tab is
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
  Application::set_window_frames(WindowFrames::look, "haiku");
  const std::string chosen = Application::window_frames_look();
  float tab = 0;
  float after_haiku = 0;
  float after_be = 0;
  {
    FramedApp app;
    const auto tab_width = [&app]() {
      const gfx::Rect bar = app.platform()->frame_layout().shape.back();
      return bar.x1 - bar.x0;
    };

    // When
    tab = tab_width();
    (void)look::LookRegistry::get_default().set_current("haiku");
    (void)app.drive().wait_for_idle();
    after_haiku = tab_width();
    (void)look::LookRegistry::get_default().set_current("be");
    (void)app.drive().wait_for_idle();
    after_be = tab_width();
  }
  Application::set_window_frames(WindowFrames::look, "no-such-look");
  float fallback = 0;
  {
    FramedApp app;
    const gfx::Rect bar = app.platform()->frame_layout().shape.back();
    fallback = bar.x1 - bar.x0;
  }

  // Then
  EXPECT_EQ(chosen, "haiku");
  EXPECT_FLOAT_EQ(tab, 115);
  EXPECT_FLOAT_EQ(after_haiku, 115);
  EXPECT_FLOAT_EQ(after_be, 115);
  EXPECT_FLOAT_EQ(fallback, 113);
}

TEST(WindowFramesTest, TheEnvironmentChoosesTheFramesLook) {
  // What is tested: An application started with
  // NGUI_WINDOW_FRAMES=look:haiku while "be" is the current look, and a
  // framed window; set_window_frames(System) afterwards.
  // Success criteria: window_frames() is Look and window_frames_look()
  // "haiku"; the window's tab is Haiku's (115 pixels); after
  // set_window_frames(System) window_frames_look() is empty again.
  // Why it matters: As the other choices, the frame's look can be chosen
  // without changing the program.
  //
  // Given
  const ScopedEnvironment variable("NGUI_WINDOW_FRAMES", "look:haiku");
  WindowFrames whose = WindowFrames::system;
  std::string chosen;
  float tab = 0;
  {
    FramedApp app;
    whose = Application::window_frames();
    chosen = Application::window_frames_look();
    const gfx::Rect bar = app.platform()->frame_layout().shape.back();
    tab = bar.x1 - bar.x0;
  }
  Application::set_window_frames(WindowFrames::system);

  // Then
  EXPECT_EQ(whose, WindowFrames::look);
  EXPECT_EQ(chosen, "haiku");
  EXPECT_FLOAT_EQ(tab, 115);
  EXPECT_TRUE(Application::window_frames_look().empty());
}

TEST(WindowFramesTest, ZoomLeavesTheSystemsPanelsFree) {
  // What is tested: A framed window on a headless screen of 1920 × 1080
  // whose top 32 rows are a panel of the system (usable {0, 32, 1920,
  // 1080}, as GNOME's top bar); the zoom button is clicked.
  // Success criteria: The content becomes {5, 56, 1915, 1075}: the window
  // with its frame fills the usable part, the tab right below the panel.
  // Why it matters: Haiku's zoom() leaves Deskbar free; the window systems
  // of other platforms refuse a window larger than their usable area
  // (GNOME's Mutter kept the old size, the content no longer fitted).
  //
  // Given
  const LookFrames frames;
  HeadlessPlatform::Options options;
  options.usable = {0, 32, 1920, 1080};
  FramedApp app({}, WindowLook::titled, options);
  const WindowRef window = app.window();

  // When
  ASSERT_TRUE(app.drive().click_at(window, {95, -12}).has_value());
  const gfx::Rect zoomed = app.frame();

  // Then
  EXPECT_EQ(zoomed, (gfx::Rect{5, 56, 1915, 1075}));
}

TEST(WindowFramesTest, TheLookChangesWhileTheWindowIsThere) {
  // What is tested: A titled window with the look's frame (look "be"),
  // made bordered, then without a border, then titled again
  // (set_look()).
  // Success criteria: The platform's window grows and shrinks around the
  // content: with the tab {95, 76, 305, 205}, bordered a border of one
  // pixel (Haiku's B_BORDERED_WINDOW_LOOK) without the tab
  // {99, 99, 301, 201}, without a border the content itself and no frame
  // layout, then the tab again. frame() stays {100, 100, 300, 200} and
  // window_look() tells each look.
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
  const auto step = [&app](const Message& reply) {
    return Step{.outer = app.platform()->frame(),
                .shapes = app.platform()->frame_layout().shape.size(),
                .content = app.frame(),
                .look = reply.get_int32("look", -1)};
  };

  // When
  const Step bordered = step(app.change_look(WindowLook::bordered));
  const Step none = step(app.change_look(WindowLook::no_border));
  const extension::WindowFrameLayout none_layout =
      app.platform()->frame_layout();
  const Step titled = step(app.change_look(WindowLook::titled));

  // Then
  EXPECT_EQ(bordered.outer, (gfx::Rect{99, 99, 301, 201}));
  EXPECT_EQ(bordered.shapes, 4U);
  EXPECT_EQ(bordered.content, (gfx::Rect{100, 100, 300, 200}));
  EXPECT_EQ(bordered.look, static_cast<std::int32_t>(WindowLook::bordered));
  EXPECT_EQ(none.outer, (gfx::Rect{100, 100, 300, 200}));
  EXPECT_EQ(none.shapes, 0U);
  EXPECT_EQ(none_layout.content_size, (gfx::Size{0, 0}));
  EXPECT_EQ(none.content, (gfx::Rect{100, 100, 300, 200}));
  EXPECT_EQ(none.look, static_cast<std::int32_t>(WindowLook::no_border));
  EXPECT_EQ(titled.outer, (gfx::Rect{95, 76, 305, 205}));
  EXPECT_EQ(titled.shapes, 5U);
  EXPECT_EQ(titled.content, (gfx::Rect{100, 100, 300, 200}));
  EXPECT_EQ(titled.look, static_cast<std::int32_t>(WindowLook::titled));
}

TEST(WindowFramesTest, TheSystemsFrameFollowsTheLook) {
  // What is tested: A titled window with the window system's frame made
  // without a border and bordered again; a window made without a border
  // while the look's frames are asked for, then made titled.
  // Success criteria: The platform window loses its frame and gets it
  // back (set_decorated()); its size stays the content's. The window made
  // without a border has no frame of NewGUI's (it is not transparent),
  // so titled it gets the system's frame and still no frame layout.
  // Why it matters: set_look() must work whoever draws the frame; a window
  // cannot become transparent after it was made.
  //
  // Given
  bool decorated_at_start = false;
  bool without_border = true;
  bool bordered_again = false;
  gfx::Rect outer_without{};
  {
    FramedApp app;
    decorated_at_start = app.platform()->is_decorated();

    // When
    (void)app.change_look(WindowLook::no_border);
    without_border = app.platform()->is_decorated();
    outer_without = app.platform()->frame();
    (void)app.change_look(WindowLook::bordered);
    bordered_again = app.platform()->is_decorated();
  }
  const LookFrames frames;
  FramedApp borderless({}, WindowLook::no_border);
  const bool borderless_at_start = borderless.platform()->is_decorated();
  (void)borderless.change_look(WindowLook::titled);
  const bool titled = borderless.platform()->is_decorated();
  const extension::WindowFrameLayout titled_layout =
      borderless.platform()->frame_layout();

  // Then
  EXPECT_TRUE(decorated_at_start);
  EXPECT_FALSE(without_border);
  EXPECT_EQ(outer_without, (gfx::Rect{100, 100, 300, 200}));
  EXPECT_TRUE(bordered_again);
  EXPECT_FALSE(borderless_at_start);
  EXPECT_TRUE(titled);
  EXPECT_TRUE(titled_layout.shape.empty());
}

TEST(WindowFramesTest, TypesAreLooksAndFeels) {
  // What is tested: set_type() of a titled window to Modal, Document,
  // Bordered and Untyped; the type of a window without a border.
  // Success criteria: Modal has the modal look and feel, Document the
  // document look and the normal feel, Bordered is bordered and normal;
  // Untyped changes nothing; without a border the type is Untyped.
  // Why it matters: Haiku's code makes and changes windows by type
  // (B_MODAL_WINDOW for dialogs).
  //
  // Given
  FramedApp app;
  const auto look = [](const Message& reply) {
    return static_cast<WindowLook>(reply.get_int32("look", -1));
  };
  const auto feel = [](const Message& reply) {
    return static_cast<WindowFeel>(reply.get_int32("feel", -1));
  };
  const auto type = [](const Message& reply) {
    return static_cast<WindowType>(reply.get_int32("type", -1));
  };

  // When
  const Message modal = app.change_type(WindowType::modal);
  const Message document = app.change_type(WindowType::document);
  const Message bordered = app.change_type(WindowType::bordered);
  const Message untyped = app.change_type(WindowType::untyped);
  const Message borderless = app.change_look(WindowLook::no_border);

  // Then
  EXPECT_EQ(look(modal), WindowLook::modal);
  EXPECT_EQ(feel(modal), WindowFeel::modal_app);
  EXPECT_EQ(type(modal), WindowType::modal);
  EXPECT_EQ(look(document), WindowLook::document);
  EXPECT_EQ(feel(document), WindowFeel::normal);
  EXPECT_EQ(type(document), WindowType::document);
  EXPECT_EQ(look(bordered), WindowLook::bordered);
  EXPECT_EQ(feel(bordered), WindowFeel::normal);
  EXPECT_EQ(type(bordered), WindowType::bordered);
  EXPECT_EQ(look(untyped), WindowLook::bordered);
  EXPECT_EQ(type(untyped), WindowType::bordered);
  EXPECT_EQ(type(borderless), WindowType::untyped);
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
  gfx::Rect floating{};
  gfx::Rect modal{};
  std::size_t modal_shapes = 0;
  std::size_t document_shapes = 0;
  gfx::Rect knob{};
  std::vector<extension::WindowFrameArea> document_areas;

  // When
  {
    FramedApp app({}, WindowLook::floating);
    floating = app.platform()->frame();
  }
  {
    FramedApp app({}, WindowLook::modal);
    modal = app.platform()->frame();
    modal_shapes = app.platform()->frame_layout().shape.size();
  }
  {
    FramedApp app({}, WindowLook::document);
    const extension::WindowFrameLayout layout = app.platform()->frame_layout();
    document_shapes = layout.shape.size();
    knob = layout.shape.back();
    document_areas = layout.areas;
  }

  // Then
  EXPECT_EQ(floating, (gfx::Rect{97, 84, 303, 203}));
  EXPECT_EQ(modal, (gfx::Rect{95, 95, 305, 205}));
  EXPECT_EQ(modal_shapes, 4U);
  EXPECT_EQ(document_shapes, 6U);
  // the knob lies in the content's corner (content at {5, 24} in the window)
  EXPECT_GT(knob.x0, 5 + 200 - 20);
  EXPECT_EQ(knob.x1, 5 + 200);
  EXPECT_EQ(knob.y1, 24 + 100);
  const bool knob_resizes = std::ranges::any_of(
      document_areas, [&knob](const extension::WindowFrameArea& area) {
        return area.hit == extension::WindowFrameHit::resize_bottom_right &&
               area.rect.x0 <= knob.x0 && area.rect.y0 <= knob.y0;
      });
  EXPECT_TRUE(knob_resizes);
}

TEST(WindowFramesTest, TheFrameNewGUIDrawsHasDecoratorSettings) {
  // What is tested: A titled window "Frames" of 200 × 100 at (100, 100) in
  // the frame of the look "be": decorator_frame(), get_decorator_settings(),
  // then set_decorator_settings() with a "tab location" of 30 and the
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
  gfx::Rect frame{};
  Message before;
  Message after;
  std::expected<void, Error> set = failure(ErrorCode::not_found);

  // When
  (void)app.window().find("probe").run([&](View& view) {
    Window& window = *view.window();
    frame = window.decorator_frame();
    (void)window.get_decorator_settings(&before);
    Message settings;
    (void)settings.add_float("tab location", 30);
    set = window.set_decorator_settings(settings);
    (void)window.get_decorator_settings(&after);
  });
  const gfx::Rect outer = app.platform()->frame();

  // Then
  EXPECT_EQ(frame, (gfx::Rect{95, 76, 305, 205}));
  EXPECT_EQ(frame, outer);
  EXPECT_EQ(before.get_rect("tab frame", {}), (gfx::Rect{95, 76, 208, 96}));
  EXPECT_EQ(before.get_float("border width", 0), 5);
  EXPECT_EQ(before.get_float("tab location", -1), 0);
  EXPECT_TRUE(set.has_value());
  EXPECT_EQ(after.get_rect("tab frame", {}), (gfx::Rect{125, 76, 238, 96}));
  EXPECT_EQ(after.get_float("tab location", -1), 30);
}

TEST(WindowFramesTest, ATabLocationOfNaNLeavesTheTab) {
  // What is tested: The titled window "Frames" in the frame of the look
  // "be": set_decorator_settings() with a "tab location" of 30, then with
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
  std::vector<Message> after(3);

  // When
  (void)app.window().find("probe").run([&](View& view) {
    Window& window = *view.window();
    const auto locations =
        std::to_array<float>({30.0F, std::numeric_limits<float>::quiet_NaN(),
                              std::numeric_limits<float>::infinity()});
    for (std::size_t i = 0; i < after.size(); i++) {
      Message settings;
      (void)settings.add_float("tab location", locations.at(i));
      (void)window.set_decorator_settings(settings);
      (void)window.get_decorator_settings(&after[i]);
    }
  });

  // Then
  EXPECT_EQ(after[0].get_rect("tab frame", {}), (gfx::Rect{125, 76, 238, 96}));
  EXPECT_EQ(after[1].get_rect("tab frame", {}), (gfx::Rect{125, 76, 238, 96}));
  EXPECT_EQ(after[1].get_float("tab location", -1), 30);
  EXPECT_EQ(after[2].get_rect("tab frame", {}), (gfx::Rect{192, 76, 305, 96}));
  EXPECT_EQ(after[2].get_float("tab location", -1), 97);
}

TEST(WindowFramesTest, AnOuterSizeBelowTheFrameLeavesAnEmptyContent) {
  // What is tested: A framed window (the frame adds 10 × 29 to the
  // content) whose root view lays out the view "probe"; the window system
  // reports an outer size of 2 × 2, then of 0 × 0, both smaller than the
  // frame (GNOME may report such a size for a transparent window).
  // Success criteria: After each, the content is empty, not negative:
  // bounds() and the root view's bounds are {0, 0, 0, 0}, the layout puts
  // "probe" at {0, 0, 0, 0}, the window system is told a content size of
  // 0 × 0, and the window still shows its frame: 53 × 29, as wide as the
  // tab with room for its two buttons.
  // Why it matters: The content size is the outer size less the frame;
  // unclamped, it became negative and reached the views, the layout and
  // the window system (ADR-007).
  //
  // Given
  const LookFrames frames;
  FramedApp app;
  const ViewRef probe = app.window().find("probe");
  ASSERT_TRUE(probe
                  .run([](View& view) {
                    (void)view.window()->set_layout(
                        std::make_unique<layout::GroupLayout>(
                            layout::Orientation::vertical));
                  })
                  .has_value());

  for (const gfx::Size outer : {gfx::Size{2, 2}, gfx::Size{0, 0}}) {
    // When
    HeadlessWindow* window = app.platform();
    ASSERT_NE(window, nullptr);
    window->resize_to(outer);
    Message resized(msg_window_resized);
    (void)resized.add_float("width", outer.w);
    (void)resized.add_float("height", outer.h);
    ASSERT_TRUE(window->send(resized).has_value());
    (void)app.drive().wait_for_idle();
    gfx::Rect bounds = {-1, -1, -1, -1};
    gfx::Rect root = {-1, -1, -1, -1};
    ASSERT_TRUE(probe
                    .run([&](View& view) {
                      bounds = view.window()->bounds();
                      if (const View* parent = view.parent()) {
                        root = parent->bounds();
                      }
                    })
                    .has_value());
    const std::optional<gfx::Rect> laid_out = probe.frame();
    const gfx::Size content = window->frame_layout().content_size;
    const std::expected<gfx::Bitmap, Error> shown =
        app.window().capture_frame();

    // Then
    EXPECT_EQ(bounds, (gfx::Rect{0, 0, 0, 0})) << outer.w << " x " << outer.h;
    EXPECT_EQ(root, (gfx::Rect{0, 0, 0, 0})) << outer.w << " x " << outer.h;
    EXPECT_EQ(laid_out, (gfx::Rect{0, 0, 0, 0})) << outer.w << " x " << outer.h;
    EXPECT_EQ(content.w, 0) << outer.w << " x " << outer.h;
    EXPECT_EQ(content.h, 0) << outer.w << " x " << outer.h;
    ASSERT_TRUE(shown.has_value()) << outer.w << " x " << outer.h;
    EXPECT_EQ(shown->bounds(), (gfx::Rect{0, 0, 53, 29}))
        << outer.w << " x " << outer.h;
  }
}

TEST(WindowFramesTest, ZoomOnAScreenBelowTheFrameGivesAnEmptyContent) {
  // What is tested: A framed window on a headless screen whose usable part
  // is 4 × 4, smaller than the frame (10 × 29 around the content); zoom()
  // is called twice.
  // Success criteria: The first zoom() makes the content empty (0 × 0),
  // not negative; the second finds the size it gave and puts the window
  // back to {100, 100, 300, 200}.
  // Why it matters: The zoom size is the screen less the frame; a negative
  // one went to the zoom() hook and never matched the window's size, so
  // the window could not be zoomed back.
  //
  // Given
  const LookFrames frames;
  HeadlessPlatform::Options options;
  options.usable = {0, 0, 4, 4};
  FramedApp app({}, WindowLook::titled, options);
  const ViewRef probe = app.window().find("probe");

  // When
  ASSERT_TRUE(probe.run([](View& view) { view.window()->zoom(); }).has_value());
  const gfx::Rect zoomed = app.frame();
  ASSERT_TRUE(probe.run([](View& view) { view.window()->zoom(); }).has_value());
  const gfx::Rect back = app.frame();

  // Then
  EXPECT_EQ(zoomed.width(), 0);
  EXPECT_EQ(zoomed.height(), 0);
  EXPECT_EQ(back, (gfx::Rect{100, 100, 300, 200}));
}

TEST(WindowFramesTest, TheTabOfANarrowWindowStaysAtItsLeftEdge) {
  // What is tested: A framed window resized to 4 × 4, narrower than its
  // tab; set_decorator_settings() with a "tab location" of 30.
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
  const ViewRef probe = app.window().find("probe");
  Message before;
  Message after;
  std::expected<void, Error> set = failure(ErrorCode::not_found);
  ASSERT_TRUE(probe
                  .run([&](View& view) {
                    Window& window = *view.window();
                    window.resize_to(4, 4);
                    (void)window.get_decorator_settings(&before);
                  })
                  .has_value());

  // When
  ASSERT_TRUE(probe
                  .run([&](View& view) {
                    Window& window = *view.window();
                    Message settings;
                    (void)settings.add_float("tab location", 30);
                    set = window.set_decorator_settings(settings);
                    (void)window.get_decorator_settings(&after);
                  })
                  .has_value());

  // Then
  EXPECT_TRUE(set.has_value());
  EXPECT_EQ(before.get_rect("tab frame", {}).x0, 95);
  EXPECT_EQ(after.get_rect("tab frame", {}).x0, 95);
  EXPECT_EQ(after.get_float("tab location", -1), 0);
}

TEST(WindowFramesTest, NegativeSizeLimitsKeepTheContentEmpty) {
  // What is tested: A framed window gets size limits of -50 to -10 (both
  // dimensions); then resize_to(-20, -20).
  // Success criteria: size_limits() gives 0 to 0 (Haiku's app_server
  // keeps the minimum at 0 or more and the maximum at the minimum or
  // more); the content is 0 × 0 after either call, and the window system
  // is told a content size of 0 × 0.
  // Why it matters: The limits bound every size the window takes (resize,
  // border drags, zoom); a negative one let a negative size through.
  //
  // Given
  const LookFrames frames;
  FramedApp app;
  const ViewRef probe = app.window().find("probe");
  SizeLimits limits{
      .min_width = -1, .max_width = -1, .min_height = -1, .max_height = -1};
  gfx::Rect limited = {-1, -1, -1, -1};
  gfx::Rect resized = {-1, -1, -1, -1};

  // When
  ASSERT_TRUE(probe
                  .run([&](View& view) {
                    Window& window = *view.window();
                    window.set_size_limits(-50, -10, -50, -10);
                    limits = window.size_limits();
                    limited = window.bounds();
                    window.resize_to(-20, -20);
                    resized = window.bounds();
                  })
                  .has_value());
  (void)app.drive().wait_for_idle();
  const gfx::Size content = app.platform()->frame_layout().content_size;

  // Then
  EXPECT_EQ(
      limits,
      (SizeLimits{
          .min_width = 0, .max_width = 0, .min_height = 0, .max_height = 0}));
  EXPECT_EQ(limited, (gfx::Rect{0, 0, 0, 0}));
  EXPECT_EQ(resized, (gfx::Rect{0, 0, 0, 0}));
  EXPECT_EQ(content.w, 0);
  EXPECT_EQ(content.h, 0);
}

TEST(WindowFramesTest, ALookSuppliesTheWindowsFrame) {
  // What is tested: A framed window in the look "stub-frame", whose frame
  //   (StubDecorator) is a title bar of 24 with the close, minimize and zoom
  //   buttons at its left; the same window with WindowFlag::not_minimizable.
  // Success criteria: The content keeps its place {100, 100, 300, 200} and
  //   lies 24 below the window's top; the window system is told the three
  //   buttons as areas the window gets the mouse in, in window coordinates
  //   ({4, 4, 20, 20}, {24, 4, 40, 20}, {44, 4, 60, 20}); without the
  //   minimize button when the window is not minimizable.
  // Why it matters: A look outside NewGUI (the macOS look, a plugin) draws
  //   its own frame through create_window_decorator(); under Wayland the
  //   window system moves the window by itself and passes on clicks only
  //   in the areas it was told of, so a button missing there could not be
  //   clicked.
  //
  // Given
  const LookFrames frames;
  const StubFrame look;
  const auto buttons = [](const extension::WindowFrameLayout& layout) {
    std::vector<gfx::Rect> normal;
    for (const extension::WindowFrameArea& area : layout.areas) {
      if (area.hit == extension::WindowFrameHit::normal) {
        normal.push_back(area.rect);
      }
    }
    return normal;
  };

  // When
  std::vector<gfx::Rect> all;
  gfx::Point offset{};
  gfx::Rect content{};
  {
    FramedApp app;
    content = app.frame();
    offset = app.platform()->frame_layout().content_offset;
    all = buttons(app.platform()->frame_layout());
  }
  FramedApp not_minimizable(WindowFlag::not_minimizable);
  const std::vector<gfx::Rect> two =
      buttons(not_minimizable.platform()->frame_layout());

  // Then
  EXPECT_EQ(content, (gfx::Rect{100, 100, 300, 200}));
  EXPECT_EQ(offset, (gfx::Point{0, 24}));
  EXPECT_EQ(all, (std::vector<gfx::Rect>{
                     {4, 4, 20, 20}, {44, 4, 60, 20}, {24, 4, 40, 20}}));
  EXPECT_EQ(two, (std::vector<gfx::Rect>{{4, 4, 20, 20}, {44, 4, 60, 20}}));
}

// The StubDecorator with strips of 4 left and right of the content where
// the primary button resizes the window (resize_areas()).
class EdgeDecorator : public StubDecorator {
 public:
  using StubDecorator::StubDecorator;

  [[nodiscard]] gfx::Rect bounds() const override {
    const gfx::Rect bounds = StubDecorator::bounds();
    return {bounds.x0 - 4, bounds.y0, bounds.x1 + 4, bounds.y1};
  }

  [[nodiscard]] std::vector<gfx::Rect> footprint() const override {
    std::vector<gfx::Rect> footprint = StubDecorator::footprint();
    for (const ResizeArea& area : strips()) {
      footprint.push_back(area.rect);
    }
    return footprint;
  }

  [[nodiscard]] std::vector<ResizeArea> resize_areas() const override {
    return strips();
  }

 private:
  [[nodiscard]] std::vector<ResizeArea> strips() const {
    const gfx::Size size = content_size();
    return {{.rect = {-4, 0, 0, size.h}, .region = Region::left_border},
            {.rect = {size.w, 0, size.w + 4, size.h},
             .region = Region::right_border}};
  }
};

// The look "edge-frame", whose frame is the EdgeDecorator, current for the
// duration of a test.
class EdgeFrame {
 public:
  EdgeFrame() : look_((register_look(), std::string_view("edge-frame"))) {}

 private:
  class Look : public StubLook {
   public:
    look::LookInfo info() const override {
      return {.id = "edge-frame",
              .display_name = "Stub with edges",
              .version = 1,
              .required = look::ConformanceLevel::c1,
              .extended_caps = {}};
    }

    std::unique_ptr<look::WindowDecorator> create_window_decorator(
        const text::TextSystem& text) const override {
      return std::make_unique<EdgeDecorator>(text);
    }
  };

  static bool register_look() {
    static const bool registered =
        look::LookRegistry::get_default()
            .add("edge-frame", [] { return std::make_shared<const Look>(); })
            .has_value();
    return registered;
  }

  ScopedLook look_;
};

TEST(WindowFramesTest, AFrameMayResizeAtItsEdges) {
  // What is tested: A framed window of 200 x 100 at (100, 100) whose frame
  //   has strips of 4 left and right of the content where the primary
  //   button resizes it (resize_areas()); the right strip dragged 30 to the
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
  const auto resizing = [](const extension::WindowFrameLayout& layout) {
    std::vector<std::pair<gfx::Rect, extension::WindowFrameHit>> areas;
    for (const extension::WindowFrameArea& area : layout.areas) {
      if (area.hit == extension::WindowFrameHit::resize_left ||
          area.hit == extension::WindowFrameHit::resize_right) {
        areas.emplace_back(area.rect, area.hit);
      }
    }
    return areas;
  };

  // When
  std::vector<std::pair<gfx::Rect, extension::WindowFrameHit>> areas;
  gfx::Rect wider{};
  gfx::Rect leftward{};
  {
    FramedApp app;
    areas = resizing(app.platform()->frame_layout());
    (void)Driver::drag(app.window(), {202, 50}, {232, 50});
    wider = app.frame();
    // one step: the driver gives its points relative to the window, which
    // moves left as it grows
    (void)Driver::drag(app.window(), {-2, 50}, {-22, 50}, 1);
    leftward = app.frame();
  }
  FramedApp fixed(WindowFlag::not_resizable);
  const auto none = resizing(fixed.platform()->frame_layout());

  // Then
  const std::vector<std::pair<gfx::Rect, extension::WindowFrameHit>> expected =
      {{{0, 24, 4, 124}, extension::WindowFrameHit::resize_left},
       {{204, 24, 208, 124}, extension::WindowFrameHit::resize_right}};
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
    return static_cast<StandardCursor>(app.host().cursor().system);
  };

  // When
  std::vector<StandardCursor> shown;
  {
    FramedApp app;
    app.mouse(msg_mouse_moved, {202, 50}, 0);
    shown.push_back(cursor(app));
    app.mouse(msg_mouse_moved, {100, 50}, 0);
    shown.push_back(cursor(app));
    app.mouse(msg_mouse_moved, {-2, 50}, 0);
    shown.push_back(cursor(app));
    Message left(msg_mouse_moved);
    (void)left.add_point("where", {1, 50});
    (void)left.add_bool("be:exited", true);
    (void)app.platform()->send(left);
    (void)app.drive().wait_for_idle();
    shown.push_back(cursor(app));
  }
  FramedApp fixed(WindowFlag::not_resizable);
  fixed.mouse(msg_mouse_moved, {202, 50}, 0);
  const StandardCursor not_resizable = cursor(fixed);

  // Then
  EXPECT_EQ(
      shown,
      (std::vector<StandardCursor>{
          StandardCursor::resize_east_west, StandardCursor::system_default,
          StandardCursor::resize_east_west, StandardCursor::system_default}));
  EXPECT_EQ(not_resizable, StandardCursor::system_default);
}

TEST(WindowFramesTest, AWindowWithoutBorderLeavesItsFrameBehind) {
  // What is tested: A framed window of 200 x 100 at (100, 100) whose frame
  //   resizes at strips of 4 left and right of the content (EdgeDecorator):
  //   the mouse moved onto the right strip, then the window made no_border;
  //   in a second window the right strip pressed, the window made no_border
  //   and Titled again, the mouse moved 30 to the right and released.
  // Success criteria: On the strip the cursor is the resize cursor;
  //   without the frame it is the arrow at once. The window made Titled
  //   again keeps its size: the press on the frame that went away resizes
  //   nothing.
  // Why it matters: Finding 30 of the defect analysis of 2026-12-06:
  //   set_look(no_border) dropped the frame but kept its cursor and its
  //   drag, so the resize cursor stayed for good (a borderless toggle)
  //   and a later frame went on with the old drag.
  //
  // Given
  const LookFrames frames;
  const EdgeFrame look;
  const auto cursor = [](FramedApp& app) {
    return static_cast<StandardCursor>(app.host().cursor().system);
  };

  // When
  StandardCursor on_strip = StandardCursor::system_default;
  StandardCursor without_border = StandardCursor::system_default;
  {
    FramedApp app;
    app.mouse(msg_mouse_moved, {202, 50}, 0);
    on_strip = cursor(app);
    (void)app.change_look(WindowLook::no_border);
    without_border = cursor(app);
  }
  gfx::Rect after{};
  {
    FramedApp app;
    app.mouse(msg_mouse_moved, {202, 50}, 0);
    app.mouse(msg_mouse_down, {202, 50}, 1);
    (void)app.change_look(WindowLook::no_border);
    (void)app.change_look(WindowLook::titled);
    app.mouse(msg_mouse_moved, {232, 50}, 1);
    app.mouse(msg_mouse_up, {232, 50}, 0);
    after = app.frame();
  }

  // Then
  EXPECT_EQ(on_strip, StandardCursor::resize_east_west);
  EXPECT_EQ(without_border, StandardCursor::system_default);
  EXPECT_EQ(after, (gfx::Rect{100, 100, 300, 200}));
}

TEST(WindowFramesTest, TheMinimizeButtonMinimizes) {
  // What is tested: A framed window in the look "stub-frame"; its minimize
  //   button is pressed, the mouse leaves it and is released; then it is
  //   clicked. A window with WindowFlag::not_minimizable is clicked at the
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
  bool kept_shown = false;
  bool minimized = false;
  {
    FramedApp app;
    app.mouse(msg_mouse_down, {32, -12}, 1);
    app.mouse(msg_mouse_moved, {100, 50}, 1);
    app.mouse(msg_mouse_up, {100, 50}, 0);
    kept_shown = !app.platform()->is_minimized();
    ASSERT_TRUE(app.drive().click_at(app.window(), {32, -12}).has_value());
    (void)app.drive().wait_for_idle();
    minimized = app.platform()->is_minimized();
  }
  FramedApp not_minimizable(WindowFlag::not_minimizable);
  ASSERT_TRUE(not_minimizable.drive()
                  .click_at(not_minimizable.window(), {32, -12})
                  .has_value());
  (void)not_minimizable.drive().wait_for_idle();

  // Then
  EXPECT_TRUE(kept_shown);
  EXPECT_TRUE(minimized);
  EXPECT_FALSE(not_minimizable.platform()->is_minimized());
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
  const auto drawn = []() { return StubDecorator::last_drawn_hover().load(); };

  // When
  app.mouse(msg_mouse_moved, {12, -12}, 0);
  const Region on_close = drawn();
  app.mouse(msg_mouse_moved, {32, -12}, 0);
  const Region on_minimize = drawn();
  app.mouse(msg_mouse_moved, {100, 50}, 0);
  const Region in_content = drawn();
  app.mouse(msg_mouse_moved, {12, -12}, 0);
  Message left(msg_mouse_moved);
  (void)left.add_point("where", {12, 12});
  (void)left.add_int32("buttons", 0);
  (void)left.add_bool("be:exited", true);
  ASSERT_TRUE(app.platform()->send(left).has_value());
  (void)app.drive().wait_for_idle();
  const Region outside = drawn();

  // Then
  EXPECT_EQ(on_close, Region::close_button);
  EXPECT_EQ(on_minimize, Region::minimize_button);
  EXPECT_EQ(in_content, Region::none);
  EXPECT_EQ(outside, Region::none);
}

// What \a decorator draws on a Canvas around its bounds, with the default
// palette and \a text.
gfx::DisplayListRef draw_frame(look::details::Decorator& decorator,
                               const text::TextSystem& text) {
  gfx::Canvas canvas(decorator.bounds());
  const gfx::extension::Caps caps;
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = look::Palette::light(),
                            .text = text,
                            .scale = 1};
  decorator.draw(context);
  return canvas.finish();
}

// What a test saw of a decorator in one state.
struct SeenFrame {
  look::details::Decorator::Look look;  // the look the window has
  bool resizable;                       // the window is resizable
  std::size_t op_count;                 // operations it drew
  gfx::Rect resize;                     // its resize_rect()
  Region left;                          // the region left of the content
  Region bottom;                        // the region below the content
  Region corner;                        // the region at its bottom right
};

// Checks what \a decorator showed in \a seen against Haiku's frame of the
// look: no border draws nothing; the others draw and have borders; tabs for
// titled, document and floating windows; resizing where Haiku resizes.
void expect_frame(const look::details::Decorator& decorator,
                  const SeenFrame& seen, const std::string& what) {
  using Look = look::details::Decorator::Look;
  EXPECT_EQ(decorator.get_look(), seen.look) << what;
  const bool tab = seen.look == Look::titled || seen.look == Look::document ||
                   seen.look == Look::floating;
  EXPECT_EQ(look::details::Decorator::has_tab(seen.look), tab);
  EXPECT_EQ(look::details::Decorator::has_titled_border(seen.look),
            seen.look == Look::titled || seen.look == Look::document ||
                seen.look == Look::modal);
  EXPECT_EQ(decorator.tab_rect().y1 > decorator.tab_rect().y0, tab) << what;
  if (seen.look == Look::no_border) {
    EXPECT_EQ(seen.op_count, 0U) << what;
    EXPECT_TRUE(decorator.footprint().empty()) << what;
    EXPECT_EQ(seen.left, Region::none) << what;
    EXPECT_EQ(seen.bottom, Region::none) << what;
    return;
  }
  EXPECT_GT(seen.op_count, 0U) << what;
  EXPECT_FALSE(decorator.footprint().empty()) << what;
  EXPECT_EQ(seen.left, Region::left_border) << what;
  EXPECT_EQ(seen.bottom, Region::bottom_border) << what;
  if (!seen.resizable || seen.look == Look::bordered) {
    EXPECT_EQ(seen.resize, (gfx::Rect{0, 0, 0, 0})) << what;
    EXPECT_NE(seen.corner, Region::right_bottom_corner) << what;
  } else {
    EXPECT_GT(seen.resize.x1, seen.resize.x0) << what;
    EXPECT_EQ(seen.corner, Region::right_bottom_corner) << what;
  }
}

TEST(WindowFramesTest, EveryDecoratorDrawsEveryWindowLook) {
  // What is tested: The decorators of the looks "be", "haiku" and "flat"
  // around content of 200 × 100, for every window look (titled, document,
  // modal, floating, bordered, no border, then titled again), focused and
  // not, with the close or the zoom button held, resizable and not;
  // draw(), bounds(), footprint(), resize_rect(), region_at() and the
  // accessors get_look(), has_tab() and has_titled_border().
  // Success criteria: A window without border draws nothing, has no
  // footprint and no regions; every other look draws, has a footprint and
  // a border at its left and bottom edges. Titled, document and floating
  // windows have a tab, the others none. The resize area is the document
  // window's knob over the content's corner, the corner of the border for
  // titled, floating and modal windows, and none for bordered windows or when
  // the window is not resizable. get_look() follows the window look;
  // has_titled_border() holds for titled, document and modal windows.
  // Why it matters: Haiku's window looks each have their frame
  // (specification 18.9); the window system places, shapes and resizes the
  // window by what the decorator reports.
  //
  // Given
  using Look = look::details::Decorator::Look;
  const FixedTextSystem text;
  const std::vector<std::pair<WindowLook, Look>> looks = {
      {WindowLook::document, Look::document},
      {WindowLook::modal, Look::modal},
      {WindowLook::floating, Look::floating},
      {WindowLook::bordered, Look::bordered},
      {WindowLook::no_border, Look::no_border},
      {WindowLook::titled, Look::titled}};

  for (const std::string_view id : {"be", "haiku", "flat"}) {
    std::unique_ptr<look::details::Decorator> decorator =
        look::details::make_decorator(id, text);
    ASSERT_NE(decorator, nullptr);
    decorator->set_title("Frames");
    decorator->set_content_size({200, 100});
    for (const auto& [window_look, expected] : looks) {
      decorator->set_window_look(window_look);
      for (const bool focus : {true, false}) {
        for (const Region held : {Region::close_button, Region::zoom_button}) {
          for (const WindowFlags flags :
               {WindowFlags{}, WindowFlags{WindowFlag::not_resizable}}) {
            // When
            decorator->set_focus(focus);
            decorator->set_flags(flags);
            decorator->set_pressed(held, true);
            const gfx::DisplayListRef drawn = draw_frame(*decorator, text);
            const gfx::Rect resize = decorator->resize_rect();
            const Region left = decorator->region_at({-1, 50});
            const Region corner = decorator->region_at({202, 102});
            const Region bottom = decorator->region_at({100, 100});
            decorator->set_pressed(held, false);

            // Then
            const std::string what =
                std::string(id) + " look " +
                std::to_string(static_cast<int>(window_look)) +
                (focus ? " focused" : "");
            expect_frame(*decorator,
                         {.look = expected,
                          .resizable = flags.is_empty(),
                          .op_count = drawn->op_count(),
                          .resize = resize,
                          .left = left,
                          .bottom = bottom,
                          .corner = corner},
                         what);
          }
        }
      }
    }
  }
}

TEST(WindowFramesTest, TheDecoratorKeepsItsTabsTitleAndPlace) {
  // What is tested: The decorator of the look "haiku" with a long title
  // around content of 150 × 50, then of 400 × 50: truncated_title(),
  // tab_height(), tab_location() after set_tab_location(); the content
  // then 4 wide, narrower than the tab; set_tab_location(NaN); a bordered
  // window's tab_height() and set_tab_location().
  // Success criteria: The narrow window's title is truncated (shorter than
  // the title, not empty), the wide window's is whole; the tab is 19 rows
  // high above the border; moving the tab by 50 to the right gives a tab
  // location of 50 over the room the tab has; setting the same place again
  // changes nothing; squeezed below the tab's width, the tab goes back to the
  // frame's left edge (-5); NaN does not move it; a bordered window has
  // no tab height and no tab to move.
  // Why it matters: The title bar shows as much of the title as fits
  // (Haiku's TabDecorator), and the tab location is a saved decorator
  // setting.
  //
  // Given
  const FixedTextSystem text;
  std::unique_ptr<look::details::Decorator> decorator =
      look::details::make_decorator("haiku", text);
  ASSERT_NE(decorator, nullptr);
  const std::string title = "A title longer than the window is wide";
  decorator->set_title(title);

  // When
  decorator->set_content_size({150, 50});
  const std::string narrow = decorator->truncated_title();
  decorator->set_content_size({400, 50});
  const std::string wide = decorator->truncated_title();
  const float height = decorator->tab_height();
  const float room =
      decorator->bounds().width() - decorator->tab_rect().width();
  const bool moved = decorator->set_tab_location(50);
  const bool again = decorator->set_tab_location(50);
  const float location = decorator->tab_location();
  decorator->set_content_size({4, 50});
  const gfx::Rect squeezed = decorator->tab_rect();
  const bool nan =
      decorator->set_tab_location(std::numeric_limits<float>::quiet_NaN());
  decorator->set_window_look(WindowLook::bordered);
  const float bordered_height = decorator->tab_height();
  const bool without_tab = decorator->set_tab_location(10);

  // Then
  EXPECT_LT(narrow.size(), title.size());
  EXPECT_FALSE(narrow.empty());
  EXPECT_EQ(wide, title);
  EXPECT_EQ(height, 19);
  EXPECT_TRUE(moved);
  EXPECT_FALSE(again);
  EXPECT_FLOAT_EQ(location, 50 / room);
  EXPECT_EQ(squeezed.x0, -5);
  EXPECT_FALSE(nan);
  EXPECT_EQ(bordered_height, 0);
  EXPECT_FALSE(without_tab);
}

TEST(WindowFramesTest, ButtonsWithoutRoomAreLeftOut) {
  // What is tested: The decorators of the looks "haiku" and "flat" (the
  // BeOS one sizes its buttons by the tab alone) with a text system whose
  // font is large (size 60) but whose lines are
  // one pixel high, so the buttons' offset exceeds the tab; drawn focused
  // with each button held.
  // Success criteria: The frames draw (border and tab) without failing;
  // the close and zoom buttons have no area to click beyond a single
  // pixel (Haiku's IntegerWidth() of 0, which draws no button).
  // Why it matters: The button size follows the font size and the tab
  // height the font's height; a font with unusual metrics must not make
  // the decorator draw buttons of negative size.
  //
  // Given
  class LargeFont : public FixedTextSystem {
   public:
    [[nodiscard]] float font_size(text::FontRole /*unused*/) const override {
      return 60;
    }
    [[nodiscard]] text::FontHeight height(
        text::FontRole /*unused*/) const override {
      return {.ascent = 1, .descent = 0, .leading = 0};
    }
  };
  const LargeFont large;
  class NoHeight : public FixedTextSystem {
   public:
    [[nodiscard]] text::FontHeight height(
        text::FontRole /*unused*/) const override {
      return {.ascent = 0, .descent = 0, .leading = 0};
    }
  };
  const NoHeight low;

  for (const std::string_view id : {"haiku", "flat", "be"}) {
    const text::TextSystem& text =
        id == "be" ? static_cast<const text::TextSystem&>(low) : large;
    std::unique_ptr<look::details::Decorator> decorator =
        look::details::make_decorator(id, text);
    ASSERT_NE(decorator, nullptr);
    decorator->set_title("Frames");
    decorator->set_content_size({400, 100});
    decorator->set_focus(true);
    for (const Region held : {Region::close_button, Region::zoom_button}) {
      // When
      decorator->set_pressed(held, true);
      const gfx::DisplayListRef drawn = draw_frame(*decorator, text);
      const gfx::Rect close = decorator->close_rect();
      const gfx::Rect zoom = decorator->zoom_rect();

      // Then
      EXPECT_GT(drawn->op_count(), 0U) << id;
      EXPECT_LE(close.width() * close.height(), 1) << id;
      EXPECT_LE(zoom.width() * zoom.height(), 1) << id;
    }
  }
}

TEST(WindowFramesTest, ATitleThatNeverFitsKeepsItsShapedWidth) {
  // What is tested: The decorator of the look "haiku" with a text system
  // whose truncation always drops the whole title, around content of
  // 400 × 50, titled "Frames".
  // Success criteria: The tab still has room for the title as shaped (6
  // characters of 7 pixels) besides its two buttons: it is wider than the
  // tab of an untitled window by at least 42; the title shown is empty.
  // Why it matters: The tab measures the title by asking for the smallest
  // width that keeps it whole; a text system that never keeps it whole
  // must not make the tab grow without end or collapse.
  //
  // Given
  class NeverFits : public FixedTextSystem {
   public:
    [[nodiscard]] std::string truncate(
        std::string_view /*unused*/, float /*unused*/,
        text::TruncationMode /*unused*/,
        text::FontRole /*unused*/) const override {
      return {};
    }
  };
  const NeverFits text;
  std::unique_ptr<look::details::Decorator> untitled =
      look::details::make_decorator("haiku", text);
  std::unique_ptr<look::details::Decorator> titled =
      look::details::make_decorator("haiku", text);
  ASSERT_NE(untitled, nullptr);
  ASSERT_NE(titled, nullptr);

  // When
  untitled->set_content_size({400, 50});
  titled->set_content_size({400, 50});
  titled->set_title("Frames");

  // Then
  EXPECT_GE(titled->tab_rect().width() - untitled->tab_rect().width(), 42);
  EXPECT_TRUE(titled->truncated_title().empty());
}

}  // namespace
