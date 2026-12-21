/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the tests of Window share: the messages of their windows, a view
// that records the events it gets, a window that a test drives through
// the platform, and the mouse events and requests it sends.

#include "support/fake_platform.hpp"
#include "support/fixed_text_system.hpp"
#include "support/pixel_backend.hpp"
#include "support/recording_looper.hpp"
#include "support/stack_layout.hpp"
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/layout/layout_utils.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/label.hpp>
#include <libngui/widgets/menu_item.hpp>
#include <libngui/widgets/pop_up_menu.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace ngui::test::window {

inline constexpr std::uint32_t msg_ask = four_char_code("ASK_");
inline constexpr std::uint32_t msg_invalidate = four_char_code("INVL");
inline constexpr std::uint32_t msg_resize_to_preferred = four_char_code("RTPF");
inline constexpr std::uint32_t msg_resize_to = four_char_code("RSZT");

inline std::string name(MouseTransit transit) {
  switch (transit) {
    case MouseTransit::entered:
      return "entered";
    case MouseTransit::inside:
      return "inside";
    case MouseTransit::exited:
      return "exited";
    case MouseTransit::outside:
      return "outside";
  }
  return "?";
}

inline std::string at(gfx::Point point) {
  return std::to_string(static_cast<int>(point.x)) + "," +
         std::to_string(static_cast<int>(point.y));
}

// A view that records its events and counts its draw() calls.
class EventView : public View {
 public:
  EventView(gfx::Rect frame, std::string_view name,
            std::shared_ptr<LooperRecord> record,
            ResizingMode mode = follow_left_top)
      : View(frame, name, mode, ViewFlag::will_draw | ViewFlag::frame_events),
        record_(std::move(record)) {}

  void draw(look::DrawContext& /*context*/) override { draws++; }

  void attached_to_window() override { record_->add(name() + " attached"); }

  void mouse_down(gfx::Point where) override {
    record_->add(name() + " down " + at(where));
    if (track_mouse) {
      set_mouse_event_mask(EventMask::pointer);
      make_focus();
    }
  }

  void mouse_up(gfx::Point where) override {
    record_->add(name() + " up " + at(where));
  }

  void mouse_moved(gfx::Point where, MouseTransit transit,
                   const Message* /*dragged*/) override {
    record_->add(name() + " " + window::name(transit) + " " + at(where));
  }

  void key_down(std::string_view bytes) override {
    record_->add(name() + " key " + std::string(bytes));
  }

  void window_activated(bool active) override {
    record_->add(name() + (active ? " active" : " inactive"));
  }

  void frame_resized(float width, float height) override {
    record_->add(name() + " resized " +
                 std::to_string(static_cast<int>(width)) + "x" +
                 std::to_string(static_cast<int>(height)));
  }

  void message_received(Message* message) override {
    if (message->what == msg_invalidate) {
      // Three invalidations in one message make one frame.
      invalidate();
      invalidate();
      invalidate();
      return;
    }
    View::message_received(message);
  }

  bool track_mouse = false;
  int draws = 0;

 private:
  std::shared_ptr<LooperRecord> record_;
};

// A window that answers msg_ask with what it drew, for the test thread.
class TestWindow : public Window {
 public:
  explicit TestWindow(gfx::Rect frame, WindowFlags flags = {})
      : Window(frame, "test", WindowLook::titled, flags) {}

  void message_received(Message* message) override {
    if (message->what == msg_resize_to_preferred) {
      resize_to_preferred();
      return;
    }
    if (message->what == msg_resize_to) {
      resize_to(message->get_float("width", 0),
                message->get_float("height", 0));
      return;
    }
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    // A frame that is due is drawn first, so that the answer shows
    // the state after everything sent before.
    update_if_needed();
    Message reply(msg_reply);
    (void)reply.add_int64("frames", static_cast<std::int64_t>(frame_count()));
    (void)reply.add_string(
        "focus", current_focus() != nullptr ? current_focus()->name() : "");
    (void)reply.add_rect("bounds", bounds());
    for (std::int32_t i = 0; i < count_children(); i++) {
      (void)reply.add_rect("frame", child_at(i)->frame());
    }
    float min_width = 0.0F;
    float max_width = 0.0F;
    float min_height = 0.0F;
    float max_height = 0.0F;
    min_width = size_limits().min_width;
    max_width = size_limits().max_width;
    min_height = size_limits().min_height;
    max_height = size_limits().max_height;
    (void)reply.add_float("minWidth", min_width);
    (void)reply.add_float("maxWidth", max_width);
    (void)reply.add_float("minHeight", min_height);
    (void)reply.add_float("maxHeight", max_height);
    if (display_list() != nullptr) {
      (void)reply.add_string("dump", gfx::dump_text(*display_list()));
    }
    (void)message->send_reply(reply);
  }
};

inline Message mouse(std::uint32_t what, gfx::Point where,
                     std::int32_t buttons) {
  Message message(what);
  (void)message.add_point("where", where);
  (void)message.add_int32("buttons", buttons);
  return message;
}

inline Message ask(const Messenger& window) {
  Message reply;
  EXPECT_TRUE(window.send_message(Message(msg_ask), &reply).has_value());
  return reply;
}

}  // namespace ngui::test::window
