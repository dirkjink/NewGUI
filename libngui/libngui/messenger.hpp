/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Messenger: the address of a handler, for sending messages from any
/// thread.

#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/export.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <utility>

namespace ngui::details {
class LooperPort;
}  // namespace ngui::details

namespace ngui {

class Application;
class Handler;
class Looper;
class Message;

/// The address of a handler in a looper, as Haiku's BMessenger: a
/// small value that any thread may copy and send messages to. It stays safe
/// when the looper is gone; sending then fails with not_found.
///
/// Its `const` members are thread-safe (\ref threads) once it exists: several
/// threads may copy, send with and compare one messenger at once. Changing a
/// messenger (assigning to it, set_to(), moving from it) is not: no other
/// thread may use that object meanwhile, as for any value. Making one from a
/// Handler is not either: that reads which looper the handler is in, which
/// belongs to that looper's thread (the constructor from a Handler says when it
/// may be called). The members that take a Handler* for the replies make such a
/// messenger and share that rule; another thread passes a Messenger.
///
/// Differences to Haiku: only targets in the same process; no Target() and no
/// LockTarget(), since other threads reach a looper only through messages
/// (CONVENTION.md, section N2.4); wait_for_looper_quit() is new.
class LIBNGUI_EXPORT Messenger {
 public:
  /// An invalid messenger.
  Messenger() = default;
  /// Targets \a handler in its looper, or, if \a handler is nullptr, the
  /// preferred handler of \a looper; invalid if neither is in a looper, or if
  /// both are given and \a handler is in another looper.
  ///
  /// On the looper's thread, or before the looper runs: the call reads which
  /// looper the handler is in, which that thread may change, and the looper,
  /// which that thread destroys. From another thread it is a programming
  /// error: asserted, then ignored, which leaves the messenger invalid
  /// (ADR-138). Another thread copies a messenger made on the looper's
  /// thread, or the one Looper::run() returned.
  ///
  /// The exception is a looper itself, given as \a handler or as \a looper
  /// without a handler: it is its own handler all its life, so any thread
  /// that knows the looper lives during the call may target it, as the owner
  /// of an Application does. For a looper that runs on a thread of its own
  /// only that thread knows.
  /// \param handler The target handler, not owned; nullptr for the preferred
  /// handler of \a looper.
  /// \param looper The target looper, not owned; nullptr for the looper of
  /// \a handler.
  explicit Messenger(const Handler* handler, const Looper* looper = nullptr);
  /// Default.
  ~Messenger() = default;
  /// The same target as \a other.
  /// \param other The messenger to copy.
  Messenger(const Messenger& other) = default;
  /// The same target as \a other.
  /// \param other The messenger to copy.
  /// \return This messenger.
  Messenger& operator=(const Messenger& other) = default;
  /// Takes the target of \a other, which is an invalid messenger afterwards,
  /// equal to a default one and with its hash (NewGUI: the implicit move left
  /// it the number hash_value() uses, so that it hashed unlike what it
  /// equaled).
  /// \param other The messenger to take the target from.
  Messenger(Messenger&& other) noexcept
      : port_(std::move(other.port_)),
        port_serial_(std::exchange(other.port_serial_, 0)),
        token_(std::exchange(other.token_, 0)) {}
  /// As the move constructor.
  /// \param other The messenger to take the target from.
  /// \return This messenger.
  Messenger& operator=(Messenger&& other) noexcept {
    port_ = std::move(other.port_);
    port_serial_ = std::exchange(other.port_serial_, 0);
    token_ = std::exchange(other.token_, 0);
    return *this;
  }

  /// Targets as the constructor does, under the constructor's thread rule;
  /// invalid_argument (the messenger then invalid) if neither is in a looper,
  /// or if \a handler belongs to another looper than \a looper (Haiku's
  /// B_MISMATCHED_VALUES), and for a call from another thread than the one
  /// that rule allows, which is a programming error and asserted first.
  /// \param handler The target handler, not owned; nullptr for the preferred
  /// handler of \a looper.
  /// \param looper The target looper, not owned; nullptr for the looper of
  /// \a handler.
  /// \return Nothing on success; ErrorCode::invalid_argument as above.
  [[nodiscard]] std::expected<void, Error> set_to(
      const Handler* handler, const Looper* looper = nullptr);

  /// The looper exists and accepts messages.
  /// \return true if the target's looper exists and accepts messages, false
  /// otherwise.
  [[nodiscard]] bool is_valid() const;
  /// Always true: there are only local targets.
  /// \return true.
  [[nodiscard]] static bool is_target_local();

