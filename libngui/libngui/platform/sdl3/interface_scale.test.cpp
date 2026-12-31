// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

// The arithmetic between SDL's units and logical pixels (ADR-165).

#include <libngui/platform/sdl3/private/interface_scale.hpp>

#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>

#include <gtest/gtest.h>

#include <array>
#include <limits>

namespace {

using namespace ngui;
using namespace ngui::platform::details;

TEST(InterfaceScaleTest, AScreenKeepsItsOriginAndIsDividedFromThere) {
  // What is tested: to_logical() and from_logical() for a screen that begins
  // at (1920, 0) with 3840 x 2160 units at 200 %, beside one of 1920 x 1080
  // at 100 %; a point at (2920, 500) there and back.
  // Success criteria: The screen becomes {1920, 0, 3840, 1080}: it still
  // begins where the other one ends. The point becomes (2420, 250) and
  // comes back as it was.
  // Why it matters: Divided as a whole, the second screen would begin at
  // 960, inside the first one, and a position would name two places.
  //
  // Given
  const DesktopScale screen{.origin = {1920, 0}, .scale = 2};

  // When
  const gfx::Rect area = to_logical(gfx::Rect{1920, 0, 5760, 2160}, screen);
  const gfx::Point point = to_logical(gfx::Point{2920, 500}, screen);

  // Then
  EXPECT_EQ(area, (gfx::Rect{1920, 0, 3840, 1080}));
  EXPECT_EQ(point, (gfx::Point{2420, 250}));
  EXPECT_EQ(from_logical(point, screen), (gfx::Point{2920, 500}));
}

TEST(InterfaceScaleTest, TheUsersScaleDividesTheWholeDesktop) {
  // What is tested: Two screens side by side, {0, 0, 1920, 1080} at 100 % and
  // {1920, 0, 5760, 2160} at 200 %, with a user's scale of 0.5 and of 1.25;
  // a point on the second there and back.
  // Success criteria: The first ends where the second begins at both scales
  // (3840 and 1536), and the point comes back as it was.
  // Why it matters: Divided from each screen's origin, a user's scale below 1
  // would enlarge the first screen into the second.
  //
  // Given
  for (const float user : {0.5F, 1.25F}) {
    const DesktopScale first{.origin = {0, 0}, .scale = 1, .user = user};
    const DesktopScale second{.origin = {1920, 0}, .scale = 2, .user = user};

    // When
    const gfx::Rect left = to_logical(gfx::Rect{0, 0, 1920, 1080}, first);
    const gfx::Rect right = to_logical(gfx::Rect{1920, 0, 5760, 2160}, second);
    const gfx::Point back =
        from_logical(to_logical(gfx::Point{2920, 500}, second), second);

    // Then
    EXPECT_FLOAT_EQ(left.x1, 1920 / user);
    EXPECT_FLOAT_EQ(right.x0, left.x1);
    EXPECT_FLOAT_EQ(right.width(), 1920 / user);
    EXPECT_FLOAT_EQ(back.x, 2920);
    EXPECT_FLOAT_EQ(back.y, 500);
  }
}

TEST(InterfaceScaleTest, AWindowGetsBackTheSizeItAskedFor) {
  // What is tested: units_of() and logical_of() for every length from 1 to
  // 2000 at 100, 125, 150, 175 and 200 %: a length asked for, and units the
  // user gave the window, converted to a length and back.
  // Success criteria: The length asked for comes back exactly. The units of
  // the user give a length that has the same units again. Units that no
  // known length has are divided: 801 at 125 % are 640.8, but 641 for a
  // window that asked for 641. An unlimited or infinite known length is
  // passed over.
  // Why it matters: A window told 640.8 for its 641 shortens a label with
  // "…", and one whose size drifts with every conversion grows or shrinks
  // by itself.
  //
  // Given
  const std::array<float, 5> scales = {1.0F, 1.25F, 1.5F, 1.75F, 2.0F};

  // When
  int wrong = 0;
  for (const float scale : scales) {
    for (int length = 1; length <= 2000; length++) {
      const auto asked = static_cast<float>(length);
      if (logical_of(units_of(asked, scale), scale, {asked}) != asked) {
        wrong++;
      }
      if (units_of(logical_of(length, scale, {}), scale) != length) {
        wrong++;
      }
    }
  }

  // Then
  EXPECT_EQ(wrong, 0);
  EXPECT_FLOAT_EQ(logical_of(801, 1.25F, {}), 640.8F);
  EXPECT_EQ(logical_of(801, 1.25F, {300.0F, 641.0F}), 641.0F);
  EXPECT_EQ(
      logical_of(300, 1.5F, {std::numeric_limits<float>::infinity(), 1.0e30F}),
      200.0F);
}

TEST(InterfaceScaleTest, APositionBelongsToTheNearestScreen) {
  // What is tested: nearest_screen() for {0, 0, 1280, 720} and {1920, 0,
  // 3840, 1080}, screens with a gap between them: points in each, in the
  // gap near either, above the second; and without screens.
  // Success criteria: The screen with the point, else the nearer one; 0
  // without screens.
  // Why it matters: At a scale above 1 there are gaps between the screens;
  // a window placed there must still open on a screen, at that screen's
  // scale.
  //
  // Given
  const std::array<gfx::Rect, 2> screens = {gfx::Rect{0, 0, 1280, 720},
                                            gfx::Rect{1920, 0, 3840, 1080}};

  // When / Then
  EXPECT_EQ(nearest_screen(screens, {100, 100}), 0U);
  EXPECT_EQ(nearest_screen(screens, {2000, 900}), 1U);
  EXPECT_EQ(nearest_screen(screens, {1300, 100}), 0U);
  EXPECT_EQ(nearest_screen(screens, {1900, 100}), 1U);
  EXPECT_EQ(nearest_screen(screens, {2500, -50}), 1U);
  EXPECT_EQ(nearest_screen({}, {1, 1}), 0U);
}

TEST(InterfaceScaleTest, AScaleThatIsNoneCountsAsOne) {
  // What is tested: usable_factor() of 1.5, 0, -1, NaN and infinity.
  // Success criteria: 1.5 stays, the others become 1.
  // Why it matters: SDL gives 0 for a scale it cannot tell, and positions
  // are divided by it.
  //
  // When / Then
  EXPECT_EQ(usable_factor(1.5F), 1.5F);
  EXPECT_EQ(usable_factor(0.0F), 1.0F);
  EXPECT_EQ(usable_factor(-1.0F), 1.0F);
  EXPECT_EQ(usable_factor(std::numeric_limits<float>::quiet_NaN()), 1.0F);
  EXPECT_EQ(usable_factor(std::numeric_limits<float>::infinity()), 1.0F);
}

}  // namespace
