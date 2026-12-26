// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief Invoker: a message and the target it is sent to.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>

#include <cstdint>
#include <expected>
#include <memory>

namespace ngui {

class Handler;
class Looper;

/// A message and where to send it, as Haiku's BInvoker; the base of
/// controls and menu items, which send it when they are used.
///
/// Differences to Haiku: the message is owned as std::unique_ptr; the target is
/// a Messenger (no Target() returning a handler, CONVENTION.md, section N2.4);
/// no observers (InvokeNotify() comes with the controls).
class LIBNGUI_EXPORT Invoker {
 public:
  /// No message, no target.
  Invoker();
  /// Sends \a message to \a target.
  /// \param message The message to send; the invoker owns it. nullptr for
  /// none.
  /// \param target Where the message is sent.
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
  /// \param message The new message, taken over by the invoker, which frees
  /// the previous one. nullptr for none.
  void set_message(std::unique_ptr<Message> message);
  /// The message, nullptr if none.
  /// \return The message, still owned by the invoker; nullptr if none.
  [[nodiscard]] Message* message();
  /// As above, for a invoker that is only read (ADR-162).
  /// \return The message, still owned by the invoker; nullptr if none.
  [[nodiscard]] const Message* message() const;
  /// What of the message, 0 if none.
  /// \return The message's what code; 0 if there is no message.
  [[nodiscard]] std::uint32_t command() const;

  /// Sets the target.
  /// \param target The messenger the message is sent to from now on.
  void set_target(Messenger target);
  /// Targets \a handler, as Messenger::set_to() (Haiku's
  /// BInvoker::SetTarget(), which returns a status_t).
  /// \param handler The handler to target; nullptr targets the preferred
  /// handler of \a looper.
  /// \param looper The looper whose preferred handler is targeted if
  /// \a handler is nullptr; if both are given, \a handler must be in it.
  /// \return Nothing; ErrorCode::invalid_argument, the target then invalid,
  /// if neither is in a looper or \a handler is in another one than
  /// \a looper.
  [[nodiscard]] std::expected<void, Error> set_target(
      const Handler* handler, const Looper* looper = nullptr);
  /// The target.
  /// \return The messenger the message is sent to; an invalid messenger if
  /// no target was set.
  [[nodiscard]] const Messenger& messenger() const;
  /// Always true.
  /// \return true: there are only local targets.
  [[nodiscard]] static bool is_target_local();

  /// Where replies go; nullptr for nowhere.
  /// \param handler The handler that receives the replies; nullptr for
  /// nowhere.
  void set_handler_for_reply(Handler* handler);
  /// Where replies go, as handler_for_reply() gives it (NewGUI).
  /// \param reply_to The messenger that receives the replies; an invalid one
  /// for nowhere.
  void set_handler_for_reply(const Messenger& reply_to);
  /// Where replies go.
  /// \return The messenger that receives the replies; an invalid messenger
  /// if none was set.
  [[nodiscard]] const Messenger& handler_for_reply() const;

  /// Sends \a message, or a copy of the own one if it is nullptr;
  /// invalid_argument if there is neither. A widget's override may destroy the
  /// widget (ADR-150, with the exceptions).
  /// \param message The message to send, which stays the caller's; nullptr
  /// sends the invoker's own message.
  /// \return Nothing on success; ErrorCode::invalid_argument if there is no
  /// message to send, or the error of Messenger::send_message(), such
  /// as ErrorCode::not_found if the target's looper is gone.
  [[nodiscard]] virtual std::expected<void, Error> invoke(
      const Message* message = nullptr);

 private:
  std::unique_ptr<Message> message_;
  Messenger target_;
  Messenger reply_to_;
};

}  // namespace ngui
