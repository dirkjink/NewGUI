/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/app_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

namespace ngui::test {

// A running looper that keeps every message sent to it, the target of
// controls under test: messages() gives what arrived until then.
class Inbox {
 public:
  Inbox() : received_(std::make_shared<Received>()) {
    messenger_ = *Looper::run(std::make_unique<Keeper>(received_));
  }

  ~Inbox() {
    (void)messenger_.send_message(msg_quit_requested);
    EXPECT_TRUE(
        messenger_.wait_for_looper_quit(std::chrono::seconds(5)).has_value());
  }
  Inbox(const Inbox&) = delete;
  Inbox& operator=(const Inbox&) = delete;
  Inbox(Inbox&&) = delete;
  Inbox& operator=(Inbox&&) = delete;

  [[nodiscard]] const Messenger& messenger() const { return messenger_; }

  // Every message sent before the call, in order.
  [[nodiscard]] std::vector<Message> messages() const {
    Message reply;
    EXPECT_TRUE(
        messenger_.send_message(Message(sync), &reply, std::chrono::seconds(5))
            .has_value());
    const std::scoped_lock guard(received_->lock);
    return received_->messages;
  }

 private:
  static constexpr std::uint32_t sync = four_char_code("SYNC");

  struct Received {
    std::mutex lock;
    std::vector<Message> messages;
  };

  class Keeper : public Looper {
   public:
    explicit Keeper(std::shared_ptr<Received> received)
        : Looper("inbox"), received_(std::move(received)) {}

    void message_received(Message* message) override {
      if (message->what == sync) {
        (void)message->send_reply(Message(sync));
        return;
      }
      const std::scoped_lock guard(received_->lock);
      received_->messages.push_back(*message);
    }

   private:
    std::shared_ptr<Received> received_;
  };

  std::shared_ptr<Received> received_;
  Messenger messenger_;
};

}  // namespace ngui::test
