/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/message.hpp>

#include <chrono>
#include <cstdint>
#include <string>

namespace ngui::platform::extension {
class Platform;
}

namespace ngui::details {

/// The signature of the application of the process, empty without one; from any
/// thread.
[[nodiscard]] std::string app_signature();

/// Whether the application is active (msg_app_activated), true until it is told
/// otherwise; from any thread. Floating windows (WindowFeel:: floating_app)
/// show only while it is.
[[nodiscard]] bool app_is_active();

/// How long the end of Application::run() waits for the looper threads, and
/// then for the platform's callers, before it names on stderr what is left
/// (ADR-004).
inline constexpr std::chrono::microseconds default_ending_patience =
    std::chrono::seconds(10);

/// Another patience for the applications that end from now on; from any
/// thread. For unit tests, which cannot wait default_ending_patience for a
/// looper that is blocked on purpose; they set it back afterwards.
/// \param patience How long to wait; not negative.
void set_ending_patience(std::chrono::microseconds patience);

/// To a window: the application became active or inactive; it shows or hides
/// its floating windows.
inline constexpr std::uint32_t app_active_changed = four_char_code("_ACH");

/// Makes the colors of Application::color_scheme() the current palette: with
/// System, the light or dark colors of the platform's choice; the current
/// look's (ControlLook::colors()) if it has its own, Haiku's otherwise. From
/// any thread; with System and a running application it asks the platform,
/// which may wait for the main thread.
void apply_color_scheme();

/// The platform of the running application for the length of a call, from any
/// thread: platform::extension::current() held. While a PlatformUse holds it,
/// the end of Application::run() waits (running the work queued for the main
/// thread meanwhile), so the platform stays. nullptr without a running
/// application and once run() is ending: the call then does nothing. Only for
/// the call; never kept.
class PlatformUse {
 public:
  PlatformUse();
  ~PlatformUse();

  PlatformUse(const PlatformUse&) = delete;
  PlatformUse& operator=(const PlatformUse&) = delete;
  PlatformUse(PlatformUse&&) = delete;
  PlatformUse& operator=(PlatformUse&&) = delete;

  [[nodiscard]] platform::extension::Platform* get() const;

 private:
  platform::extension::Platform* platform_;
};

}  // namespace ngui::details
