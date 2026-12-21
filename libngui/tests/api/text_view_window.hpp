/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// What the tests of TextView share: the messages of their window, a
// window with a text view that a test drives through the platform, the
// state it reports back, and an input method's composition.

#include "look/stub_look.hpp"
#include "support/bytes.hpp"
#include "support/fixed_text_system.hpp"
#include <libngui/accessibility/accessibility.hpp>
#include <libngui/app_defs.hpp>
#include <libngui/application.hpp>
#include <libngui/clipboard.hpp>
#include <libngui/clock.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/test/driver.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/text_field.hpp>
#include <libngui/widgets/text_view.hpp>
#include <libngui/window.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ngui::test {

using namespace std::chrono_literals;

inline constexpr std::uint32_t msg_ask = four_char_code("ASK ");
inline constexpr std::uint32_t msg_set_text = four_char_code("STXT");
inline constexpr std::uint32_t msg_hide = four_char_code("HIDE");
inline constexpr std::uint32_t msg_delete_range = four_char_code("DELR");

// A window with a text view of 200 × 100 at (10, 10), focused; its text
// begins at (13, 11) in the window (insets 3 and 1). It answers msg_ask with
// the text, the selection and the number of lines, sets the text for
// msg_set_text and deletes "from" to "to" for msg_delete_range (as application
// code would).
class TextWindow : public Window {
 public:
  TextWindow() : Window({0, 0, 300, 200}, "text") {
    auto view = std::make_unique<widgets::TextView>(
        gfx::Rect{10, 10, 210, 110}, "text", gfx::Rect{0, 0, 200, 100});
    view_ = dynamic_cast<widgets::TextView*>(add_child(std::move(view)));
    view_->make_focus(true);
  }

  void message_received(Message* message) override {
    if (message->what == msg_set_text) {
      view_->set_text(message->get_string("text", ""));
      return;
    }
    if (message->what == msg_hide) {
      view_->hide_typing(message->get_bool("hide", true));
      return;
    }
    if (message->what == msg_delete_range) {
      view_->erase(message->get_int32("from", 0), message->get_int32("to", 0));
      return;
    }
    if (message->what == msg_undo) {
      // as a menu item targeting the focus would
      view_->message_received(message);
      return;
    }
    if (message->what != msg_ask) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_ask);
    std::int32_t start = 0;
    std::int32_t end = 0;
    view_->get_selection(&start, &end);
    (void)reply.add_string("text", view_->text());
    (void)reply.add_int32("start", start);
    (void)reply.add_int32("end", end);
    (void)reply.add_int32("lines", view_->count_lines());
    (void)reply.add_bool("hidden", view_->is_typing_hidden());
    (void)reply.add_float("top", view_->bounds().y0);
    (void)reply.add_int32("popups", count_popups());
    (void)message->send_reply(reply);
  }

 private:
  widgets::TextView* view_ = nullptr;
};

struct TextState {
  std::string text;
  std::int32_t start = -1;
  std::int32_t end = -1;
  std::int32_t lines = 0;
  bool hidden = false;
  float top = 0;
  std::int32_t popups = 0;
};

// The fixed text system for the duration of a test, and a running
// TextWindow, activated.
class RunningText {
 public:
  RunningText() {
    text::TextSystem::set_default(&text_);
    window_ = *Looper::run(std::make_unique<TextWindow>());
    Message activated(msg_window_activated);
    (void)activated.add_bool("active", true);
    EXPECT_TRUE(window_.send_message(activated).has_value());
  }

  ~RunningText() {
    (void)window_.send_message(msg_quit_requested);
    (void)window_.wait_for_looper_quit(5s);
    text::TextSystem::set_default(nullptr);
  }
  RunningText(const RunningText&) = delete;
  RunningText& operator=(const RunningText&) = delete;
  RunningText(RunningText&&) = delete;
  RunningText& operator=(RunningText&&) = delete;

  void key(std::string_view bytes, ModifierFlags modifiers = {}) {
    Message message(msg_key_down);
    (void)message.add_string("bytes", bytes);
    (void)add_modifiers(message, modifiers);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void type(std::string_view text) {
    for (const char c : text) {
      key(std::string(1, c));
    }
  }

  void mouse(std::uint32_t what, gfx::Point where, std::int32_t buttons,
             ModifierFlags modifiers = {}) {
    Message message(what);
    (void)message.add_point("where", where);
    (void)message.add_int32("buttons", buttons);
    (void)add_modifiers(message, modifiers);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void click(gfx::Point where, ModifierFlags modifiers = {}) {
    mouse(msg_mouse_down, where, 1, modifiers);
    mouse(msg_mouse_up, where, 0, modifiers);
  }

  void send(std::uint32_t what) {
    EXPECT_TRUE(window_.send_message(Message(what)).has_value());
  }

  void compose(std::string_view text, bool confirmed = false) {
    Message message(msg_input_method_event);
    if (text.empty() && !confirmed) {
      (void)message.add_int32("be:opcode", input_method_stopped);
    } else {
      (void)message.add_int32("be:opcode", input_method_changed);
      (void)message.add_string("be:string", text);
      (void)message.add_bool("be:confirmed", confirmed);
      (void)message.add_int32("be:selection", 0);
      (void)message.add_int32("be:selection",
                              static_cast<std::int32_t>(text.size()));
    }
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void hide(bool hide) {
    Message message(msg_hide);
    (void)message.add_bool("hide", hide);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void delete_range(std::int32_t from, std::int32_t to) {
    Message message(msg_delete_range);
    (void)message.add_int32("from", from);
    (void)message.add_int32("to", to);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  void set_text(std::string_view text) {
    Message message(msg_set_text);
    (void)message.add_string("text", text);
    EXPECT_TRUE(window_.send_message(message).has_value());
  }

  TextState ask() {
    Message reply;
    EXPECT_TRUE(window_.send_message(Message(msg_ask), &reply).has_value());
    EXPECT_TRUE(window_.send_message(Message(msg_ask), &reply).has_value());
    return {.text = std::string(reply.get_string("text", "?")),
            .start = reply.get_int32("start", -1),
            .end = reply.get_int32("end", -1),
            .lines = reply.get_int32("lines", 0),
            .hidden = reply.get_bool("hidden", false),
            .top = reply.get_float("top", -1),
            .popups = reply.get_int32("popups", -1)};
  }

 private:
  test::FixedTextSystem text_;
  Messenger window_;
};

// An input method's message with the text it composes, or the one that
// stops the composition for no text.
inline Message composition(std::string_view text) {
  Message message(msg_input_method_event);
  if (text.empty()) {
    (void)message.add_int32("be:opcode", input_method_stopped);
  } else {
    (void)message.add_int32("be:opcode", input_method_changed);
    (void)message.add_string("be:string", text);
    (void)message.add_bool("be:confirmed", false);
    (void)message.add_int32("be:selection", 0);
    (void)message.add_int32("be:selection",
                            static_cast<std::int32_t>(text.size()));
  }
  return message;
}

}  // namespace ngui::test
