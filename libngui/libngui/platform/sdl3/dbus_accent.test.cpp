/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The accent color on Linux (module G6), from the desktop's portal
// (org.freedesktop.appearance accent-color), without SDL: the test is the
// portal (fake_portal.hpp) on a session bus of its own (dbus-run-session in the
// CI); skipped without one or when a real portal owns the name.

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <optional>
#include <thread>

#include <gtest/gtest.h>

#include <libngui/gfx/color.hpp>
#include <libngui/platform/sdl_platform.hpp>

#include <libngui/platform/sdl3/private/system_accent.hpp>
#include "sdl3/fake_portal.hpp"
#include "support/scoped_environment.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;
using namespace std::chrono_literals;

// Waits until \a changes reaches \a count; false after 5 s.
bool wait_for_changes(const std::atomic<int>& changes, int count) {
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (changes < count && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(5ms);
  }
  return changes >= count;
}

TEST(DbusAccentTest, ThePortalsAccentColorIsHeard) {
  // What is tested: The portal says GNOME's blue accent (53, 132, 228 as
  // doubles); NewGUI asks it (create_system_accent()); the user picks green
  // (46, 194, 126), then none (components outside 0 to 1), each a
  // SettingChanged.
  // Success criteria: The color is the blue one at once; after each change
  // the callback ran once more and the color is the green one, then none.
  // Why it matters: SDL does not report the accent color; this is how
  // NewGUI learns it on Linux and hears the user change it, in the portal's
  // own encoding.
  //
  // Given
  if (std::getenv("DBUS_SESSION_BUS_ADDRESS") == nullptr) {
    GTEST_SKIP() << "no session bus";
  }
  FakePortal portal(2, FakePortal::Rgb{53 / 255.0, 132 / 255.0, 228 / 255.0});
  if (!portal.is_owner()) {
    GTEST_SKIP() << "a portal of the desktop runs";
  }
  std::atomic<int> changes = 0;

  // When
  const std::unique_ptr<platform::details::SystemAccent> accent =
      platform::details::create_system_accent([&changes] { ++changes; });
  ASSERT_NE(accent, nullptr);
  const std::optional<gfx::Color> blue = accent->color();
  portal.set_accent(FakePortal::Rgb{46 / 255.0, 194 / 255.0, 126 / 255.0});
  const bool heard_green = wait_for_changes(changes, 1);
  const std::optional<gfx::Color> green = accent->color();
  portal.set_accent(std::nullopt);
  const bool heard_none = wait_for_changes(changes, 2);
  const std::optional<gfx::Color> none = accent->color();

  // Then
  EXPECT_EQ(blue, gfx::Color::from_rgba8(53, 132, 228, 255));
  EXPECT_TRUE(heard_green);
  EXPECT_EQ(green, gfx::Color::from_rgba8(46, 194, 126, 255));
  EXPECT_TRUE(heard_none);
  EXPECT_EQ(none, std::nullopt);
}

TEST(DbusAccentTest, AnAccentThatIsNoColorIsNone) {
  // What is tested: The portal says GNOME's blue accent; NewGUI asks it;
  // then the portal sends, each as a SettingChanged of accent-color: green,
  // a string, green, a struct of three strings, the same struct again, and
  // green.
  // Success criteria: Each string or struct makes the color none, each
  // green makes it green again; the callback runs once per change of the
  // color (5 times), not for the struct that repeats none; the color is
  // green at the end.
  // Why it matters: A portal of another desktop may send the accent in
  // another encoding; NewGUI must then keep its own accent instead of
  // reading garbage, and must not relayout for a change that changes
  // nothing.
  //
  // Given
  if (std::getenv("DBUS_SESSION_BUS_ADDRESS") == nullptr) {
    GTEST_SKIP() << "no session bus";
  }
  FakePortal portal(2, FakePortal::Rgb{53 / 255.0, 132 / 255.0, 228 / 255.0});
  if (!portal.is_owner()) {
    GTEST_SKIP() << "a portal of the desktop runs";
  }
  std::atomic<int> changes = 0;
  const FakePortal::Rgb green_rgb{46 / 255.0, 194 / 255.0, 126 / 255.0};
  const gfx::Color green = gfx::Color::from_rgba8(46, 194, 126, 255);

  // When
  const std::unique_ptr<platform::details::SystemAccent> accent =
      platform::details::create_system_accent([&changes] { ++changes; });
  ASSERT_NE(accent, nullptr);
  portal.set_accent(green_rgb);
  const bool heard_green = wait_for_changes(changes, 1);
  portal.send_malformed_accent(false);
  const bool heard_string = wait_for_changes(changes, 2);
  const std::optional<gfx::Color> after_string = accent->color();
  portal.set_accent(green_rgb);
  const bool heard_green_again = wait_for_changes(changes, 3);
  portal.send_malformed_accent(true);
  portal.send_malformed_accent(true);
  portal.set_accent(green_rgb);
  // in order: had the repeated struct called back, the fifth call would
  // come before the last green
  const bool heard_last = wait_for_changes(changes, 5);
  const std::optional<gfx::Color> last = accent->color();

  // Then
  EXPECT_TRUE(heard_green);
  EXPECT_TRUE(heard_string);
  EXPECT_EQ(after_string, std::nullopt);
  EXPECT_TRUE(heard_green_again);
  EXPECT_TRUE(heard_last);
  EXPECT_EQ(changes, 5);
  EXPECT_EQ(last, green);
}

