// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The mouse on the frame NewGUI draws (WindowFrames::look, specification
// 24 point 9), with a frame that resizes at every border and corner: which
// border a press moves, with which button, which cursor it shows and what
// the window system is told. The frame is the StubDecorator's (a title
// bar of 24 with buttons at x = 4, 24 and 44) with strips of 4 around it.
// The frame trace (NGUI_TRACE_FRAME=1) is on for the whole program, as it
// is read once.

#include "look/stub_decorator.hpp"
#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"
#include "support/scoped_environment.hpp"
#include "support/scoped_look.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/window_decorator.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/standard_cursor.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::platform;
using namespace ngui::test;
using namespace std::chrono_literals;
using Region = look::WindowDecorator::Region;

// before the first frame_trace_on(), which reads it once
const ScopedEnvironment frame_trace("NGUI_TRACE_FRAME", "1");

// The StubDecorator with strips of 4 around the content and the title bar
// where the primary button resizes, one more strip that names no border,
// its buttons always there, the zoom button reaching over the strip at the
// top, and the last 8 × 8 of the content its right bottom corner.
class RingDecorator : public StubDecorator {
 public:
  using StubDecorator::StubDecorator;

  [[nodiscard]] gfx::Rect bounds() const override {
    const gfx::Size size = content_size();
    return {-8, -title_bar_height - 4, size.w + 4, size.h + 4};
  }

  [[nodiscard]] std::vector<gfx::Rect> footprint() const override {
    std::vector<gfx::Rect> footprint = StubDecorator::footprint();
    for (const ResizeArea& area : areas()) {
      footprint.push_back(area.rect);
    }
    return footprint;
  }

  [[nodiscard]] Region region_at(gfx::Point where) const override {
    const gfx::Size size = content_size();
    if (gfx::Rect{size.w - 8, size.h - 8, size.w, size.h}.contains(where)) {
      return Region::right_bottom_corner;
    }
    for (const Region button :
         {Region::close_button, Region::minimize_button, Region::zoom_button}) {
      if (button_rect(button).contains(where)) {
        return button;
      }
    }
    return StubDecorator::region_at(where);
  }

  [[nodiscard]] gfx::Rect button_rect(Region button) const override {
    switch (button) {
      case Region::close_button:
        return {4, -20, 20, -4};
      case Region::minimize_button:
        return {24, -20, 40, -4};
      case Region::zoom_button:
        return {44, -28, 60, -4};
      default:
        return {0, 0, 0, 0};
    }
  }

  [[nodiscard]] std::vector<ResizeArea> resize_areas() const override {
    return areas();
  }

 private:
  [[nodiscard]] std::vector<ResizeArea> areas() const {
    const gfx::Size size = content_size();
    const float top = -title_bar_height;
    return {
        {.rect = {-4, top, 0, size.h}, .region = Region::left_border},
        {.rect = {size.w, top, size.w + 4, size.h},
         .region = Region::right_border},
        {.rect = {0, top - 4, size.w, top}, .region = Region::top_border},
        {.rect = {0, size.h, size.w, size.h + 4},
         .region = Region::bottom_border},
        {.rect = {-4, top - 4, 0, top}, .region = Region::left_top_corner},
        {.rect = {size.w, top - 4, size.w + 4, top},
         .region = Region::right_top_corner},
        {.rect = {-4, size.h, 0, size.h + 4},
         .region = Region::left_bottom_corner},
        {.rect = {size.w, size.h, size.w + 4, size.h + 4},
         .region = Region::right_bottom_corner},
        // a strip that names no border or corner
        {.rect = {-8, 0, -4, 4}, .region = Region::title_bar},
    };
  }
};

// The look "ring-frame", whose frame is the RingDecorator, and NewGUI's
// frames, for the duration of a test.
class RingFrame {
 public:
  RingFrame() : look_((register_look(), std::string_view("ring-frame"))) {
    Application::set_window_frames(WindowFrames::look);
  }

  ~RingFrame() { Application::set_window_frames(WindowFrames::system); }

  RingFrame(const RingFrame&) = delete;
  RingFrame& operator=(const RingFrame&) = delete;
  RingFrame(RingFrame&&) = delete;
  RingFrame& operator=(RingFrame&&) = delete;

