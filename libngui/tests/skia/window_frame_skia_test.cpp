/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The frame of the look "be" drawn by Skia (WindowFrames::look): Haiku's
// BeDecorator around a window's content, the yellow tab of BeOS R5 with its
// close and zoom buttons, on a transparent window.

#include <chrono>
#include <memory>
#include <utility>

#include <gtest/gtest.h>

#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/test/gtest.hpp>
#include <libngui/test/image.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/window.hpp>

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
  explicit FramedWindow(WindowLook look = WindowLook::titled)
      : Window({100, 100, 340, 220}, "Frames", look) {
    (void)use_backend(std::make_unique<gfx::SkiaBackend>());
    add_child(std::make_unique<widgets::Button>(
        gfx::Rect{10, 10, 90, 35}, "ok", "OK", std::make_unique<Message>(1)));
  }
};

TEST(WindowFrameSkiaTest, TheBeFrameMatchesItsSnapshot) {
  // What is tested: An application with the bundled fonts on the headless
  // platform asks for the frames of the look; a window "Frames" of 240 ×
  // 120 in the look "be", active; then with its close button pressed; then
  // inactive (another window is activated).
  // Success criteria: The window as shown matches
  // WindowFrameSkiaTest_Active.be.skia.1x.png, ..._Pressed and
  // ..._Inactive within the text tolerance: BeOS R5's yellow tab (gray
  // when inactive) with the bold title, the close and the zoom button,
  // the five lines of the gray border with its resize marks, and the
  // desktop transparent beside the tab.
  // Why it matters: The frame is Haiku's BeDecorator ported line by line;
  // the references, checked by eye against Haiku's BeDecorator, pin its
  // pixels.
  //
  // Given
  const TestEnvironment environment;
  auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  (void)gfx::SkiaBackend::add_to_registry(gfx::BackendRegistry::get_default());
  Application::set_window_frames(WindowFrames::look);
  Application app("application/x-vnd.ngui-window-frame-skia-test");
  auto driver = std::make_unique<Driver>(app);
  auto owned = std::make_unique<FramedWindow>();
  owned->show();
  const Messenger framed = *Looper::run(std::move(owned));
  ASSERT_TRUE(driver->wait_for_idle().has_value());
  const WindowRef window = driver->window("Frames");
  window.platform_window()->activate();
  ASSERT_TRUE(driver->wait_for_idle().has_value());

  // When / Then
  LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
      shown_image(window), "Active",
      {.look = "be", .backend = "skia", .tolerance = Tolerance::text()});

  // the close button pressed (the mouse stays on it)
  platform::HeadlessWindow* platform_window = window.platform_window();
  const gfx::Point offset = platform_window->frame_layout().content_offset;
  Message down(msg_mouse_down);
  (void)down.add_point("where", {offset.x + 5, offset.y - 12});
  (void)down.add_int32("buttons", 1);
  (void)down.add_int32("clicks", 1);
  (void)platform_window->send(down);
  ASSERT_TRUE(driver->wait_for_idle().has_value());
  LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
      shown_image(window), "Pressed",
      {.look = "be", .backend = "skia", .tolerance = Tolerance::text()});
  Message up(msg_mouse_moved);
  (void)up.add_point("where", {offset.x + 100, offset.y + 60});
  (void)up.add_int32("buttons", 1);
  (void)platform_window->send(up);
  Message released(msg_mouse_up);
  (void)released.add_point("where", {offset.x + 100, offset.y + 60});
  (void)released.add_int32("buttons", 0);
  (void)platform_window->send(released);

  // another window takes the focus
  auto other = std::make_unique<Window>(gfx::Rect{500, 500, 600, 560}, "Other",
                                        WindowLook::titled);
  other->show();
  const Messenger other_window = *Looper::run(std::move(other));
  ASSERT_TRUE(driver->wait_for_idle().has_value());
  driver->window("Other").platform_window()->activate();
  ASSERT_TRUE(driver->wait_for_idle().has_value());
  LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
      shown_image(window), "Inactive",
      {.look = "be", .backend = "skia", .tolerance = Tolerance::text()});

  (void)other_window.send_message(msg_quit_requested);
  (void)framed.send_message(msg_quit_requested);
  (void)other_window.wait_for_looper_quit(5s);
  (void)framed.wait_for_looper_quit(5s);
  driver.reset();
  Application::set_window_frames(WindowFrames::system);
  text::TextSystem::set_default(nullptr);
}

