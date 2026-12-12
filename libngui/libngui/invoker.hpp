/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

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

/*! A message and where to send it (module G3), as Haiku's BInvoker; the
     base of controls and menu items, which send it when they are used.

     Differences to Haiku: the message is owned as std::unique_ptr; the
     target is a Messenger (no Target() returning a handler, CONVENTION.md,
    section N2.4); no observers (InvokeNotify() comes with the controls).
*/
class LIBNGUI_EXPORT Invoker {
 public:
  Invoker();
  /*!< No message, no target. */
  Invoker(std::unique_ptr<Message> message, Messenger target);
  /*!< Sends \a message to \a target. */
  virtual ~Invoker();
  /*!< Frees the message. */

  Invoker(const Invoker&) = delete;
  /*!< Not copyable. */
  Invoker& operator=(const Invoker&) = delete;
  /*!< Not copyable. */

  void set_message(std::unique_ptr<Message> message);
  /*!< Replaces the message; nullptr for none. */
  Message* message() const;
  /*!< The message, nullptr if none. */
  std::uint32_t command() const;
  /*!< What of the message, 0 if none. */

  void set_target(Messenger target);
  /*!< Sets the target. */
  void set_target(const Handler* handler, const Looper* looper = nullptr);
  /*!< Targets \a handler, as Messenger(handler, looper). */
  const Messenger& messenger() const;
  /*!< The target. */
  bool is_target_local() const;
  /*!< Always true. */

  void set_handler_for_reply(Handler* handler);
  /*!< Where replies go; nullptr for nowhere. */
  const Messenger& handler_for_reply() const;
  /*!< Where replies go. */

  virtual std::expected<void, Error> invoke(const Message* message = nullptr);
  /*!< Sends \a message, or a copy of the own one if it is
       nullptr; invalid_argument if there is neither. */

 private:
  std::unique_ptr<Message> message_;
  Messenger target_;
  Messenger reply_to_;
};

}  // namespace ngui
