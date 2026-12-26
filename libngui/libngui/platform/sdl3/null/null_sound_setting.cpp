// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// No setting of the system for interface sounds: Linux without D-Bus's headers
// at build time.

#include <libngui/platform/sdl3/private/system_sound_setting.hpp>

#include <memory>

namespace ngui::platform::details {

std::unique_ptr<SystemSoundSetting> create_system_sound_setting() {
  return nullptr;
}

}  // namespace ngui::platform::details
