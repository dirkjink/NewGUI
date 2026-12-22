/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// A program that uses messaging and nothing of the toolkit (ADR-152): a
// looper on its own thread answers a message.
// Not a test: the test MessagingOnly.LinksNoToolkit (check_symbols.cmake)
// looks at what this program links, the test MessagingOnly.Runs runs it.
#include <libngui/app_defs.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>

#include <chrono>
#include <cstdint>
#include <memory>

namespace {

constexpr std::uint32_t msg_question = ngui::four_char_code("ASK?");
constexpr std::uint32_t msg_answer = ngui::four_char_code("OKAY");

class Answering final : public ngui::Looper {
 public:
  void message_received(ngui::Message* message) override {
    if (message->what == msg_question) {
      (void)message->send_reply(ngui::Message(msg_answer));
      return;
    }
    Looper::message_received(message);
  }
};

}  // namespace

int main() {
  const auto messenger = ngui::Looper::run(std::make_unique<Answering>());
  if (!messenger.has_value()) {
    return 1;
  }
  ngui::Message reply;
  const auto sent = messenger->send_message(ngui::Message(msg_question), &reply,
                                            std::chrono::seconds(10));
  (void)messenger->send_message(ngui::msg_quit_requested);
  return sent.has_value() && reply.what == msg_answer ? 0 : 1;
}
