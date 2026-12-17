/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief MessageRunner: sends a message at regular intervals.

#include <cstdint>
#include <expected>
#include <memory>

#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>

namespace ngui {

/// Sends a message to a target at regular intervals (module G3), as Haiku's
/// BMessageRunner, timed by a Clock (rule T1): the first message one interval
/// after construction, then every interval, \a count times or until the runner
/// is destroyed.
///
/// Differences to Haiku: the clock is a parameter (Clock::get_default() if
/// omitted); there is no be_app_messenger as default reply target;
/// start_sending() returns nothing to keep, the runner then lives until its
/// count is reached or the target is gone.
class LIBNGUI_EXPORT MessageRunner {
 public:
  /// Starts sending copies of \a message; a \a count of -1 is unlimited.
  /// init_check() tells whether it runs.
  /// \param target Where the messages go; must be valid. A target that is gone
  /// ends the runner.
  /// \param message The message to send; copied.
  /// \param interval The time between two messages, and before the first, in
  /// microseconds; must be greater than 0.
  /// \param count How many messages to send; -1 for no limit; 0 and counts
  /// below -1 are invalid, as for set_count().
  /// \param reply_to Where replies to the messages go; none by default.
  /// \param clock The clock that times the runner, not owned; it must outlive
  /// the runner. nullptr for Clock::get_default().
  MessageRunner(Messenger target, const Message& message, Clock::Time interval,
                std::int32_t count = -1, Messenger reply_to = {},
                Clock* clock = nullptr);
  /// Stops sending.
  ~MessageRunner();

  /// Not copyable.
  MessageRunner(const MessageRunner&) = delete;
  /// Not copyable.
  MessageRunner& operator=(const MessageRunner&) = delete;
  MessageRunner(MessageRunner&&) = delete;
  MessageRunner& operator=(MessageRunner&&) = delete;

  /// invalid_argument for an interval <= 0, a count of 0 or below -1, or an
  /// invalid target.
  /// \return Nothing if the runner runs; ErrorCode::invalid_argument if not.
  [[nodiscard]] std::expected<void, Error> init_check() const;
  /// A new interval, counted from now.
  /// \param interval The new time between two messages, in microseconds; must
  /// be
  /// greater than 0.
  /// \return Nothing on success; ErrorCode::invalid_argument for an interval of
  /// 0
  /// or less, or if init_check() fails.
  std::expected<void, Error> set_interval(Clock::Time interval);
  /// How many messages are still to be sent; -1 for no limit, 0 stops.
  /// \param count The messages still to be sent; -1 for no limit, 0 stops.
  /// \return Nothing on success; ErrorCode::invalid_argument for a count below
  /// -1, or if init_check() fails.
  std::expected<void, Error> set_count(std::int32_t count);
  /// The interval.
  /// \return The time between two messages, in microseconds.
  [[nodiscard]] Clock::Time interval() const;
  /// The messages still to be sent; negative for no limit.
  /// \return The number of messages still to be sent; negative for no limit, 0
  /// when the runner has stopped.
  [[nodiscard]] std::int32_t count() const;

  /// Sends \a count copies without a runner object; invalid_argument for an
  /// unlimited count.
  /// \param target Where the messages go; must be valid.
  /// \param message The message to send; copied.
  /// \param interval The time between two messages, and before the first, in
  /// microseconds; must be greater than 0.
  /// \param count How many messages to send; at least 1.
  /// \param clock The clock that times the messages, not owned; it must outlive
  /// them. nullptr for Clock::get_default().
  /// \return Nothing if sending started; ErrorCode::invalid_argument for a
  /// count
  /// below 1, an interval of 0 or less, or an invalid target.
  static std::expected<void, Error> start_sending(Messenger target,
                                                  const Message& message,
                                                  Clock::Time interval,
                                                  std::int32_t count,
                                                  Clock* clock = nullptr);

 private:
  struct State;

  std::shared_ptr<State> state_;
};

}  // namespace ngui
