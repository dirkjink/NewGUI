/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// What a draw() changes in its window while the frame is recorded: the next
// frame shows it, in the window and in a popup.

#include "api/window_events.hpp"
#include "support/application_runner.hpp"
#include "support/fake_platform.hpp"
#include "support/pixel_backend.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/view.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace ngui::test::window;
using namespace std::chrono_literals;

constexpr std::uint32_t msg_open = four_char_code("OPEN");

// A view of 60 × 40 with the child "early" at (0, 0) and, after it, one that
// invalidates "early" in its first draw(), as a view that finds its content
// changed would; both 10 × 10.
std::unique_ptr<View> late_change(gfx::Rect frame) {
  class Late : public View {
   public:
    Late()
        : View(gfx::Rect{20, 0, 30, 10}, "late", follow_left_top,
               ViewFlag::will_draw) {}
    void draw(look::DrawContext& /*context*/) override {
      if (!std::exchange(drawn_, true)) {
        parent()->child_at(0)->invalidate();
      }
    }

   private:
    bool drawn_ = false;
  };
  auto view = std::make_unique<View>(frame, "content", follow_left_top,
                                     ViewFlag::will_draw);
  view->add_child(std::make_unique<View>(gfx::Rect{0, 0, 10, 10}, "early",
                                         follow_left_top, ViewFlag::will_draw));
  view->add_child(std::make_unique<Late>());
  return view;
}

// A TestWindow that opens a popup with late_change() for msg_open.
class OpeningWindow : public TestWindow {
 public:
  using TestWindow::TestWindow;

  void message_received(Message* message) override {
    if (message->what == msg_open) {
      (void)open_popup(late_change({120, 130, 180, 170}));
      return;
    }
    TestWindow::message_received(message);
  }
};

TEST(WindowDrawTest, WhatADrawInvalidatesIsShownInTheNextFrame) {
  // What is tested: A window of 200 × 100 on a fake platform, and a popup of
  // 60 × 40 it opens. In both, a view invalidates an earlier sibling of 10 × 10
  // in its first draw().
  // Success criteria: Both present two frames: the first whole, the second
  // only the sibling's area.
  // Why it matters: The areas to present were cleared after the views had
  // drawn, so what a draw() changed was recorded, but not shown until
  // something else changed there (defect analysis 2026-12-23T20-33-14,
  // finding 9).
  //
  // Given
  auto platform = std::make_unique<FakePlatform>();
  FakePlatform* fake = platform.get();
  Application app("application/x-vnd.ngui-window-draw-test");
  app.set_pulse_rate(Clock::Time::zero());
  ASSERT_TRUE(app.use_platform(std::move(platform)).has_value());
  const ApplicationRunner runner(app);
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (platform::extension::current() == nullptr &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::yield();
  }
  ASSERT_NE(platform::extension::current(), nullptr);
  auto owned = std::make_unique<OpeningWindow>(gfx::Rect{50, 60, 250, 160});
  ASSERT_TRUE(owned->use_backend(std::make_unique<PixelBackend>()).has_value());
  owned->add_child(late_change({40, 50, 100, 90}));
  owned->show();

  // When
  const Messenger window = *Looper::run(std::move(owned));
  ASSERT_EQ(fake->windows().size(), 1U);
  FakeWindow* main = fake->windows()[0];
  const bool main_twice = main->wait_for_presents(2);
  const std::vector<std::vector<gfx::IntRect>> in_window = main->presented();
  ASSERT_TRUE(window.send_message(msg_open).has_value());
  (void)ask(window);
  ASSERT_EQ(fake->windows().size(), 2U);
  FakeWindow* popup = fake->windows()[1];
  const bool popup_twice = popup->wait_for_presents(2);
  const std::vector<std::vector<gfx::IntRect>> in_popup = popup->presented();
  ASSERT_TRUE(window.send_message(msg_quit_requested).has_value());
  ASSERT_TRUE(window.wait_for_looper_quit(5s).has_value());

  // Then
  ASSERT_TRUE(main_twice);
  ASSERT_TRUE(popup_twice);
  EXPECT_EQ(in_window[0], (std::vector<gfx::IntRect>{{0, 0, 200, 100}}));
  EXPECT_EQ(in_window[1], (std::vector<gfx::IntRect>{{40, 50, 50, 60}}));
  EXPECT_EQ(in_popup[0], (std::vector<gfx::IntRect>{{0, 0, 60, 40}}));
  EXPECT_EQ(in_popup[1], (std::vector<gfx::IntRect>{{0, 0, 10, 10}}));
}

}  // namespace
