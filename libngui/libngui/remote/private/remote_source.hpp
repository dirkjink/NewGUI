/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The mark of the messages that come from another process through remote
// control (Message::is_source_remote()); the remote server sets it.

#include <memory>

#include <libngui/message.hpp>

#include <libngui/private/looper_port.hpp>

namespace ngui::remote::details {

struct RemoteSourceMark {
  static void set(Message& message) { message.from_remote_ = true; }

  // Makes \a message owe its reply to \a waiter, to be sent with
  // Messenger::forward_message(): a synchronous send whose wait the
  // remote server ends itself when it stops (Messenger::send_message()
  // with a reply waits until the reply or its timeout).
  static void await_reply(
      Message& message,
      const std::shared_ptr<ngui::details::ReplyWaiter>& waiter) {
    message.delivery_ = std::make_unique<ngui::details::MessageDelivery>();
    message.delivery_->reply =
        std::make_unique<ngui::details::ReplyToken>(waiter, Messenger());
  }
};

}  // namespace ngui::remote::details