TEST(DbusAccentTest, ADesktopWithoutAnAccentColorHasNone) {
  // What is tested: The portal knows no accent color (not_found, as desktops
  // before GNOME 47 answer); NewGUI asks it; the user switches to dark (a
  // SettingChanged of another key).
  // Success criteria: The color is none; the callback never runs.
  // Why it matters: Without an accent color NewGUI keeps Haiku's own; a
  // change of light or dark is SDL's to report, not the accent's.
  //
  // Given
  if (std::getenv("DBUS_SESSION_BUS_ADDRESS") == nullptr) {
    GTEST_SKIP() << "no session bus";
  }
  FakePortal portal(2);
  if (!portal.is_owner()) {
    GTEST_SKIP() << "a portal of the desktop runs";
  }
  std::atomic<int> changes = 0;

  // When
  const std::unique_ptr<platform::details::SystemAccent> accent =
      platform::details::create_system_accent([&changes] { ++changes; });
  ASSERT_NE(accent, nullptr);
  portal.switch_scheme(1);
  std::this_thread::sleep_for(200ms);

  // Then
  EXPECT_EQ(accent->color(), std::nullopt);
  EXPECT_EQ(changes, 0);
}

TEST(DbusAccentTest, AThreadAskingForTheAccentDoesNotWaitForAnother) {
  // What is tested: The portal says GNOME's blue accent but leaves the
  // first Read of it unanswered, as a hanging portal would (the call times
  // out after 1 s); a thread asks the SDL platform for the accent color
  // (accent_color()), the first ask of the process; while its Read hangs,
  // the test thread asks too.
  // Success criteria: The test thread's ask returns the blue accent, from
  // a Read of its own, without waiting for the other thread; afterwards
  // the platform keeps the blue accent.
  // Why it matters: The first ask held the platform's lock while it made
  // the accent; on macOS it waits for the main thread there, and a main
  // thread asking at the same time waited for that lock: a permanent hang
  // of the application (finding 10 of the defect analysis of 2026-12-06).
  // On Linux the main thread waited out the other thread's D-Bus calls.
  //
  // Given
  if (std::getenv("DBUS_SESSION_BUS_ADDRESS") == nullptr) {
    GTEST_SKIP() << "no session bus";
  }
  FakePortal portal(2, FakePortal::Rgb{53 / 255.0, 132 / 255.0, 228 / 255.0});
  if (!portal.is_owner()) {
    GTEST_SKIP() << "a portal of the desktop runs";
  }
  portal.ignore_accent_reads(1);
  const ScopedEnvironment driver("SDL_VIDEODRIVER", "offscreen");
  auto created = platform::SdlPlatform::create();
  ASSERT_TRUE(created.has_value());
  const platform::SdlPlatform& platform = **created;
  const gfx::Color blue = gfx::Color::from_rgba8(53, 132, 228, 255);

  // When
  std::thread first([&platform] { (void)platform.accent_color(); });
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (portal.accent_reads() < 1 &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(5ms);
  }
  const bool first_asked = portal.accent_reads() >= 1;
  const std::optional<gfx::Color> asked = platform.accent_color();
  first.join();
  const std::optional<gfx::Color> kept = platform.accent_color();

  // Then
  ASSERT_TRUE(first_asked);
  EXPECT_EQ(asked, blue);
  EXPECT_EQ(kept, blue);
}

}  // namespace