 private:
  class Look : public StubLook {
   public:
    [[nodiscard]] look::LookInfo info() const override {
      return {.id = "ring-frame",
              .display_name = "Stub with a ring",
              .version = 1,
              .required = look::ConformanceLevel::c1,
              .extended_caps = {}};
    }

    [[nodiscard]] std::unique_ptr<look::WindowDecorator>
    create_window_decorator(const text::TextSystem& text) const override {
      return std::make_unique<RingDecorator>(text);
    }
  };

  static bool register_look() {
    static const bool registered =
        look::LookRegistry::get_default()
            .add("ring-frame", [] { return std::make_shared<const Look>(); })
            .has_value();
    return registered;
  }

  ScopedLook look_;
};

// A window "Ring" of 200 × 100 at (100, 100) with \a flags and an empty
// view "probe".
class RingWindow : public Window {
 public:
  explicit RingWindow(WindowFlags flags)
      : Window({100, 100, 300, 200}, "Ring", WindowLook::titled, flags) {
    (void)use_backend(std::make_unique<PixelBackend>());
    add_child(std::make_unique<View>(gfx::Rect{0, 0, 0, 0}, "probe",
                                     follow_left_top, ViewFlags()));
  }
};

// The application on the headless platform with a RingWindow.
class RingApp {
 public:
  explicit RingApp(WindowFlags flags = {})
      : app_("application/x-vnd.ngui-window-frame-tracking-test") {
    text::TextSystem::set_default(&text_);
    (void)app_.use_platform(std::make_unique<HeadlessPlatform>());
    driver_ = std::make_unique<Driver>(app_);
    auto window = std::make_unique<RingWindow>(flags);
    window->show();
    window_ = *Looper::run(std::move(window));
    (void)driver_->wait_for_idle();
  }

  ~RingApp() {
    (void)window_.send_message(msg_quit_requested);
    EXPECT_TRUE(window_.wait_for_looper_quit(5s).has_value());
    driver_.reset();
    text::TextSystem::set_default(nullptr);
  }
  RingApp(const RingApp&) = delete;
  RingApp& operator=(const RingApp&) = delete;
  RingApp(RingApp&&) = delete;
  RingApp& operator=(RingApp&&) = delete;

  Driver& drive() { return *driver_; }

  WindowRef window() { return driver_->window("Ring"); }

  HeadlessWindow* platform() { return window().platform_window(); }

  [[nodiscard]] const Messenger& messenger() const { return window_; }

  gfx::Rect frame() {
    (void)driver_->wait_for_idle();
    return window().frame();
  }

  StandardCursor cursor() {
    (void)driver_->wait_for_idle();
    return driver_->platform().cursor().system;
  }

  // A mouse event at \a where in the content's coordinates of the window
  // where it was when the press began (\a origin, its frame then), as the
  // window system sends it.
  void mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons,
             gfx::Point origin) {
    const HeadlessWindow* target = platform();
    const gfx::Rect now = window().frame();
    const gfx::Point offset = target->frame_layout().content_offset;
    Message message(what);
    (void)message.add_point("where", {where.x + offset.x + origin.x - now.x0,
                                      where.y + offset.y + origin.y - now.y0});
    (void)message.add_int32("buttons", buttons);
    (void)message.add_int32("modifiers", 0);
    if (what == msg_mouse_down) {
      (void)message.add_int32("clicks", 1);
    }
    (void)target->send(message);
    (void)driver_->wait_for_idle();
  }

  // A press at \a from with \a buttons, a move by \a by and a release; the
  // window's frame afterwards.
  gfx::Rect drag(gfx::Point from, gfx::Point by, std::int32_t buttons = 1) {
    const gfx::Rect before = frame();
    const gfx::Point origin{before.x0, before.y0};
    mouse(msg_mouse_down, from, buttons, origin);
    mouse(msg_mouse_moved, {from.x + by.x, from.y + by.y}, buttons, origin);
    mouse(msg_mouse_up, {from.x + by.x, from.y + by.y}, 0, origin);
    return frame();
  }

  // The cursor with the mouse moved to \a where (content coordinates).
  StandardCursor cursor_at(gfx::Point where) {
    const gfx::Rect now = frame();
    mouse(msg_mouse_moved, where, 0, {now.x0, now.y0});
    return cursor();
  }

 private:
  FixedTextSystem text_;
  Application app_;
  std::unique_ptr<Driver> driver_;
  Messenger window_;
};

