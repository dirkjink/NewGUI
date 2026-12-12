/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// The mark of the events a platform sends (input, window and drop events,
// the application's quit request): the looper that dispatches one hands it
// to the recorder (Record & Replay, specification 20.8) and takes the mark
// off, so that a copy the application sends on is not an event again.

#include <utility>

#include <libngui/message.hpp>

namespace ngui::details {

struct PlatformEventMark {
  static void set(Message& message) { message.platform_event_ = true; }

  // Whether \a message was marked; it is not any more.
  static bool take(Message& message) {
    return std::exchange(message.platform_event_, false);
  }
};

}  // namespace ngui::details
