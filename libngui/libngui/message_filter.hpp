/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cstdint>
#include <functional>
#include <optional>

#include <libngui/export.hpp>

namespace ngui {

class Handler;
class Looper;
class Message;

/*! What a filter decides (Haiku's filter_result). */
enum class FilterResult : std::uint8_t {
  skip,    /*!< B_SKIP_MESSAGE: the message is not dispatched. */
  dispatch /*!< B_DISPATCH_MESSAGE: it goes on, possibly to another target. */
};

/*! Which deliveries a filter looks at (Haiku's message_delivery). */
enum class MessageDelivery : std::uint8_t {
  any,       /*!< B_ANY_DELIVERY */
  dropped,   /*!< B_DROPPED_DELIVERY: dropped by drag and drop
                  (Message::was_dropped()). */
  programmed /*!< B_PROGRAMMED_DELIVERY: sent or posted, not dropped. */
};

/*! Which sources a filter looks at (Haiku's message_source). */
enum class MessageSource : std::uint8_t {
  any,    /*!< B_ANY_SOURCE */
  remote, /*!< B_REMOTE_SOURCE: another process, through remote control
               (Message::is_source_remote()). */
  local   /*!< B_LOCAL_SOURCE: this process. */
};

/*! Looks at a message before its handler gets it (module G3), as Haiku's
    MessageFilter: on a handler for the messages to it, or on a looper for
    all of its messages (common filters). A filter may skip a message or
    change its target to another handler of the same looper.

    Subclasses override filter(); or a hook function is given, as in Haiku.
    Handlers and loopers own their filters (std::unique_ptr).

    While it runs, a filter may add filters to its handler or looper and
    remove them, itself included. As in Haiku, the list is walked by index:
    a filter added behind the running one sees the same message, and when
    the running filter or one before it is removed, the next one misses
    that message. A filter that lets the std::unique_ptr from
    remove_filter() or Looper::remove_common_filter() go destroys itself and
    its hook; it must then return without touching either.
*/
class LIBNGUI_EXPORT MessageFilter {
 public:
  /*! The hook form of filter(). */
  using Hook = std::function<FilterResult(Message* message, Handler** target,
                                          MessageFilter* filter)>;

  explicit MessageFilter(std::optional<std::uint32_t> command = {},
                         Hook hook = {});
  /*!< Filters all messages, or those with what =
       \a command; any delivery and source. */
  MessageFilter(MessageDelivery delivery, MessageSource source,
                std::optional<std::uint32_t> command = {}, Hook hook = {});
  /*!< Filters only \a delivery from \a source. */
  virtual ~MessageFilter();
  /*!< Default. */

  MessageFilter(const MessageFilter&) = delete;
  /*!< Not copyable. */
  MessageFilter& operator=(const MessageFilter&) = delete;
  /*!< Not copyable. */

  virtual FilterResult filter(Message* message, Handler** target);
  /*!< Decides about \a message, which goes to \a *target;
       calls the hook, or dispatches if there is none. */

  MessageDelivery message_delivery() const;
  /*!< The deliveries it looks at. */
  MessageSource message_source() const;
  /*!< The sources it looks at. */
  std::optional<std::uint32_t> command() const;
  /*!< The command it looks at, all if none. */
  bool filters_any_command() const;
  /*!< No command given. */
  Looper* looper() const;
  /*!< The looper of the handler or looper it is on. */

  bool applies(const Message& message) const;
  /*!< Whether \a message matches command, delivery and
       source. */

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