// \a frame moved at its edges by \a left, \a top, \a right, \a bottom.
gfx::Rect grown(gfx::Rect frame, float left, float top, float right,
                float bottom) {
  return {frame.x0 + left, frame.y0 + top, frame.x1 + right, frame.y1 + bottom};
}

TEST(WindowFrameTrackingTest, EveryBorderAndCornerResizesWithItsCursor) {
  // What is tested: A window whose frame resizes at strips around its
  //   content and title bar (RingDecorator): the frame layout the window
  //   system gets; the mouse moved onto each strip; each strip dragged by
  //   10 outwards; the strip that names no border.
  // Success criteria: The window system gets one resize area for each of
  //   the eight borders and corners and none for the strip without one.
  //   Each strip shows its resize cursor (east-west at the sides,
  //   north-south at top and bottom, the diagonals at the corners), the
  //   strip without a border the arrow. Each drag moves only the edges of
  //   its border or corner, by 10.
  // Why it matters: macOS's windows resize at every edge and corner with
  //   the primary button; SDL does not do it there, so NewGUI does, and a
  //   wrong border would move the window instead of growing it (18.9).
  //
  // Given
  const TestEnvironment environment;
  const RingFrame look;
  RingApp app;
  using Hit = extension::WindowFrameHit;
  std::vector<Hit> hits;
  for (const extension::WindowFrameArea& area :
       app.platform()->frame_layout().areas) {
    if (area.hit != Hit::move && area.hit != Hit::normal) {
      hits.push_back(area.hit);
    }
  }

  // When
  const std::vector<StandardCursor> cursors = {
      app.cursor_at({-2, 50}),   app.cursor_at({202, 50}),
      app.cursor_at({100, -26}), app.cursor_at({100, 102}),
      app.cursor_at({-2, -26}),  app.cursor_at({202, 102}),
      app.cursor_at({202, -26}), app.cursor_at({-2, 102}),
      app.cursor_at({-6, 2})};
  gfx::Rect frame = app.frame();
  std::vector<gfx::Rect> expected;
  std::vector<gfx::Rect> dragged;
  // a press on the strip at side \a ax, \a ay (-1 left or top, 1 right
  // or bottom, 0 the middle) of the window as it is then
  const auto drag = [&](int ax, int ay, gfx::Point by, float left, float top,
                        float right, float bottom) {
    // the coordinate on the strip at -1, 0 or 1 of a side \a size long
    const auto at = [](int side, float low, float middle, float size) {
      if (side < 0) {
        return low;
      }
      return side > 0 ? size + 2 : middle;
    };
    const float x = at(ax, -2, 100, frame.width());
    const float y = at(ay, -26, 50, frame.height());
    expected.push_back(grown(frame, left, top, right, bottom));
    frame = app.drag({x, y}, by);
    dragged.push_back(frame);
  };
  drag(-1, 0, {-10, 0}, -10, 0, 0, 0);
  drag(1, 0, {10, 0}, 0, 0, 10, 0);
  drag(0, -1, {0, -10}, 0, -10, 0, 0);
  drag(0, 1, {0, 10}, 0, 0, 0, 10);
  drag(-1, -1, {-10, -10}, -10, -10, 0, 0);
  drag(1, -1, {10, -10}, 0, -10, 10, 0);
  drag(-1, 1, {-10, 10}, -10, 0, 0, 10);
  drag(1, 1, {10, 10}, 0, 0, 10, 10);

  // Then
  EXPECT_EQ(hits,
            (std::vector<Hit>{
                Hit::resize_left, Hit::resize_right, Hit::resize_top,
                Hit::resize_bottom, Hit::resize_top_left, Hit::resize_top_right,
                Hit::resize_bottom_left, Hit::resize_bottom_right}));
  EXPECT_EQ(cursors, (std::vector<StandardCursor>{
                         StandardCursor::resize_east_west,
                         StandardCursor::resize_east_west,
                         StandardCursor::resize_north_south,
                         StandardCursor::resize_north_south,
                         StandardCursor::resize_north_west_south_east,
                         StandardCursor::resize_north_west_south_east,
                         StandardCursor::resize_north_east_south_west,
                         StandardCursor::resize_north_east_south_west,
                         StandardCursor::system_default}));
  EXPECT_EQ(dragged, expected);
}

