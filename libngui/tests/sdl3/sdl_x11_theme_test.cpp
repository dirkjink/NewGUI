/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The system's colors on Linux (module G6): SDL reads light or dark from
// the desktop's portal (org.freedesktop.portal.Settings, namespace
// org.freedesktop.appearance, key color-scheme), NewGUI the accent color
// (key accent-color); both hear their change (SettingChanged). The test is
// the portal (fake_portal.hpp), on a session bus of its own; SDL's X11 driver
// needs an X server (Xvfb in the CI). Without either, or when a real portal
// owns the name, the tests are skipped.

#include <chrono>
#include <cstdlib>
#include <optional>
#include <thread>

#include <gtest/gtest.h>

#include <libngui/application.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/platform/extension/platform.hpp>

#include "fake_portal.hpp"
#include "running_app.hpp"
#include "support/scoped_environment.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// Waits until the application's colors are \a palette; false after 5 s.
bool wait_for_colors(const look::Palette& palette) {
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (look::Palette::current() != palette &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(10ms);
  }
  return look::Palette::current() == palette;
}

TEST(SdlX11ThemeTest, TheColorsFollowTheDesktop) {
  // What is tested: The desktop's portal says dark (color-scheme 1); an
  // application on SDL's X11 driver with the colors of the system's
  // choice (ColorScheme::system); then the user switches the desktop to
  // light (SettingChanged with 2).
  // Success criteria: The platform reports Dark and the application shows
  // Haiku's dark colors (the portal has no accent color); after the switch
  // it reports Light and shows the light ones, without being restarted.
  // Skipped without an X server or a session bus, or when a real portal
  // runs.
  // Why it matters: By default NewGUI follows the user's light or dark
  // choice, also while it runs (as decided for this block); on Linux the
  // desktop tells it through its portal.
  //
  // Given
  if (std::getenv("DBUS_SESSION_BUS_ADDRESS") == nullptr ||
      std::getenv("DISPLAY") == nullptr) {
    GTEST_SKIP() << "no session bus or no X server";
  }
  FakePortal portal(1);
  if (!portal.is_owner()) {
    GTEST_SKIP() << "a portal of the desktop runs";
  }
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  Application::set_color_scheme(ColorScheme::system);

  // When
  const RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
  const bool dark = wait_for_colors(look::Palette::dark());
  const platform::extension::SystemColorScheme reported_dark =
      app.platform()->color_scheme();
  portal.switch_scheme(2);
  const bool light = wait_for_colors(look::Palette::get_default());
  const platform::extension::SystemColorScheme reported_light =
      app.platform()->color_scheme();

  // Then
  EXPECT_TRUE(dark);
  EXPECT_EQ(reported_dark, platform::extension::SystemColorScheme::dark);
  EXPECT_TRUE(light);
  EXPECT_EQ(reported_light, platform::extension::SystemColorScheme::light);
}

TEST(SdlX11ThemeTest, TheAccentColorFollowsTheDesktop) {
  // What is tested: The desktop's portal says dark with GNOME's blue accent
  // (53, 132, 228); an application on SDL's X11 driver with the colors of
  // the system's choice; then the user picks GNOME's green (46, 194, 126),
  // then no accent color (SettingChanged of accent-color).
  // Success criteria: The application shows Haiku's dark colors with the
  // blue accent (Palette::with_accent()), then with the green one, then
  // without one, without being restarted. Skipped as above.
  // Why it matters: Following the system includes its accent color as the
  // color of focus and selection, also when the user changes it (as decided
  // for this block); SDL does not report it, NewGUI asks the portal itself.
  //
  // Given
  if (std::getenv("DBUS_SESSION_BUS_ADDRESS") == nullptr ||
      std::getenv("DISPLAY") == nullptr) {
    GTEST_SKIP() << "no session bus or no X server";
  }
  FakePortal portal(1, FakePortal::Rgb{53 / 255.0, 132 / 255.0, 228 / 255.0});
  if (!portal.is_owner()) {
    GTEST_SKIP() << "a portal of the desktop runs";
  }
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "x11");
  Application::set_color_scheme(ColorScheme::system);
  const gfx::Color blue = gfx::Color::from_rgba8(53, 132, 228, 255);
  const gfx::Color green = gfx::Color::from_rgba8(46, 194, 126, 255);

  // When
  const RunningApp app;
  if (app.platform() == nullptr) {
    GTEST_SKIP() << "no X11 video";
  }
  const bool with_blue =
      wait_for_colors(look::Palette::dark().with_accent(blue));
  portal.set_accent(FakePortal::Rgb{46 / 255.0, 194 / 255.0, 126 / 255.0});
  const bool with_green =
      wait_for_colors(look::Palette::dark().with_accent(green));
  portal.set_accent(std::nullopt);
  const bool with_none = wait_for_colors(look::Palette::dark());

  // Then
  EXPECT_TRUE(with_blue);
  EXPECT_TRUE(with_green);
  EXPECT_TRUE(with_none);
}

}  // namespace