TEST(WindowFrameSkiaTest, TheHaikuAndFlatFramesMatchTheirSnapshots) {
  // What is tested: The window "Frames" of TheBeFrameMatchesItsSnapshot
  // with the frames of the look, in the looks "haiku" and "flat": active,
  // then inactive (another window is activated).
  // Success criteria: Each matches WindowFrameSkiaTest_Active.<look>... and
  // _Inactive.<look>.skia.1x.png within the text tolerance: Haiku's
  // DefaultDecorator (the tab with its gradient, the blended square
  // buttons, the frame's five shades) and the FlatDecorator (a flat tab
  // that runs into the border).
  // Why it matters: The frames are Haiku's decorators ported line by line;
  // the references, checked by eye against Haiku, pin their pixels.
  //
  // Given
  const TestEnvironment environment;
  auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  (void)gfx::SkiaBackend::add_to_registry(gfx::BackendRegistry::get_default());
  Application::set_window_frames(WindowFrames::look);

  for (const char* look : {"haiku", "flat"}) {
    (void)look::LookRegistry::get_default().set_current(look);
    Application app("application/x-vnd.ngui-window-frame-skia-test");
    auto driver = std::make_unique<Driver>(app);
    auto owned = std::make_unique<FramedWindow>();
    owned->show();
    const Messenger framed = *Looper::run(std::move(owned));
    ASSERT_TRUE(driver->wait_for_idle().has_value());
    const WindowRef window = driver->window("Frames");
    window.platform_window()->activate();
    ASSERT_TRUE(driver->wait_for_idle().has_value());

    // When / Then
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
        shown_image(window), "Active",
        {.look = look, .backend = "skia", .tolerance = Tolerance::text()});

    auto other = std::make_unique<Window>(gfx::Rect{500, 500, 600, 560},
                                          "Other", WindowLook::titled);
    other->show();
    const Messenger other_window = *Looper::run(std::move(other));
    ASSERT_TRUE(driver->wait_for_idle().has_value());
    driver->window("Other").platform_window()->activate();
    ASSERT_TRUE(driver->wait_for_idle().has_value());
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
        shown_image(window), "Inactive",
        {.look = look, .backend = "skia", .tolerance = Tolerance::text()});

    (void)other_window.send_message(msg_quit_requested);
    (void)framed.send_message(msg_quit_requested);
    (void)other_window.wait_for_looper_quit(5s);
    (void)framed.wait_for_looper_quit(5s);
    driver.reset();
  }

  (void)look::LookRegistry::get_default().set_current("be");
  Application::set_window_frames(WindowFrames::system);
  text::TextSystem::set_default(nullptr);
}

TEST(WindowFrameSkiaTest, TheOtherWindowLooksMatchTheirSnapshots) {
  // What is tested: The window "Frames" of TheBeFrameMatchesItsSnapshot,
  // active, with the frames of the looks "be", "haiku" and "flat" in the
  // window looks Floating, Modal and Document.
  // Success criteria: Each matches WindowFrameSkiaTest_<look>.<control
  // look>.skia.1x.png within the text tolerance: floating with a border
  // of three shades and a smaller tab in the plain font, modal with the
  // titled border and no tab, document with the titled frame and the
  // resize knob in the content's right bottom corner.
  // Why it matters: These are the cases of Haiku's decorators for
  // B_FLOATING_WINDOW_LOOK, B_MODAL_WINDOW_LOOK and B_DOCUMENT_WINDOW_LOOK,
  // ported line by line; palettes and dialogs look so in Haiku.
  //
  // Given
  const TestEnvironment environment;
  auto text = std::move(*text::FontTextSystem::create_bundled());
  text::TextSystem::set_default(text.get());
  (void)gfx::SkiaBackend::add_to_registry(gfx::BackendRegistry::get_default());
  Application::set_window_frames(WindowFrames::look);

  for (const char* look : {"be", "haiku", "flat"}) {
    (void)look::LookRegistry::get_default().set_current(look);
    for (const auto& [windowLook, name] :
         {std::pair{WindowLook::floating, "Floating"},
          std::pair{WindowLook::modal, "Modal"},
          std::pair{WindowLook::document, "Document"}}) {
      Application app("application/x-vnd.ngui-window-frame-skia-test");
      auto driver = std::make_unique<Driver>(app);
      auto owned = std::make_unique<FramedWindow>(windowLook);
      owned->show();
      const Messenger framed = *Looper::run(std::move(owned));
      ASSERT_TRUE(driver->wait_for_idle().has_value());
      const WindowRef window = driver->window("Frames");
      window.platform_window()->activate();
      ASSERT_TRUE(driver->wait_for_idle().has_value());

      // When / Then
      LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
          shown_image(window), name,
          {.look = look, .backend = "skia", .tolerance = Tolerance::text()});

      (void)framed.send_message(msg_quit_requested);
      (void)framed.wait_for_looper_quit(5s);
      driver.reset();
    }
  }

  (void)look::LookRegistry::get_default().set_current("be");
  Application::set_window_frames(WindowFrames::system);
  text::TextSystem::set_default(nullptr);
}

}  // namespace
