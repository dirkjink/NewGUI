/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// A window of the stacking tests (Window::send_behind()) that goes behind
// another when asked, on its own thread.

#include <chrono>
#include <cstdint>

#include <libngui/message.hpp>
#include <libngui/messenger.hpp>
#include <libngui/window.hpp>

namespace ngui::test {

// Asks a StackWindow to go behind another: the messenger "behind", none
// for behind all; the reply has the bool "done".
inline constexpr std::uint32_t msg_send_behind = four_char_code("SBHD");

class StackWindow : public Window {
 public:
  StackWindow(gfx::Rect frame, const char* title)
      : Window(frame, title, WindowLook::titled) {}

  void message_received(Message* message) override {
    if (message->what != msg_send_behind) {
      Window::message_received(message);
      return;
    }
    Message reply(msg_send_behind);
    (void)reply.add_bool(
        "done",
        send_behind(message->get_messenger("behind", Messenger())).has_value());
    (void)message->send_reply(reply);
  }
};

// Asks \a window, a StackWindow, to go behind \a behind (or all if it is
// invalid); whether it did.
inline bool ask_send_behind(const Messenger& window, const Messenger& behind) {
  Message request(msg_send_behind);
  if (behind.is_valid()) {
    (void)request.add_messenger("behind", behind);
  }
  Message reply;
  if (!window.send_message(request, &reply, std::chrono::seconds(5))
           .has_value()) {
    return false;
  }
  return reply.get_bool("done", false);
}

}  // namespace ngui::test
