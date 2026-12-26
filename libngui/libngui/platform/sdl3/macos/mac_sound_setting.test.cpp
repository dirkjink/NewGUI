// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The setting for interface sounds of macOS, in preferences of the test's own,
// not the user's, which it removes.

#include <libngui/platform/sdl3/macos/private/mac_sound_setting.hpp>

#include <gtest/gtest.h>

#include <CoreFoundation/CoreFoundation.h>

namespace {

using ngui::platform::details::is_preference_on;

TEST(MacSoundSettingTest, ZeroIsOff) {
  // What is tested: A preference that is missing, then 0, then 1.
  // Success criteria: Only 0 is off.
  // Why it matters: macOS writes 0 when the user switches "Play user interface
  //   sound effects" off, and nothing before the user touched it; NewGUI
  //   follows it (ADR-163).
  //
  // Given
  const CFStringRef key = CFSTR("ngui-test-sounds");
  const CFStringRef application = CFSTR("org.newgui.tests.sound-setting");
  const auto choose = [&](int value) {
    CFNumberRef number =
        CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &value);
    CFPreferencesSetAppValue(key, number, application);
    CFRelease(number);
    (void)CFPreferencesAppSynchronize(application);
  };

  // When
  const bool missing = is_preference_on(key, application);
  choose(0);
  const bool zero = is_preference_on(key, application);
  choose(1);
  const bool one = is_preference_on(key, application);
  CFPreferencesSetAppValue(key, nullptr, application);
  (void)CFPreferencesAppSynchronize(application);

  // Then
  EXPECT_TRUE(missing);
  EXPECT_FALSE(zero);
  EXPECT_TRUE(one);
}

}  // namespace
