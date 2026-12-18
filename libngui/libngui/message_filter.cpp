/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/message_filter.hpp>

#include <libngui/handler.hpp>
#include <libngui/message.hpp>

#include <cstdint>
#include <optional>
#include <utility>

namespace ngui {

MessageFilter::MessageFilter(std::optional<std::uint32_t> command, Hook hook)
    : MessageFilter(MessageDelivery::any, MessageSource::any, command,
                    std::move(hook)) {}

MessageFilter::MessageFilter(MessageDelivery delivery, MessageSource source,
                             std::optional<std::uint32_t> command, Hook hook)
    : command_(command),
      delivery_(delivery),
      source_(source),
      hook_(std::move(hook)) {}

MessageFilter::~MessageFilter() = default;

FilterResult MessageFilter::filter(Message* message, Handler** target) {
  return hook_ ? hook_(message, target, this) : FilterResult::dispatch;
}

MessageDelivery MessageFilter::message_delivery() const { return delivery_; }

MessageSource MessageFilter::message_source() const { return source_; }

std::optional<std::uint32_t> MessageFilter::command() const { return command_; }

bool MessageFilter::filters_any_command() const {
  return !command_.has_value();
}

Looper* MessageFilter::looper() const {
  return owner_ != nullptr ? owner_->looper() : nullptr;
}

bool MessageFilter::applies(const Message& message) const {
  if (command_.has_value() && *command_ != message.what) {
    return false;
  }
  // As Haiku's BLooper::_ApplyFilters(): programmed means not dropped,
  // local means not from another process.
  const bool dropped = message.was_dropped();
  if ((delivery_ == MessageDelivery::dropped && !dropped) ||
      (delivery_ == MessageDelivery::programmed && dropped)) {
    return false;
  }
  const bool remote = message.is_source_remote();
  return source_ == MessageSource::any ||
         (source_ == MessageSource::remote && remote) ||
         (source_ == MessageSource::local && !remote);
}

}  // namespace ngui
