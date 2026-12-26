// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/invoker.hpp>

#include <libngui/error.hpp>
#include <libngui/handler.hpp>
#include <libngui/messenger.hpp>
#include <libngui/sound/private/user_input.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <utility>

namespace ngui {

Invoker::Invoker() = default;

Invoker::Invoker(std::unique_ptr<Message> message, Messenger target)
    : message_(std::move(message)), target_(std::move(target)) {}

Invoker::~Invoker() = default;

void Invoker::set_message(std::unique_ptr<Message> message) {
  message_ = std::move(message);
}

Message* Invoker::message() { return message_.get(); }

const Message* Invoker::message() const { return message_.get(); }

std::uint32_t Invoker::command() const {
  return message_ != nullptr ? message_->what : 0;
}

void Invoker::set_target(Messenger target) { target_ = std::move(target); }

std::expected<void, Error> Invoker::set_target(const Handler* handler,
                                               const Looper* looper) {
  return target_.set_to(handler, looper);
}

const Messenger& Invoker::messenger() const { return target_; }

bool Invoker::is_target_local() { return true; }

void Invoker::set_handler_for_reply(Handler* handler) {
  reply_to_ = handler != nullptr ? Messenger(handler) : Messenger();
}

void Invoker::set_handler_for_reply(const Messenger& reply_to) {
  reply_to_ = reply_to;
}

const Messenger& Invoker::handler_for_reply() const { return reply_to_; }

std::expected<void, Error> Invoker::invoke(const Message* message) {
  const Message* sent = message != nullptr ? message : message_.get();
  if (sent == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message to send");
  }
  std::expected<void, Error> result = target_.send_message(*sent, reply_to_);
  if (result.has_value()) {
    sound::details::message_sent(sent->what);
  }
  return result;
}

}  // namespace ngui
