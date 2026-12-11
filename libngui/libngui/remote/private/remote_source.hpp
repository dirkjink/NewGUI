/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The mark of the messages that come from another process through remote
// control (BMessage::IsSourceRemote()); the remote server sets it.

#include <memory>

#include <libngui/message.hpp>

#include <libngui/private/looper_port.hpp>

namespace ngui::remote::details {

struct RemoteSourceMark {
  static void set(BMessage& message) { message.fFromRemote = true; }

  // Makes \a message owe its reply to \a waiter, to be sent with
  // BMessenger::ForwardMessage(): a synchronous send whose wait the
  // remote server ends itself when it stops (BMessenger::SendMessage()
  // with a reply waits until the reply or its timeout).
  static void await_reply(BMessage& message,
                          const std::shared_ptr<ReplyWaiter>& waiter) {
    message.fDelivery = std::make_unique<MessageDelivery>();
    message.fDelivery->reply =
        std::make_unique<ReplyToken>(waiter, BMessenger());
  }
};

}  // namespace ngui::remote::details
