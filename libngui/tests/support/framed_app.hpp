/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the unit tests of window frames share: the frames looks give,
// a window and an application that run them in a fake platform.

#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/headless_platform.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/window.hpp>

#include <chrono>
#include <cstdint>
#include <memory>
#include <utility>

namespace ngui::test::window_frames {

using namespace ngui::platform;
using namespace std::chrono_literals;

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
             ModifierFlags modifiers = {}) {
    HeadlessWindow* window = platform();
    const gfx::Point offset = window->frame_layout().content_offset;
    Message message(what);
    (void)message.add_point("where", {where.x + offset.x, where.y + offset.y});
    (void)message.add_int32("buttons", buttons);
    (void)add_modifiers(message, modifiers);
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

}  // namespace ngui::test::window_frames
