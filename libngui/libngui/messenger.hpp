/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Messenger: the address of a handler, for sending messages from any
/// thread.

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>

#include <libngui/error.hpp>
#include <libngui/export.hpp>

namespace ngui::details {
class LooperPort;
}  // namespace ngui::details

namespace ngui {

class Application;
class Handler;
class Looper;
class Message;

/// The address of a handler in a looper (module G3), as Haiku's BMessenger: a
/// small value that any thread may copy and send messages to. It stays safe
/// when the looper is gone; sending then fails with not_found.
///
/// Differences to Haiku: only targets in the same process; no Target() and no
/// LockTarget(), since other threads reach a looper only through messages
/// (CONVENTION.md, section N2.4); wait_for_looper_quit() is new.
class LIBNGUI_EXPORT Messenger {
 public:
  /// Wait without a time limit (B_INFINITE_TIMEOUT).
  static constexpr std::chrono::microseconds infinite_timeout =
      (std::chrono::microseconds::max)();

  /// An invalid messenger.
  Messenger() = default;
  /// Targets \a handler in its looper, or, if \a handler is nullptr, the
  /// preferred handler of \a looper; invalid if neither is in a looper. On the
  /// looper's thread, or before it runs.
  explicit Messenger(const Handler* handler, const Looper* looper = nullptr);

  /// Targets as the constructor does; invalid_argument (the messenger then
  /// invalid) if neither is in a looper, or if \a handler belongs to another
  /// looper than \a looper (Haiku's B_MISMATCHED_VALUES).
  std::expected<void, Error> set_to(const Handler* handler,
                                    const Looper* looper = nullptr);

  /// The looper exists and accepts messages.
  [[nodiscard]] bool is_valid() const;
  /// Always true: there are only local targets.
  [[nodiscard]] static bool is_target_local();

  /// Sends a message with what = \a command; replies go to \a replyTo.
  std::expected<void, Error> send_message(std::uint32_t command,
                                          Handler* reply_to = nullptr) const;
  /// Sends a copy of \a message; not_found if the looper is gone.
  [[nodiscard]] std::expected<void, Error> send_message(
      const Message& message) const;
  /// As above; replies go to \a replyTo.
  [[nodiscard]] std::expected<void, Error> send_message(
      const Message& message, const Messenger& reply_to) const;
  /// Sends a copy of \a message and waits for the reply, msg_no_reply if the
  /// message is destroyed unanswered. timed_out after \a replyTimeout;
  /// invalid_argument on the target's own thread, where it would deadlock.
  std::expected<void, Error> send_message(
      const Message& message, Message* reply,
      std::chrono::microseconds reply_timeout = infinite_timeout) const;
  /// Sends \a message itself, a delivered one whose reply is still owed: the
  /// reply goes to its sender (Haiku forwards so with send_message(Message*));
  /// e.g. the application passes a scripting message on to a window
  /// (Looper::detach_current_message()). not_found if the looper is gone: the
  /// message is destroyed, a waiting sender gets msg_no_reply.
  [[nodiscard]] std::expected<void, Error> forward_message(
      std::unique_ptr<Message> message) const;

  /// Waits until the target's looper has ended and its object is destroyed;
  /// timed_out after \a timeout.
  [[nodiscard]] std::expected<void, Error> wait_for_looper_quit(
      std::chrono::microseconds timeout = infinite_timeout) const;

  /// Same looper and same handler.
  bool operator==(const Messenger& other) const;
  /// A hash that is equal for equal messengers (Haiku's hash_value());
  /// std::hash<Messenger> uses it.
  [[nodiscard]] std::size_t hash_value() const;

 private:
  friend class Application;
  friend class Looper;
  friend class Message;

  [[nodiscard]] std::expected<void, Error> send(
      std::unique_ptr<Message> message) const;

  std::weak_ptr<details::LooperPort> port_;
  std::uint64_t port_serial_ = 0;
  // the port's LooperPort::serial(), for hash_value()
  std::int32_t token_ = 0;
};

}  // namespace ngui

namespace std {

/// Messengers as keys of unordered containers.
template <>
struct hash<ngui::Messenger> {
  /// Messenger::hash_value() of \a messenger.
  size_t operator()(const ngui::Messenger& messenger) const noexcept {
    return messenger.hash_value();
  }
};

}  // namespace std
