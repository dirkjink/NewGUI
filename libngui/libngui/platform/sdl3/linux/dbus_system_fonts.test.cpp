// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// GNOME's interface fonts from the desktop's portal: the test is the portal
// (fake_portal.hpp) on a session bus of its own (dbus-run-session in the CI);
// skipped without one or when a real portal owns the name. And what a font's
// description means, without a bus.

#include "sdl3/fake_portal.hpp"
#include <libngui/platform/extension/platform.hpp>
#include <libngui/platform/sdl3/linux/private/font_description.hpp>
#include <libngui/platform/sdl3/private/system_fonts.hpp>

#include <gtest/gtest.h>

#include <cstdlib>

namespace {

using namespace ngui::test;
using ngui::platform::details::name_of_font_description;
using ngui::platform::details::read_system_fonts;
using ngui::platform::extension::SystemFontNames;

TEST(DbusSystemFontsTest, ADescriptionIsReadWithoutItsSize) {
  // What is tested: name_of_font_description() of descriptions as Pango writes
  //   them: with a size, a fraction, pixels, a style, a list of families,
  //   variations; a family that ends in a digit; a size alone; nothing.
  // Success criteria: The first family, with its style if it has one.
  // Why it matters: The text system looks this name up among the installed
  //   fonts; with a size left in it no font would be found.
  //
  // Given / When / Then
  EXPECT_EQ(name_of_font_description("Ubuntu Sans 11"), "Ubuntu Sans");
  EXPECT_EQ(name_of_font_description("Noto Sans Medium 10.5"),
            "Noto Sans Medium");
  EXPECT_EQ(name_of_font_description("Cantarell 14px"), "Cantarell");
  EXPECT_EQ(name_of_font_description("Inter,Cantarell 11"), "Inter");
  EXPECT_EQ(name_of_font_description("Cantarell, 11"), "Cantarell");
  EXPECT_EQ(name_of_font_description("Inter 11 @wght=450"), "Inter");
  EXPECT_EQ(name_of_font_description("Source Sans 3 11"), "Source Sans 3");
  EXPECT_EQ(name_of_font_description("  Adwaita Sans  "), "Adwaita Sans");
  EXPECT_EQ(name_of_font_description("11"), "");
  EXPECT_EQ(name_of_font_description(""), "");
}

TEST(DbusSystemFontsTest, TheDesktopsFontsAreItsSettings) {
  // What is tested: read_system_fonts() with a portal that does not know the
  //   settings, then with both, then with another interface font.
  // Success criteria: No names; then both without their size; then the new
  //   one.
  // Why it matters: The user's choice in GNOME's settings decides, and a
  //   desktop without it leaves the look its fonts.
  //
  // Given
  if (std::getenv("DBUS_SESSION_BUS_ADDRESS") == nullptr) {
    GTEST_SKIP() << "no session bus";
  }
  FakePortal portal(2);
  if (!portal.is_owner()) {
    GTEST_SKIP() << "a portal of the desktop runs";
  }

  // When
  const SystemFontNames unknown = read_system_fonts();
  portal.set_fonts("Adwaita Sans 11", "Adwaita Mono 11");
  const SystemFontNames known = read_system_fonts();
  portal.set_fonts("Ubuntu Sans 12", "Adwaita Mono 11");
  const SystemFontNames changed = read_system_fonts();

  // Then
  EXPECT_EQ(unknown, SystemFontNames{});
  EXPECT_EQ(known, (SystemFontNames{.plain = "Adwaita Sans",
                                    .fixed = "Adwaita Mono"}));
  EXPECT_EQ(changed.plain, "Ubuntu Sans");
}

}  // namespace
