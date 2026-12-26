// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// GNOME's setting for interface sounds, from the desktop's portal: the test is
// the portal (fake_portal.hpp) on a session bus of its own (dbus-run-session in
// the CI); skipped without one or when a real portal owns the name.

#include "sdl3/fake_portal.hpp"
#include <libngui/platform/sdl3/private/system_sound_setting.hpp>

#include <gtest/gtest.h>

#include <cstdlib>
#include <memory>

namespace {

using namespace ngui::test;

TEST(DbusSoundSettingTest, TheUsersChoiceCountsAtOnce) {
  // What is tested: is_on() with a portal that does not know the setting, then
  //   with the setting off, on and off again.
  // Success criteria: On without the setting; afterwards what the user chose.
  // Why it matters: Who switched the interface sounds of the desktop off
  //   hears none from NewGUI, from the next sound on; a desktop without the
  //   setting has sounds (ADR-163).
  //
  // Given
  if (std::getenv("DBUS_SESSION_BUS_ADDRESS") == nullptr) {
    GTEST_SKIP() << "no session bus";
  }
  FakePortal portal(2);
  if (!portal.is_owner()) {
    GTEST_SKIP() << "a portal of the desktop runs";
  }
  const std::unique_ptr<ngui::platform::details::SystemSoundSetting> setting =
      ngui::platform::details::create_system_sound_setting();
  ASSERT_NE(setting, nullptr);

  // When
  const bool unknown = setting->is_on();
  portal.set_event_sounds(false);
  const bool off = setting->is_on();
  portal.set_event_sounds(true);
  const bool on = setting->is_on();
  portal.set_event_sounds(false);
  const bool off_again = setting->is_on();

  // Then
  EXPECT_TRUE(unknown);
  EXPECT_FALSE(off);
  EXPECT_TRUE(on);
  EXPECT_FALSE(off_again);
}

}  // namespace
