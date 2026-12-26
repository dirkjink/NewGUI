// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// "Play user interface sound effects" of macOS: the key
// com.apple.sound.uiaudio.enabled of the user's global preferences, 0 when it
// is switched off and absent before the user touched it.

#include <CoreFoundation/CoreFoundation.h>

namespace ngui::platform::details {

/// Whether \a key of the preferences of \a application is another than 0 or
/// false; true without it. create_system_sound_setting() with the system's;
/// others for tests.
[[nodiscard]] bool is_preference_on(CFStringRef key, CFStringRef application);

}  // namespace ngui::platform::details
