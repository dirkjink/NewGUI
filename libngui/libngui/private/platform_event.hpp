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
// The recorder is behind PlatformEventObserver, so that messaging does not
// depend on it (ADR-152).

#include <libngui/app_defs.hpp>
#include <libngui/export.hpp>
#include <libngui/message.hpp>

#include <cstdint>
#include <utility>

namespace ngui {
class Handler;
class Looper;
class Window;
namespace gfx {
struct Rect;
}  // namespace gfx
}  // namespace ngui

namespace ngui::details {

struct PlatformEventMark {
  static void set(Message& message) { message.platform_event_ = true; }

  // Whether \a message was marked; it is not any more.
  static bool take(Message& message) {
    return std::exchange(message.platform_event_, false);
  }

  // Marks a mouse move that its looper may drop when it comes late and a
  // newer one follows it. Only the window system's moves: the test kit and a
  // replay count on every one of theirs.
  static void set_may_drop(Message& message) { message.may_drop_ = true; }
  [[nodiscard]] static bool may_drop(const Message& message) {
    return message.may_drop_;
  }
};

// Hears the events of the platform as the loopers dispatch them. Its members
// are called on the threads of the loopers, several at a time.
class PlatformEventObserver {
 public:
  PlatformEventObserver() = default;
  virtual ~PlatformEventObserver() = default;
  PlatformEventObserver(const PlatformEventObserver&) = delete;
  PlatformEventObserver& operator=(const PlatformEventObserver&) = delete;
  PlatformEventObserver(PlatformEventObserver&&) = delete;
  PlatformEventObserver& operator=(PlatformEventObserver&&) = delete;

  // \a looper dispatches the event \a message to \a target, nullptr if it
  // is gone; before the filters see the message.
  virtual void platform_event(Looper& looper, const Handler* target,
                              const Message& message) = 0;
  // \a window answers a window_state_request with its frame and scale.
  virtual void window_state(Window& window, const gfx::Rect& frame,
                            float scale) = 0;
};

// Asks a window to tell the observer its frame and scale.
inline constexpr std::uint32_t window_state_request = four_char_code("_RWS");

// The observer of the process, nullptr without one: one atomic read. A
// looper may still be calling an observer that was just replaced, so an
// observer has to live until the process ends.
[[nodiscard]] PlatformEventObserver* platform_event_observer();
LIBNGUI_EXPORT
void set_platform_event_observer(PlatformEventObserver* observer);

}  // namespace ngui::details
