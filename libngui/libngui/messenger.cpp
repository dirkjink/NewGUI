// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/messenger.hpp>

#include <libngui/error.hpp>
#include <libngui/looper.hpp>
#include <libngui/message.hpp>
#include <libngui/private/looper_port.hpp>
#include <libngui/sound/private/user_input.hpp>

#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <thread>
#include <utility>

namespace ngui {

Messenger::Messenger(const Handler* handler, const Looper* looper) {
  // NewGUI: which looper a handler is in belongs to that looper's thread
  // once it runs, which adds and removes handlers and ends the looper. From
  // another thread a programming error, ignored (ADR-138): the messenger
  // stays invalid; other threads copy a messenger. A looper as its own
  // handler is exempt: it is in itself all its life and keeps its port, so
  // whoever knows that it lives (the owner of an Application) may target it.
  const bool of_another_thread =
      handler != nullptr && handler->looper_ != nullptr &&
      static_cast<const Handler*>(handler->looper_) != handler &&
      !handler->looper_->on_own_thread();
  assert(!of_another_thread &&
         "Messenger(handler) from another thread; copy a Messenger");
  if (of_another_thread) {
    return;
  }
  if (handler != nullptr) {
    // A handler of another looper than the one given makes the messenger
    // invalid, as in Haiku (B_MISMATCHED_VALUES) and as set_to() does.
    if (handler->looper_ == nullptr ||
        (looper != nullptr && handler->looper_ != looper)) {
      return;
    }
    port_ = handler->looper_->port_;
    port_serial_ = handler->looper_->port_->serial();
    // The looper itself as target means its preferred handler only if
    // asked for with nullptr; as a handler it has a token of its own.
    token_ = handler->token_;
  } else if (looper != nullptr) {
    port_ = looper->port_;
    port_serial_ = looper->port_->serial();
    token_ = 0;
  }
}

std::expected<void, Error> Messenger::set_to(const Handler* handler,
                                             const Looper* looper) {
  *this = Messenger();
  if (handler != nullptr && looper != nullptr && handler->looper_ != looper) {
    return failure(ErrorCode::invalid_argument,
                   "the handler belongs to another looper");
  }
  *this = Messenger(handler, looper);
  if (port_.expired()) {
    return failure(ErrorCode::invalid_argument,
                   "neither handler nor looper is in a looper, or the "
                   "handler's looper runs on another thread");
  }
  return {};
}

bool Messenger::is_valid() const {
  const std::shared_ptr<details::LooperPort> port = port_.lock();
  return port != nullptr && port->is_open();
}

bool Messenger::is_target_local() { return true; }

std::expected<void, Error> Messenger::send(
    std::unique_ptr<Message> message) const {
  const std::shared_ptr<details::LooperPort> port = port_.lock();
  if (port == nullptr) {
    return failure(ErrorCode::not_found, "the looper has quit");
  }
  if (message->delivery_ == nullptr) {
    message->delivery_ = std::make_unique<details::MessageDelivery>();
  }
  message->delivery_->handler_token = token_;
  message->delivery_->of_user =
      sound::details::is_message_of_user(message->what);
  return port->push(std::move(message));
}

std::expected<void, Error> Messenger::forward_message(
    std::unique_ptr<Message> message) const {
  if (message == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message to forward");
  }
  // its reply token stays; the new looper delivers it anew
  if (message->delivery_ != nullptr) {
    message->delivery_->delivered = false;
  }
  return send(std::move(message));
}

std::expected<void, Error> Messenger::send_message(std::uint32_t command,
                                                   Handler* reply_to) const {
  return send_message(Message(command),
                      reply_to != nullptr ? Messenger(reply_to) : Messenger());
}

std::expected<void, Error> Messenger::send_message(
    std::uint32_t command, const Messenger& reply_to) const {
  return send_message(Message(command), reply_to);
}

std::expected<void, Error> Messenger::send_message(
    const Message& message) const {
  return send_message(message, Messenger());
}

std::expected<void, Error> Messenger::send_message(
    const Message& message, const Messenger& reply_to) const {
  auto copy = std::make_unique<Message>(message);
  copy->delivery_ = std::make_unique<details::MessageDelivery>();
  if (reply_to.port_.lock() != nullptr) {
    copy->delivery_->reply = std::make_unique<details::ReplyToken>(
        std::weak_ptr<details::ReplyWaiter>(), reply_to);
  }
  return send(std::move(copy));
}

std::expected<void, Error> Messenger::send_message(
    const Message& message, Message* reply,
    std::chrono::microseconds reply_timeout) const {
  if (reply == nullptr) {
    return failure(ErrorCode::invalid_argument, "no reply message");
  }
  const std::shared_ptr<details::LooperPort> port = port_.lock();
  if (port == nullptr) {
    return failure(ErrorCode::not_found, "the looper has quit");
  }
  if (port->thread() == std::this_thread::get_id()) {
    return failure(ErrorCode::invalid_argument,
                   "waiting for its own looper would deadlock");
  }
  // NewGUI: a looper that was not started answers nothing; waiting for it
  // would last until it is destroyed, for ever on the thread that is to
  // start it (Haiku waits)
  if (!port->has_started()) {
    return failure(ErrorCode::not_found, "the looper does not run");
  }

  const auto waiter = std::make_shared<details::ReplyWaiter>();
  auto copy = std::make_unique<Message>(message);
  copy->delivery_ = std::make_unique<details::MessageDelivery>();
  copy->delivery_->reply =
      std::make_unique<details::ReplyToken>(waiter, Messenger());
  const std::expected<void, Error> sent = send(std::move(copy));
  if (!sent.has_value()) {
    return sent;
  }

  std::optional<Message> answer = waiter->wait(reply_timeout);
  if (!answer.has_value()) {
    return failure(ErrorCode::timed_out, "no reply in time");
  }
  *reply = std::move(*answer);
  return {};
}

std::expected<void, Error> Messenger::wait_for_looper_quit(
    std::chrono::microseconds timeout) const {
  const std::shared_ptr<details::LooperPort> port = port_.lock();
  if (port == nullptr) {
    return {};
  }
  if (port->thread() == std::this_thread::get_id()) {
    return failure(ErrorCode::invalid_argument,
                   "a looper cannot wait for itself");
  }
  if (!port->wait_finished(timeout)) {
    return failure(ErrorCode::timed_out, "the looper still runs");
  }
  return {};
}

bool Messenger::operator==(const Messenger& other) const {
  return !port_.owner_before(other.port_) && !other.port_.owner_before(port_) &&
         token_ == other.token_;
}

std::size_t Messenger::hash_value() const {
  // stable while the messenger lives, also after its looper ended
  return std::hash<std::uint64_t>{}((port_serial_ * 0x9e3779b97f4a7c15ULL) ^
                                    static_cast<std::uint64_t>(token_));
}

}  // namespace ngui