  /// Sends a message with what = \a command; replies go to \a reply_to.
  /// With a \a reply_to only on the thread of that handler's looper, or
  /// before it runs: the call makes a messenger from the handler, as the
  /// constructor Messenger(const Handler*, const Looper*) does, with its
  /// thread rule. Any other thread uses the overload that takes a Messenger.
  /// \param command The `what` of the message to send.
  /// \param reply_to The handler that gets replies, not owned; nullptr for
  /// none. Given from another thread than its looper's it is a programming
  /// error: asserted, and the message is then sent without a reply target.
  /// \return Nothing on success; ErrorCode::not_found if the looper is gone,
  /// or the error of queuing the message.
  [[nodiscard]] std::expected<void, Error> send_message(
      std::uint32_t command, Handler* reply_to = nullptr) const;
  /// As above; replies go to \a reply_to, a handler of any looper (NewGUI:
  /// reply targets are messengers, the Handler* overloads stay for
  /// convenience; API consistency finding 62).
  /// \param command The `what` of the message to send.
  /// \param reply_to Where replies go; an invalid messenger for none.
  /// \return Nothing on success; ErrorCode::not_found if the looper is gone,
  /// or the error of queuing the message.
  [[nodiscard]] std::expected<void, Error> send_message(
      std::uint32_t command, const Messenger& reply_to) const;
  /// Sends a copy of \a message; not_found if the looper is gone.
  /// \param message The message to send; a copy is sent.
  /// \return Nothing on success; ErrorCode::not_found if the looper is gone,
  /// or the error of queuing the message.
  [[nodiscard]] std::expected<void, Error> send_message(
      const Message& message) const;
  /// As above; replies go to \a reply_to.
  /// \param message The message to send; a copy is sent.
  /// \param reply_to Where replies go; an invalid messenger for none.
  /// \return Nothing on success; ErrorCode::not_found if the looper is gone,
  /// or the error of queuing the message.
  [[nodiscard]] std::expected<void, Error> send_message(
      const Message& message, const Messenger& reply_to) const;
  /// Sends a copy of \a message and waits for the reply, msg_no_reply if the
  /// message is destroyed unanswered. timed_out after \a reply_timeout;
  /// invalid_argument on the target's own thread, where it would deadlock;
  /// NewGUI: not_found at once if the target was not started (Looper::run(),
  /// Application::run()), since nothing would answer (Haiku waits). On the
  /// main thread of a running application the wait goes on with the
  /// platform's work, as a Locker's does.
  /// \param message The message to send; a copy is sent.
  /// \param reply Receives the reply (msg_no_reply if there is none); must
  /// not be nullptr.
  /// \param reply_timeout How long to wait for the reply; infinite_timeout
  /// for no limit. A negative timeout counts as 0: the message is sent, and
  /// the call fails with timed_out unless the reply is there at once.
  /// \return Nothing once \a reply is filled in; ErrorCode::invalid_argument
  /// for a nullptr \a reply or on the target's thread, ErrorCode::not_found
  /// if the looper is gone or was not started, ErrorCode::timed_out without a
  /// reply in time.
  [[nodiscard]] std::expected<void, Error> send_message(
      const Message& message, Message* reply,
      std::chrono::microseconds reply_timeout = infinite_timeout) const;
  /// Sends \a message itself, a delivered one whose reply is still owed: the
  /// reply goes to its sender (Haiku forwards so with send_message(Message*));
  /// e.g. the application passes a scripting message on to a window
  /// (Looper::detach_current_message()). not_found if the looper is gone: the
  /// message is destroyed, a waiting sender gets msg_no_reply.
  /// \param message The delivered message to pass on, taken over.
  /// \return Nothing on success; ErrorCode::invalid_argument for nullptr,
  /// ErrorCode::not_found if the looper is gone.
  [[nodiscard]] std::expected<void, Error> forward_message(
      std::unique_ptr<Message> message) const;

  /// Waits until the target's looper has ended and its object is destroyed;
  /// timed_out after \a timeout. On the main thread of a running application
  /// the wait goes on with the platform's work, as a Locker's does.
  ///
  /// The looper's thread is not gone yet when the wait ends: it still destroys
  /// its thread_local objects (a view's cached look, say). Only the end of
  /// Application::run() waits for that as well, as far as it says (ADR-004). A
  /// program without a running application, a tool or a test, that returns from
  /// main() or unloads a plugin right after this wait can still meet those
  /// destructors.
  /// \param timeout How long to wait at most; infinite_timeout for no limit,
  /// 0 only asks. A negative timeout counts as 0.
  /// \return Nothing once the looper is gone (at once if it already was);
  /// ErrorCode::invalid_argument on the looper's own thread,
  /// ErrorCode::timed_out if it still runs after \a timeout.
  [[nodiscard]] std::expected<void, Error> wait_for_looper_quit(
      std::chrono::microseconds timeout = infinite_timeout) const;

  /// Same looper and same handler.
  /// \param other The messenger to compare with.
  /// \return Whether both target the same handler in the same looper.
  bool operator==(const Messenger& other) const;
  /// A hash that is equal for equal messengers (Haiku's HashValue());
  /// std::hash<Messenger> uses it.
  /// \return The hash value.
  [[nodiscard]] std::size_t hash_value() const;

 private:
  friend class Application;
  friend class Looper;
  friend class Message;

  [[nodiscard]] std::expected<void, Error> send(
      std::unique_ptr<Message> message) const;

  std::weak_ptr<details::LooperPort> port_;
  // the port's LooperPort::serial(), for hash_value(): copied, since the
  // port goes with its looper while the messenger stays
  std::uint64_t port_serial_ = 0;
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
