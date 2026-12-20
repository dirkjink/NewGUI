/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/message_runner.hpp>

#include <libngui/clock.hpp>
#include <libngui/error.hpp>
#include <libngui/message.hpp>
#include <libngui/messenger.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <mutex>
#include <utility>

namespace ngui {

// Shared with the scheduled action, which holds it weakly: a runner that is
// destroyed stops at once, even while the clock is about to run it.
//
// Invariant: State::lock comes before any lock of the clock. The runner calls
// the clock (now(), schedule(), cancel()) with the lock held, and the clock's
// action takes it in fire(); that is free of deadlock only because a clock
// runs and destroys its actions with none of its own locks held (Clock's
// class block and schedule()).
struct MessageRunner::State {
  std::mutex lock;
  Clock& clock;
  Messenger target;
  Message message;
  Messenger reply_to;
  Clock::Time interval;
  std::int32_t count;
  Clock::TimerId timer = 0;
  std::uint64_t generation = 0;  // of the action scheduled last
  bool valid;
  bool detached = false;  // start_sending(): no runner object

  State(Clock& the_clock, Messenger the_target, Message the_message,
        Messenger the_reply_to, Clock::Time the_interval,
        std::int32_t the_count)
      : clock(the_clock),
        target(std::move(the_target)),
        message(std::move(the_message)),
        reply_to(std::move(the_reply_to)),
        interval(the_interval),
        count(the_count),
        // NewGUI: a count below -1 is invalid, as set_count() refuses it;
        // Haiku sends without end for every negative count
        valid(the_interval > Clock::Time::zero() && the_count != 0 &&
              the_count >= -1 && target.is_valid()) {}

  // Schedules the next message one interval after \a from; with lock held.
  // A runner object holds its state, so the action holds it weakly; a
  // detached one (start_sending()) lives through its scheduled actions.
  // Invariant: each action carries its generation: one that the clock had
  // already taken out when a change scheduled anew could not be canceled,
  // and must not start a second chain when it runs.
  static void schedule_next(const std::shared_ptr<State>& state,
                            Clock::Time from) {
    // A due time beyond the clock's range cannot be told. The action waits
    // at the end of the range instead, which never comes on the system
    // clock, and is marked: a clock that does get there (a ManualClock that
    // a test starts near the end) must not take it for a message that is
    // due, which would be due again at once, without end.
    const bool never = from > Clock::Time::zero() &&
                       state->interval > Clock::Time::max() - from;
    const Clock::Time due = never ? Clock::Time::max() : from + state->interval;
    const std::uint64_t generation = ++state->generation;
    if (state->detached) {
      state->timer =
          state->clock.schedule(due, [state, due, generation, never] {
            fire(state, due, generation, never);
          });
      return;
    }
    const std::weak_ptr<State> weak = state;
    state->timer = state->clock.schedule(due, [weak, due, generation, never] {
      if (const std::shared_ptr<State> alive = weak.lock()) {
        fire(alive, due, generation, never);
      }
    });
  }

  // \a never: the action stands for a due time beyond the clock's range
  // (schedule_next()).
  static void fire(const std::shared_ptr<State>& state, Clock::Time due,
                   std::uint64_t generation, bool never) {
    const std::scoped_lock guard(state->lock);
    if (generation != state->generation || state->count == 0) {
      return;
    }
    // the clock is at its end: the runner rests with the messages it still
    // has to send, none of which can come
    if (never) {
      state->timer = 0;
      return;
    }
    const bool sent =
        state->target.send_message(state->message, state->reply_to).has_value();
    if (state->count > 0) {
      state->count--;
    }
    // A target that is gone ends the runner, as Haiku's does.
    if (!sent) {
      state->count = 0;
    }
    if (state->count != 0) {
      schedule_next(state, due);
    } else {
      state->timer = 0;
    }
  }
};

MessageRunner::MessageRunner(Messenger target, const Message& message,
                             Clock::Time interval, std::int32_t count,
                             Messenger reply_to, Clock* clock)
    : state_(std::make_shared<State>(
          clock != nullptr ? *clock : Clock::get_default(), std::move(target),
          message, std::move(reply_to), interval, count)) {
  if (!state_->valid) {
    return;
  }
  const std::scoped_lock guard(state_->lock);
  State::schedule_next(state_, state_->clock.now());
}

MessageRunner::~MessageRunner() {
  const std::scoped_lock guard(state_->lock);
  if (state_->timer != 0) {
    state_->clock.cancel(state_->timer);
  }
  state_->count = 0;
}

std::expected<void, Error> MessageRunner::init_check() const {
  if (!state_->valid) {
    return failure(ErrorCode::invalid_argument,
                   "bad interval, count or target");
  }
  return {};
}

std::expected<void, Error> MessageRunner::set_interval(Clock::Time interval) {
  if (!state_->valid) {
    return init_check();
  }
  if (interval <= Clock::Time::zero()) {
    return failure(ErrorCode::invalid_argument,
                   "the interval must be positive");
  }
  const std::scoped_lock guard(state_->lock);
  state_->interval = interval;
  if (state_->timer != 0) {
    state_->clock.cancel(state_->timer);
    State::schedule_next(state_, state_->clock.now());
  }
  return {};
}

std::expected<void, Error> MessageRunner::set_count(std::int32_t count) {
  if (!state_->valid) {
    return init_check();
  }
  if (count < -1) {
    return failure(ErrorCode::invalid_argument, "the count must be -1 or more");
  }
  const std::scoped_lock guard(state_->lock);
  state_->count = count;
  if (count == 0 && state_->timer != 0) {
    state_->clock.cancel(state_->timer);
    state_->timer = 0;
  } else if (count != 0 && state_->timer == 0) {
    State::schedule_next(state_, state_->clock.now());
  }
  return {};
}

Clock::Time MessageRunner::interval() const {
  const std::scoped_lock guard(state_->lock);
  return state_->interval;
}

std::int32_t MessageRunner::count() const {
  const std::scoped_lock guard(state_->lock);
  return state_->count;
}

std::expected<void, Error> MessageRunner::start_sending(Messenger target,
                                                        const Message& message,
                                                        Clock::Time interval,
                                                        std::int32_t count,
                                                        Clock* clock) {
  if (count < 1) {
    return failure(ErrorCode::invalid_argument,
                   "start_sending() needs a count of at least 1");
  }
  auto state = std::make_shared<State>(
      clock != nullptr ? *clock : Clock::get_default(), std::move(target),
      message, Messenger(), interval, count);
  if (!state->valid) {
    return failure(ErrorCode::invalid_argument, "bad interval or target");
  }
  state->detached = true;
  const std::scoped_lock guard(state->lock);
  State::schedule_next(state, state->clock.now());
  return {};
}

}  // namespace ngui
