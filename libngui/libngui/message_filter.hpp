/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief MessageFilter: looks at messages before their handler does.

#include <libngui/export.hpp>

#include <cstdint>
#include <functional>
#include <optional>

namespace ngui {

class Handler;
class Looper;
class Message;

/// What a filter decides (Haiku's filter_result).
enum class FilterResult : std::uint8_t {
  skip,     ///< B_SKIP_MESSAGE: the message is not dispatched.
  dispatch  ///< B_DISPATCH_MESSAGE: it goes on, possibly to another target.
};

/// Which deliveries a filter looks at (Haiku's message_delivery).
enum class MessageDelivery : std::uint8_t {
  any,  ///< B_ANY_DELIVERY
  /// B_DROPPED_DELIVERY: dropped by drag and drop (Message::was_dropped()).
  dropped,
  programmed  ///< B_PROGRAMMED_DELIVERY: sent or posted, not dropped.
};

/// Which sources a filter looks at (Haiku's message_source).
enum class MessageSource : std::uint8_t {
  any,  ///< B_ANY_SOURCE
  /// B_REMOTE_SOURCE: another process, through remote control
  /// (Message::is_source_remote()).
  remote,
  local  ///< B_LOCAL_SOURCE: this process.
};

/// Looks at a message before its handler gets it, as Haiku's
/// MessageFilter: on a handler for the messages to it, or on a looper for all
/// of its messages (common filters). A filter may skip a message or change its
/// target to another handler of the same looper.
///
/// Subclasses override filter(); or a hook function is given, as in Haiku.
/// Handlers and loopers own their filters (std::unique_ptr).
///
/// While it runs, a filter may add filters to its handler or looper and remove
/// them, itself included. As in Haiku, the list is walked by index: a filter
/// added behind the running one sees the same message, and when the running
/// filter or one before it is removed, the next one misses that message. A
/// filter that lets the std::unique_ptr from remove_filter() or
/// Looper::remove_common_filter() go destroys itself and its hook; it must then
/// return without touching either.
///
/// A filter may also remove a handler from the looper or destroy it, its own
/// handler included (which destroys the filter, as above). The remaining
/// filters of that handler do not run then, and the message is dropped unless
/// the filter chose another target: a handler that left the looper gets no
/// message.
///
/// The filters of a new target run as well, and may choose another one again.
/// A message that is still handed on after 64 targets is dropped, as one that
/// a filter skips: the filters of the handlers hand it round in a circle.
class LIBNGUI_EXPORT MessageFilter {
 public:
  /// The hook form of filter().
  using Hook = std::function<FilterResult(Message* message, Handler** target,
                                          MessageFilter* filter)>;

  /// Filters all messages, or those with what = \a command; any delivery and
  /// source.
  /// \param command The `what` of the messages it looks at; std::nullopt for
  /// all.
  /// \param hook Called by filter() with the message, its target and this
  /// filter; empty to dispatch every message.
  explicit MessageFilter(std::optional<std::uint32_t> command = {},
                         Hook hook = {});
  /// Filters only \a delivery from \a source.
  /// \param delivery The deliveries it looks at.
  /// \param source The sources it looks at.
  /// \param command The `what` of the messages it looks at; std::nullopt for
  /// all.
  /// \param hook Called by filter() with the message, its target and this
  /// filter; empty to dispatch every message.
  MessageFilter(MessageDelivery delivery, MessageSource source,
                std::optional<std::uint32_t> command = {}, Hook hook = {});
  /// Default.
  virtual ~MessageFilter();

  /// Not copyable.
  MessageFilter(const MessageFilter&) = delete;
  /// Not copyable.
  MessageFilter& operator=(const MessageFilter&) = delete;
  MessageFilter(MessageFilter&&) = delete;
  MessageFilter& operator=(MessageFilter&&) = delete;

  /// Decides about \a message, which goes to \a *target; calls the hook, or
  /// dispatches if there is none.
  /// \param message The message; it stays its looper's.
  /// \param target The handler the message goes to; the filter may set
  /// \a *target to another handler of the same looper.
  /// \return FilterResult::skip to drop the message, FilterResult::dispatch to
  /// let it go on; the hook's result, or dispatch without a hook.
  virtual FilterResult filter(Message* message, Handler** target);

  /// The deliveries it looks at.
  /// \return The deliveries it looks at; MessageDelivery::any unless given.
  [[nodiscard]] MessageDelivery message_delivery() const;
  /// The sources it looks at.
  /// \return The sources it looks at; MessageSource::any unless given.
  [[nodiscard]] MessageSource message_source() const;
  /// The command it looks at, all if none.
  /// \return The `what` it looks at; std::nullopt for all.
  [[nodiscard]] std::optional<std::uint32_t> command() const;
  /// No command given.
  /// \return Whether it looks at every command.
  [[nodiscard]] bool filters_any_command() const;
  /// The looper of the handler or looper it is on.
  /// \return The looper; nullptr if the filter is on no handler or looper, or
  /// that is in no looper.
  [[nodiscard]] Looper* looper() const;

  /// Whether \a message matches command, delivery and source.
  /// \param message The message to test.
  /// \return Whether \a message has its command (if any), a delivery and a
  /// source it looks at.
  [[nodiscard]] bool applies(const Message& message) const;

 private:
  friend class Handler;
  friend class Looper;

  std::optional<std::uint32_t> command_;
  MessageDelivery delivery_;
  MessageSource source_;
  Hook hook_;
  Handler* owner_ = nullptr;
};

}  // namespace ngui
