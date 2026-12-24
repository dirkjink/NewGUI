/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/invoker.hpp>
#include <libngui/message.hpp>

#include <expected>

namespace ngui::details {

// What an invoke() of a widget sends: a copy of \a message, or of the
// \a invoker's own for nullptr, with "when" and "source". \a source is the
// widget as its class has it: an Invoker is a second base of the widgets and
// has another address. invalid_argument without a message.
inline std::expected<Message, Error> invocation_of(const Invoker& invoker,
                                                   const Message* message,
                                                   const void* source) {
  if (message == nullptr) {
    message = invoker.message();
  }
  if (message == nullptr) {
    return failure(ErrorCode::invalid_argument, "no message to send");
  }
  Message invocation = *message;
  (void)invocation.add_int64("when", Clock::get_default().now().count());
  (void)invocation.add_pointer("source", source);
  return invocation;
}

}  // namespace ngui::details
