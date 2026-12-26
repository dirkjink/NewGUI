// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

// Whether the user wants interface sounds, as the system's settings say: under
// Linux GNOME's event-sounds through the desktop's portal
// (dbus_sound_setting.cpp), on Windows the sound scheme "No Sounds"
// (win_sound_setting.cpp), on macOS "Play user interface sound effects"
// (mac_sound_setting.cpp), elsewhere nothing (null_sound_setting.cpp).
// libngui/cmake/libngui-sdl3.cmake compiles one of them.

#include <memory>

namespace ngui::platform::details {

/// The system's setting; on one thread.
class SystemSoundSetting {
 public:
  SystemSoundSetting() = default;
  virtual ~SystemSoundSetting() = default;
  SystemSoundSetting(const SystemSoundSetting&) = delete;
  SystemSoundSetting& operator=(const SystemSoundSetting&) = delete;
  SystemSoundSetting(SystemSoundSetting&&) = delete;
  SystemSoundSetting& operator=(SystemSoundSetting&&) = delete;

  /// Asks the system, each time: false if the user switched the sounds off;
  /// true also where it cannot be read.
  [[nodiscard]] virtual bool is_on() = 0;
};

/// The system's setting; nullptr where there is none, as if switched on.
[[nodiscard]] std::unique_ptr<SystemSoundSetting> create_system_sound_setting();

}  // namespace ngui::platform::details
