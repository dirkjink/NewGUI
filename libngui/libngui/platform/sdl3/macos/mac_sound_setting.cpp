// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/platform/sdl3/macos/private/mac_sound_setting.hpp>

#include <libngui/platform/sdl3/private/system_sound_setting.hpp>

#include <memory>

namespace ngui::platform::details {

namespace {

// The program's own preferences, behind which the user's global ones follow.
class MacSoundSetting final : public SystemSoundSetting {
 public:
  bool is_on() override {
    return is_preference_on(CFSTR("com.apple.sound.uiaudio.enabled"),
                            kCFPreferencesCurrentApplication);
  }
};

}  // namespace

bool is_preference_on(CFStringRef key, CFStringRef application) {
  // what another program changed since the last question
  (void)CFPreferencesAppSynchronize(application);
  Boolean exists = 0;
  const Boolean on = CFPreferencesGetAppBooleanValue(key, application, &exists);
  return exists == 0 || on != 0;
}

std::unique_ptr<SystemSoundSetting> create_system_sound_setting() {
  return std::make_unique<MacSoundSetting>();
}

}  // namespace ngui::platform::details
