/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The frame of the look "be" drawn by Skia (WindowFrames::look): Haiku's
// BeDecorator around a window's content, the yellow tab of BeOS R5 with its
// close and zoom buttons, on a transparent window.

#include "support/look_variants.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/test/gtest.hpp>
#include <libngui/test/image.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <utility>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// What \a window shows, its frame with it (a snapshot renders the views
// only).
Image shown_image(const WindowRef& window) {
  const auto shown = window.capture_frame();
  return shown.has_value() ? Image::from_bitmap(*shown) : Image();
}

// A window "Frames" of 240 × 120 with a button, drawn by Skia.
class FramedWindow : public Window {
 public:
  explicit FramedWindow(WindowLook look = WindowLook::titled,
                        WindowFlags flags = {})
      : Window({100, 100, 340, 220}, "Frames", look, flags) {
    (void)use_backend(std::make_unique<gfx::SkiaBackend>());
    add_child(std::make_unique<widgets::Button>(
        gfx::Rect{10, 10, 90, 35}, "ok", "OK", std::make_unique<Message>(1)));
  }
};

// The window "Frames" (\a look, \a flags) open, active, on a headless
// screen of scale \a scale, while the object lives.
class FramedSession {
 public:
  FramedSession(const LookVariant& variant, float scale,
                WindowLook look = WindowLook::titled, WindowFlags flags = {})
      : app_("application/x-vnd.ngui-window-frame-skia-test"),
        driver_(std::make_unique<Driver>(app_)) {
    (void)look::LookRegistry::get_default().set_current(variant.look);
    Application::set_color_scheme(variant.dark() ? ColorScheme::dark
                                                 : ColorScheme::light);
    driver_->platform().set_screen({1920, 1080}, scale);
    auto owned = std::make_unique<FramedWindow>(look, flags);
    owned->show();
    framed_ = *Looper::run(std::move(owned));
    (void)driver_->wait_for_idle();
    driver_->window("Frames").platform_window()->activate();
    (void)driver_->wait_for_idle();
  }

  ~FramedSession() {
    for (const Messenger& looper : {other_, framed_}) {
      (void)looper.send_message(msg_quit_requested);
      EXPECT_TRUE(looper.wait_for_looper_quit(5s).has_value());
    }
    driver_.reset();
    Application::set_color_scheme(ColorScheme::light);
    (void)look::LookRegistry::get_default().set_current("be");
  }
  FramedSession(const FramedSession&) = delete;
  FramedSession& operator=(const FramedSession&) = delete;
  FramedSession(FramedSession&&) = delete;
  FramedSession& operator=(FramedSession&&) = delete;

  WindowRef window() const { return driver_->window("Frames"); }

  // Presses the close button and keeps the mouse on it.
  void press_close() {
    const gfx::Point offset =
        window().platform_window()->frame_layout().content_offset;
    press({offset.x + 5, offset.y - 12});
  }

  // Presses the zoom button of the BeOS frame, at the right end of the tab
  // (the highest area of the frame), and keeps the mouse on it.
  void press_zoom() {
    const platform::extension::WindowFrameLayout layout =
        window().platform_window()->frame_layout();
    gfx::Rect tab = layout.shape.front();
    for (const gfx::Rect& area : layout.shape) {
      if (area.y0 < tab.y0) {
        tab = area;
      }
    }
    press({tab.x1 - 12, tab.y0 + 12});
  }

  // Lets the close button go outside it, so that the window stays.
  void release_outside() {
    platform::HeadlessWindow* platform_window = window().platform_window();
    const gfx::Point offset = platform_window->frame_layout().content_offset;
    Message moved(msg_mouse_moved);
    (void)moved.add_point("where", {offset.x + 100, offset.y + 60});
    (void)moved.add_int32("buttons", 1);
    (void)platform_window->send(moved);
    Message released(msg_mouse_up);
    (void)released.add_point("where", {offset.x + 100, offset.y + 60});
    (void)released.add_int32("buttons", 0);
    (void)platform_window->send(released);
    (void)driver_->wait_for_idle();
  }

