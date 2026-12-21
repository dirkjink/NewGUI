/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// Unit tests of the geometry of window frames: floating, modal and
// document frames, zoom and the system's panels, and the edge cases of
// a tab location of NaN, outer sizes and zoom below the frame, narrow
// windows and negative size limits; a frame that resizes at its edges,
// shows the resize cursor there, and is left behind without a border.

#include "look/stub_decorator.hpp"
#include "look/stub_look.hpp"
#include "support/fixed_text_system.hpp"
#include "support/framed_app.hpp"
#include "support/pixel_backend.hpp"
#include "support/scoped_environment.hpp"
#include "support/scoped_look.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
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
#include <libngui/standard_cursor.hpp>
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
using namespace ngui::test::window_frames;

TEST(WindowFrameGeometryTest, ZoomLeavesTheSystemsPanelsFree) {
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

TEST(WindowFrameGeometryTest, FloatingModalAndDocumentFramesHaveTheirGeometry) {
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

TEST(WindowFrameGeometryTest, ATabLocationOfNaNLeavesTheTab) {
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

TEST(WindowFrameGeometryTest, AnOuterSizeBelowTheFrameLeavesAnEmptyContent) {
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

TEST(WindowFrameGeometryTest, ZoomOnAScreenBelowTheFrameGivesAnEmptyContent) {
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

TEST(WindowFrameGeometryTest, TheTabOfANarrowWindowStaysAtItsLeftEdge) {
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

TEST(WindowFrameGeometryTest, NegativeSizeLimitsKeepTheContentEmpty) {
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

TEST(WindowFrameGeometryTest, AFrameMayResizeAtItsEdges) {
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

TEST(WindowFrameGeometryTest, TheFrameShowsTheResizeCursorWhereItResizes) {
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
  const auto cursor = [](FramedApp& app) { return app.host().cursor().system; };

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

TEST(WindowFrameGeometryTest, AWindowWithoutBorderLeavesItsFrameBehind) {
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
  const auto cursor = [](FramedApp& app) { return app.host().cursor().system; };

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

}  // namespace
