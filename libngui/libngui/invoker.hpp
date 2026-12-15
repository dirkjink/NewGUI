/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Invoker: a message and the target it is sent to.

#include <cstdint>
#include <expected>
#include <memory>

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>

namespace ngui {

class Handler;
class Looper;

/// A message and where to send it (module G3), as Haiku's BInvoker; the
///  base of controls and menu items, which send it when they are used.
///
///  Differences to Haiku: the message is owned as std::unique_ptr; the
///  target is a Messenger (no Target() returning a handler, CONVENTION.md,
/// section N2.4); no observers (InvokeNotify() comes with the controls).
class LIBNGUI_EXPORT Invoker {
 public:
  /// No message, no target.
  Invoker();
  /// Sends \a message to \a target.
  Invoker(std::unique_ptr<Message> message, Messenger target);
  /// Frees the message.
  virtual ~Invoker();

  /// Not copyable.
  Invoker(const Invoker&) = delete;
  /// Not copyable.
  Invoker& operator=(const Invoker&) = delete;
  Invoker(Invoker&&) = delete;
  Invoker& operator=(Invoker&&) = delete;

  /// Replaces the message; nullptr for none.
  void set_message(std::unique_ptr<Message> message);
  /// The message, nullptr if none.
  [[nodiscard]] Message* message() const;
  /// What of the message, 0 if none.
  [[nodiscard]] std::uint32_t command() const;

  /// Sets the target.
  void set_target(Messenger target);
  /// Targets \a handler, as Messenger(handler, looper).
  void set_target(const Handler* handler, const Looper* looper = nullptr);
  /// The target.
  [[nodiscard]] const Messenger& messenger() const;
  /// Always true.
  [[nodiscard]] static bool is_target_local();

  /// Where replies go; nullptr for nowhere.
  void set_handler_for_reply(Handler* handler);
  /// Where replies go.
  [[nodiscard]] const Messenger& handler_for_reply() const;

  /// Sends \a message, or a copy of the own one if it is nullptr;
  /// invalid_argument if there is neither.
  virtual std::expected<void, Error> invoke(const Message* message = nullptr);

 private:
  std::unique_ptr<Message> message_;
  Messenger target_;
  Messenger reply_to_;
};

}  // namespace ngui
