/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cstdint>
#include <string>

#include <libngui/Message.hpp>

namespace ngui::platform {
class Platform;
}

namespace ngui::detail {

/*! The signature of the application of the process, empty without one;
    from any thread. */
std::string AppSignature();

/*! Whether the application is active (kAppActivated), true until it is
    told otherwise; from any thread. Floating windows (BWindowFeel::
    FloatingApp) show only while it is. */
bool AppIsActive();

/*! To a window: the application became active or inactive; it shows or
    hides its floating windows. */
inline constexpr std::uint32_t kAppActiveChanged = FourCharCode("_ACH");

/*! Makes the colors of BApplication::ColorScheme() the current palette: with
    System, the light or dark colors of the platform's choice; the current
    look's (ControlLook::Colors()) if it has its own, Haiku's otherwise. From
    any thread. */
void ApplyColorScheme();

/*! The platform of the running application for the length of a call, from
    any thread: platform::Current() held. While a PlatformUse holds it, the
    end of BApplication::Run() waits (running the work queued for the main
    thread meanwhile), so the platform stays. nullptr without a running
    application and once Run() is ending: the call then does nothing.
    Only for the call; never kept. */
class PlatformUse {
 public:
  PlatformUse();
  ~PlatformUse();

  PlatformUse(const PlatformUse&) = delete;
  PlatformUse& operator=(const PlatformUse&) = delete;

  platform::Platform* Get() const;

 private:
  platform::Platform* fPlatform;
};

}  // namespace ngui::detail
