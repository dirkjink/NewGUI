/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// A window of the stacking tests (BWindow::SendBehind()) that goes behind
// another when asked, on its own thread.

#include <chrono>
#include <cstdint>

#include <libngui/Message.hpp>
#include <libngui/Messenger.hpp>
#include <libngui/Window.hpp>

namespace ngui::test {

// Asks a StackWindow to go behind another: the messenger "behind", none
// for behind all; the reply has the bool "done".
inline constexpr std::uint32_t kSendBehind = FourCharCode("SBHD");

class StackWindow : public BWindow {
 public:
  StackWindow(gfx::Rect frame, const char* title)
      : BWindow(frame, title, BWindowLook::Titled) {}

  void MessageReceived(BMessage* message) override {
    if (message->what != kSendBehind) {
      BWindow::MessageReceived(message);
      return;
    }
    BMessage reply(kSendBehind);
    (void)reply.AddBool(
        "done",
        SendBehind(message->GetMessenger("behind", BMessenger())).has_value());
    (void)message->SendReply(reply);
  }
};

// Asks \a window, a StackWindow, to go behind \a behind (or all if it is
// invalid); whether it did.
inline bool AskSendBehind(const BMessenger& window, const BMessenger& behind) {
  BMessage request(kSendBehind);
  if (behind.IsValid()) {
    (void)request.AddMessenger("behind", behind);
  }
  BMessage reply;
  if (!window.SendMessage(request, &reply, std::chrono::seconds(5))
           .has_value()) {
    return false;
  }
  return reply.GetBool("done", false);
}

}  // namespace ngui::test