TEST(WindowFrameTrackingTest, AButtonOverAnEdgeThatResizesStaysAButton) {
  // What is tested: A window whose zoom button reaches over the strip that
  //   resizes at the top (RingDecorator): the mouse moved onto the button
  //   there and onto the strip beside it; the button pressed there, the
  //   mouse moved off it by 10 upwards and released; the same with the
  //   secondary button; the button clicked there; the primary drag again on
  //   a window that can be resized but not zoomed.
  // Success criteria: The button shows the arrow, the strip beside it the
  //   resize cursor. The primary drag leaves the frame as it was, the
  //   secondary one grows it by 10 at the top, the click zooms the window.
  //   The window that cannot be zoomed moves by 10, keeping its size.
  // Why it matters: In looks whose buttons fill the corners of the frame
  //   (Workbench) a click on the outer pixels of the close button resized
  //   the window instead of closing it; under Wayland, where the window
  //   system resizes, the buttons came first already (LookFrame::layout()).
  //
  // Given
  const TestEnvironment environment;
  const RingFrame look;
  constexpr gfx::Point on_button{52, -26};
  constexpr gfx::Point beside{100, -26};

  // When
  std::vector<StandardCursor> cursors;
  gfx::Rect start{};
  gfx::Rect primary{};
  gfx::Rect secondary{};
  gfx::Rect clicked{};
  {
    RingApp app;
    cursors = {app.cursor_at(on_button), app.cursor_at(beside)};
    start = app.frame();
    primary = app.drag(on_button, {0, -10});
    secondary = app.drag(on_button, {0, -10}, 2);
    clicked = app.drag(on_button, {0, 0});
  }
  RingApp fixed(WindowFlag::not_zoomable);
  const gfx::Rect fixed_start = fixed.frame();
  const gfx::Rect fixed_dragged = fixed.drag(on_button, {0, -10});

  // Then
  EXPECT_EQ(cursors,
            (std::vector<StandardCursor>{StandardCursor::system_default,
                                         StandardCursor::resize_north_south}));
  EXPECT_EQ(primary, start);
  EXPECT_EQ(secondary, grown(primary, 0, -10, 0, 0));
  EXPECT_GT(clicked.width(), secondary.width());
  EXPECT_GT(clicked.height(), secondary.height());
  EXPECT_EQ(fixed_dragged, grown(fixed_start, 0, -10, 0, -10));
}

TEST(WindowFrameTrackingTest, TheSecondaryButtonResizesAtTheTop) {
  // What is tested: A resizable window: the title bar, the close, minimize
  //   and zoom buttons each dragged by 10 upwards with the secondary
  //   button; the title bar pressed with the third button and moved; a
  //   window that is not resizable, its title bar dragged with the
  //   secondary button.
  // Success criteria: Each secondary drag grows the window by 10 at the
  //   top, leaving the other edges; the third button and the window that
  //   is not resizable leave the frame as it was.
  // Why it matters: Haiku's ResizeBorderState: the secondary button
  //   resizes at the border nearest to the press, which is the top for the
  //   whole tab, its buttons included; other buttons do nothing on the
  //   frame.
  //
  // Given
  const TestEnvironment environment;
  const RingFrame look;
  std::vector<gfx::Rect> expected;
  std::vector<gfx::Rect> dragged;
  gfx::Rect third_before{};
  gfx::Rect third_after{};

  // When
  {
    RingApp app;
    for (const gfx::Point from : {gfx::Point{100, -12}, gfx::Point{12, -12},
                                  gfx::Point{32, -12}, gfx::Point{52, -12}}) {
      expected.push_back(grown(app.frame(), 0, -10, 0, 0));
      dragged.push_back(app.drag(from, {0, -10}, 2));
    }
    third_before = app.frame();
    third_after = app.drag({100, -12}, {30, 30}, 4);
  }
  RingApp fixed(WindowFlag::not_resizable);
  const gfx::Rect fixed_before = fixed.frame();
  const gfx::Rect fixed_after = fixed.drag({100, -12}, {0, -10}, 2);

  // Then
  EXPECT_EQ(dragged, expected);
  EXPECT_EQ(third_after, third_before);
  EXPECT_EQ(fixed_after, fixed_before);
}