  // A press of the primary button at \a where in window coordinates.
  void press(gfx::Point where) {
    Message down(msg_mouse_down);
    (void)down.add_point("where", where);
    (void)down.add_int32("buttons", 1);
    (void)down.add_int32("clicks", 1);
    (void)window().platform_window()->send(down);
    (void)driver_->wait_for_idle();
  }

  // Another window takes the focus.
  void activate_another() {
    auto other = std::make_unique<Window>(gfx::Rect{500, 500, 600, 560},
                                          "Other", WindowLook::titled);
    other->show();
    other_ = *Looper::run(std::move(other));
    (void)driver_->wait_for_idle();
    driver_->window("Other").platform_window()->activate();
    (void)driver_->wait_for_idle();
  }

 private:
  Application app_;
  std::unique_ptr<Driver> driver_;
  Messenger framed_;
  Messenger other_;
};

TEST(WindowFrameSkiaTest, TheTitledFramesMatchTheirSnapshots) {
  // What is tested: An application with the bundled fonts on the headless
  //   platform asks for the frames of the look; a window "Frames" of 240 ×
  //   120 in the looks "be", "haiku" and "flat", in the light and the dark
  //   colors, on a screen of scale 1 and 2: active; then with its close
  //   button pressed; then inactive (another window is activated).
  // Success criteria: Each matches WindowFrameSkiaTest_Active, _Pressed and
  //   _Inactive.<look>.<scheme>.skia.<scale>x.png within the
  //   text tolerance: BeOS R5's yellow tab (gray when inactive) with the
  //   bold title, the close and the zoom button, the five lines of the
  //   gray border with its resize marks; Haiku's DefaultDecorator (the tab
  //   with its gradient, the blended square buttons, the frame's five
  //   shades); the FlatDecorator (a flat tab that runs into the border);
  //   the pressed close button drawn pressed; the desktop transparent
  //   beside the tab. Pressed and inactive differ from active in at least
  //   one pixel, which the tolerance alone does not ensure.
  // Why it matters: The frames are Haiku's decorators ported line by line;
  //   the references, checked by eye against Haiku, pin their pixels, on
  //   high-resolution screens too.
  //
  // Given
  const TestEnvironment environment;
  auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  (void)gfx::SkiaBackend::add_to_registry(gfx::BackendRegistry::get_default());
  Application::set_window_frames(WindowFrames::look);

  for (const LookVariant& variant : look_variants) {
    for (const float scale : {1.0F, 2.0F}) {
      FramedSession session(variant, scale);
      const test::SnapshotOptions options =
          variant_options(variant, scale, Tolerance::text());

      // When / Then
      const Image active = shown_image(session.window());
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(active, "Active", options);
      session.press_close();
      const Image pressed = shown_image(session.window());
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(pressed, "Pressed", options);
      // the text tolerance would let a frame without the state pass
      EXPECT_FALSE(compare_images(active, pressed, Tolerance::exact()).passed)
          << "the close button is not drawn pressed";
      session.release_outside();
      session.activate_another();
      const Image inactive = shown_image(session.window());
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(inactive, "Inactive", options);
      EXPECT_FALSE(compare_images(active, inactive, Tolerance::exact()).passed)
          << "the frame is not drawn inactive";
    }
  }

  Application::set_window_frames(WindowFrames::system);
  text::TextSystem::set_default(nullptr);
}