TEST(WindowFrameTrackingTest, ButtonsAWindowLacksMoveItInstead) {
  // What is tested: A window that is neither closable, zoomable,
  //   minimizable nor resizable: its close, minimize and zoom buttons and
  //   its right bottom corner each dragged by 10, 10 with the primary
  //   button.
  // Success criteria: Each drag moves the window by 10, 10 without
  //   resizing it; the window is still there afterwards.
  // Why it matters: Haiku's DefaultWindowBehaviour moves the window from
  //   any part of the frame without its action, so a disabled button is
  //   no dead spot on the tab.
  //
  // Given
  const TestEnvironment environment;
  const RingFrame look;
  RingApp app(WindowFlags(WindowFlag::not_closable) | WindowFlag::not_zoomable |
              WindowFlag::not_minimizable | WindowFlag::not_resizable);

  // When
  std::vector<gfx::Rect> expected;
  std::vector<gfx::Rect> dragged;
  for (const gfx::Point from : {gfx::Point{12, -12}, gfx::Point{32, -12},
                                gfx::Point{52, -12}, gfx::Point{196, 96}}) {
    expected.push_back(grown(app.frame(), 10, 10, 10, 10));
    dragged.push_back(app.drag(from, {10, 10}));
  }

  // Then
  EXPECT_EQ(dragged, expected);
  EXPECT_TRUE(app.messenger().is_valid());
}

TEST(WindowFrameTrackingTest, TrackingKeepsGoingUntilEveryButtonIsUp) {
  // What is tested: The title bar of an inactive window pressed with the
  //   primary button; the mouse moved by 10, 10; a second press and a
  //   release with a button still down; a move without a position; another
  //   move by 10, 10; the release of all buttons; one more move.
  // Success criteria: The press makes the window active; the window moves
  //   with the mouse while any button is down (20, 20 in all), ignoring the
  //   second press, the partial release and the event without a position;
  //   after the release the mouse no longer moves it.
  // Why it matters: Haiku's DefaultWindowBehaviour tracks until all buttons
  //   are up; a window that stopped at the first release of several
  //   buttons, or jumped on an event without a position, would be left
  //   where the user did not put it.
  //
  // Given
  const TestEnvironment environment;
  const RingFrame look;
  RingApp app;
  const auto active = [&app] {
    bool is_active = false;
    (void)app.window().find("probe").run(
        [&is_active](View& view) { is_active = view.window()->is_active(); });
    return is_active;
  };
  Message deactivate(msg_window_activated);
  (void)deactivate.add_bool("active", false);
  (void)app.platform()->send(deactivate);
  (void)app.drive().wait_for_idle();
  const bool before = active();
  const gfx::Rect start = app.frame();
  const gfx::Point origin{start.x0, start.y0};

  // When
  app.mouse(msg_mouse_down, {100, -12}, 1, origin);
  const bool pressed = active();
  app.mouse(msg_mouse_moved, {110, -2}, 1, origin);
  app.mouse(msg_mouse_down, {110, -2}, 3, origin);
  app.mouse(msg_mouse_up, {110, -2}, 2, origin);
  (void)app.platform()->send(Message(msg_mouse_moved));
  app.mouse(msg_mouse_moved, {120, 8}, 2, origin);
  app.mouse(msg_mouse_up, {120, 8}, 0, origin);
  const gfx::Rect released = app.frame();
  app.mouse(msg_mouse_moved, {140, 28}, 0, origin);
  const gfx::Rect afterwards = app.frame();

  // Then
  EXPECT_FALSE(before);
  EXPECT_TRUE(pressed);
  EXPECT_EQ(released, grown(start, 20, 20, 20, 20));
  EXPECT_EQ(afterwards, released);
}

TEST(WindowFrameTrackingTest, TheFrameTraceTellsWhatAPressDoes) {
  // What is tested: With NGUI_TRACE_FRAME=1: the left strip of a window
  //   pressed, moved by -10 and released; the title bar pressed with the
  //   primary button and released; a press beside the title bar.
  // Success criteria: Standard error gets one line for each, starting
  //   with "ngui frame: ": the press on the strip as a resize at a border
  //   with its resize area, the release with the new size and place, the
  //   press on the title bar as a move, the one beside it as no part of
  //   the frame.
  // Why it matters: Problems with frames show on the user's desktop only
  //   (GNOME, XWayland); the trace is how they are found there, so it has
  //   to say what the frame did with each press.
  //
  // Given
  const TestEnvironment environment;
  const RingFrame look;
  RingApp app;

  // When
  testing::internal::CaptureStderr();
  (void)app.drag({-2, 50}, {-10, 0});
  const gfx::Rect moved = app.frame();
  app.mouse(msg_mouse_down, {100, -12}, 1, {moved.x0, moved.y0});
  app.mouse(msg_mouse_up, {100, -12}, 0, {moved.x0, moved.y0});
  app.mouse(msg_mouse_down, {150, -30}, 1, {moved.x0, moved.y0});
  app.mouse(msg_mouse_up, {150, -30}, 0, {moved.x0, moved.y0});
  const std::string trace = testing::internal::GetCapturedStderr();

  // Then
  EXPECT_NE(trace.find("ngui frame: press (-2, 50) buttons 1: none, resize at "
                       "a border (resize area: left border)\n"),
            std::string::npos)
      << trace;
  EXPECT_NE(trace.find("ngui frame: release: content 210 x 100 at (90, 100)\n"),
            std::string::npos)
      << trace;
  EXPECT_NE(trace.find("ngui frame: press (100, -12) buttons 1: title bar, "
                       "move\n"),
            std::string::npos)
      << trace;
  EXPECT_NE(trace.find("ngui frame: press (150, -30) buttons 1: no part of "
                       "the frame\n"),
            std::string::npos)
      << trace;
}

TEST(WindowFrameTrackingTest, AssistiveTechnologyGetsBoundsInsideTheFrame) {
  // What is tested: A window with NewGUI's frame whose platform window
  //   says that assistive technology listens: the tree the window hands to
  //   the platform, compared with the window's own tree.
  // Success criteria: The platform gets the same nodes, each moved by the
  //   content's offset in the platform's window (8, 28), as the frame lies
  //   around the content there.
  // Why it matters: A screen reader highlights the node at its bounds on
  //   the screen; without the frame's offset the outline would sit up and
  //   left of the view it reads.
  //
  // Given
  const TestEnvironment environment;
  const RingFrame look;
  RingApp app;
  const gfx::Point offset = app.platform()->frame_layout().content_offset;

  // When
  app.platform()->set_accessibility_active(true);
  (void)app.drive().wait_for_idle();
  (void)app.window().find("probe").run([](View& view) { view.invalidate(); });
  (void)app.drive().wait_for_idle();
  const accessibility::AccessibleTree shown =
      app.platform()->last_accessible_tree().value_or(
          accessibility::AccessibleTree{});
  const accessibility::AccessibleTree own = app.window().accessible_tree();

  // Then
  EXPECT_EQ(offset, (gfx::Point{8, 28}));
  ASSERT_EQ(shown.nodes.size(), own.nodes.size());
  ASSERT_FALSE(own.nodes.empty());
  for (std::size_t i = 0; i < own.nodes.size(); i++) {
    const gfx::Rect bounds = own.nodes[i].bounds;
    EXPECT_EQ(shown.nodes[i].bounds,
              (gfx::Rect{bounds.x0 + offset.x, bounds.y0 + offset.y,
                         bounds.x1 + offset.x, bounds.y1 + offset.y}));
  }
}

TEST(WindowFrameTrackingTest,
     ANewTitleRedrawsTheFrameAndTheSameLookChangesNothing) {
  // What is tested: A window with NewGUI's frame: set_title() to "Ring
  //   again" and back to "Ring"; then set_look() to the look it has.
  // Success criteria: The platform's window has the last title; the
  //   title change draws a new frame (the title bar shows the title); the
  //   same look keeps the frame layout as it was.
  // Why it matters: NewGUI's frame draws the title itself, so a new title
  //   must reach the decorator and the screen; ported code sets the look
  //   it already has, which must not rebuild the frame.
  //
  // Given
  const TestEnvironment environment;
  const RingFrame look;
  RingApp app;
  const std::size_t frames = app.platform()->count_frames();
  const platform::extension::WindowFrameLayout layout =
      app.platform()->frame_layout();

  // When
  (void)app.window().find("probe").run([](View& view) {
    view.window()->set_title("Ring again");
    view.window()->set_title("Ring");
    view.window()->set_look(WindowLook::titled);
  });
  (void)app.drive().wait_for_idle();

  // Then
  EXPECT_EQ(app.platform()->title(), "Ring");
  EXPECT_GT(app.platform()->count_frames(), frames);
  EXPECT_EQ(app.platform()->frame_layout().content_offset,
            layout.content_offset);
}

}  // namespace