TEST(WindowFrameSkiaTest, TheOtherWindowLooksMatchTheirSnapshots) {
  // What is tested: The window "Frames" of
  //   TheTitledFramesMatchTheirSnapshots, active, with the frames of the
  //   looks "be", "haiku" and "flat" in the light and the dark colors, in
  //   the window looks Floating, Modal and Document, on a screen of scale 1
  //   and 2.
  // Success criteria: Each matches WindowFrameSkiaTest_<window look>.<look>
  //   .<scheme>.skia.<scale>x.png within the text tolerance: floating with
  //   a border of three shades and a smaller tab in the plain font, modal
  //   with the titled border and no tab, document with the titled frame and
  //   the resize knob in the content's right bottom corner.
  // Why it matters: These are the cases of Haiku's decorators for
  //   B_FLOATING_WINDOW_LOOK, B_MODAL_WINDOW_LOOK and
  //   B_DOCUMENT_WINDOW_LOOK, ported line by line; palettes and dialogs
  //   look so in Haiku.
  //
  // Given
  const TestEnvironment environment;
  auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  (void)gfx::SkiaBackend::add_to_registry(gfx::BackendRegistry::get_default());
  Application::set_window_frames(WindowFrames::look);

  for (const LookVariant& variant : look_variants) {
    for (const auto& [window_look, name] :
         {std::pair{WindowLook::floating, "Floating"},
          std::pair{WindowLook::modal, "Modal"},
          std::pair{WindowLook::document, "Document"}}) {
      for (const float scale : {1.0F, 2.0F}) {
        const FramedSession session(variant, scale, window_look);

        // When / Then
        LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
            shown_image(session.window()), name,
            variant_options(variant, scale, Tolerance::text()));
      }
    }
  }

  Application::set_window_frames(WindowFrames::system);
  text::TextSystem::set_default(nullptr);
}

TEST(WindowFrameSkiaTest, TheRemainingFrameCasesMatchTheirSnapshots) {
  // What is tested: The window "Frames" of
  //   TheTitledFramesMatchTheirSnapshots with the frames of the looks "be",
  //   "haiku" and "flat" in the light and the dark colors, on a screen of
  //   scale 1 and 2: bordered (WindowLook::bordered); titled but neither
  //   closable nor zoomable; titled with its zoom button pressed.
  // Success criteria: Each matches WindowFrameSkiaTest_Bordered,
  //   _NoButtons and _ZoomPressed.<look>.<scheme>.skia.<scale>x.png within
  //   the text tolerance: a border without a tab; a tab with the title
  //   alone, narrower; the zoom button drawn pressed, which differs from
  //   the frame before the press in at least one pixel.
  // Why it matters: These are the remaining cases of Haiku's decorators,
  //   ported line by line, which no reference drew.
  //
  // Given
  const TestEnvironment environment;
  auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  (void)gfx::SkiaBackend::add_to_registry(gfx::BackendRegistry::get_default());
  Application::set_window_frames(WindowFrames::look);

  for (const LookVariant& variant : look_variants) {
    for (const float scale : {1.0F, 2.0F}) {
      const test::SnapshotOptions options =
          variant_options(variant, scale, Tolerance::text());

      // When / Then
      {
        const FramedSession session(variant, scale, WindowLook::bordered);
        LIBNGUI_EXPECT_IMAGE_SNAPSHOT(shown_image(session.window()), "Bordered",
                                      options);
      }
      {
        const FramedSession session(
            variant, scale, WindowLook::titled,
            WindowFlag::not_closable | WindowFlag::not_zoomable);
        LIBNGUI_EXPECT_IMAGE_SNAPSHOT(shown_image(session.window()),
                                      "NoButtons", options);
      }
      {
        FramedSession session(variant, scale);
        const Image active = shown_image(session.window());
        session.press_zoom();
        const Image pressed = shown_image(session.window());
        LIBNGUI_EXPECT_IMAGE_SNAPSHOT(pressed, "ZoomPressed", options);
        EXPECT_FALSE(compare_images(active, pressed, Tolerance::exact()).passed)
            << "the zoom button is not drawn pressed";
        session.release_outside();
      }
    }
  }

  Application::set_window_frames(WindowFrames::system);
  text::TextSystem::set_default(nullptr);
}

}  // namespace
