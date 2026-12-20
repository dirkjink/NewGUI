/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/cursor.hpp>

#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/private/cursor_state.hpp>
#include <libngui/standard_cursor.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>

namespace {

using namespace ngui;

TEST(CursorStateTest, TheViewCursorWinsAndHidingCounts) {
  // What is tested: A CursorState without a platform: the application
  // cursor alone, then a view cursor, then none again; hide() twice,
  // show() three times; obscure(), then mouse_moved() twice.
  // Success criteria: shown() is the view cursor while there is one, the
  // application cursor otherwise; the cursor is visible only after as
  // many show() as hide() (a third show() does not count ahead), not while
  // obscured, and again after the mouse moved.
  // Why it matters: Haiku's ServerApp shows the cursor of the view under
  // the mouse over the application's and counts HideCursor() calls; an
  // obscured cursor (while typing) comes back with the mouse.
  //
  // Given
  details::CursorState state;
  const platform::extension::CursorSpec app =
      Cursor(StandardCursor::i_beam).shape();
  const platform::extension::CursorSpec view =
      Cursor(StandardCursor::cross_hair).shape();

  // When
  state.set_app_cursor(app);
  const platform::extension::CursorSpec app_only = state.shown();
  state.set_view_cursor(view);
  const platform::extension::CursorSpec with_view = state.shown();
  state.set_view_cursor(std::nullopt);
  const platform::extension::CursorSpec without_view = state.shown();
  state.hide();
  state.hide();
  state.show();
  const bool after_one_show = state.is_visible();
  state.show();
  state.show();
  const bool after_two_shows = state.is_visible();
  state.obscure();
  const bool obscured = state.is_visible();
  state.mouse_moved();
  state.mouse_moved();
  const bool moved = state.is_visible();

  // Then
  EXPECT_EQ(app_only, app);
  EXPECT_EQ(with_view, view);
  EXPECT_EQ(without_view, app);
  EXPECT_FALSE(after_one_show);
  EXPECT_TRUE(after_two_shows);
  EXPECT_FALSE(state.is_hidden());
  EXPECT_FALSE(obscured);
  EXPECT_TRUE(moved);
}

TEST(CursorStateTest, BadHotSpotsAndR5DataOutOfRangeAreHandled) {
  // What is tested: A cursor of a 3 × 3 bitmap with the hot spot (NaN,
  // infinity); R5 cursor data with the size 8, the hot spot y 16 and the
  // hot spot x 16; a valid cursor compared with an invalid one.
  // Success criteria: The hot spot becomes (0, 0); the three R5 data fail
  // init_check(); a valid cursor is not equal to an invalid one.
  // Why it matters: Hot spots and R5 data come from programs and files; a
  // NaN or a hot spot outside the 16 × 16 image must not reach the
  // platform, which would place the cursor anywhere.
  //
  // Given
  const gfx::Bitmap bitmap({0, 0, 3, 3}, gfx::ColorSpace::rgba32);
  std::array<std::uint8_t, 68> tiny{};
  tiny[0] = 8;
  tiny[1] = 1;
  std::array<std::uint8_t, 68> low{};
  low[0] = 16;
  low[1] = 1;
  low[2] = 16;
  std::array<std::uint8_t, 68> right{};
  right[0] = 16;
  right[1] = 1;
  right[3] = 16;

  // When
  const Cursor cursor(bitmap, {std::numeric_limits<float>::quiet_NaN(),
                               std::numeric_limits<float>::infinity()});
  const Cursor from_tiny{std::as_bytes(std::span(tiny))};
  const Cursor from_low{std::as_bytes(std::span(low))};
  const Cursor from_right{std::as_bytes(std::span(right))};

  // Then
  ASSERT_TRUE(cursor.init_check().has_value());
  EXPECT_EQ(cursor.shape().image->hotspot, (gfx::Point{0, 0}));
  EXPECT_FALSE(from_tiny.init_check().has_value());
  EXPECT_FALSE(from_low.init_check().has_value());
  EXPECT_FALSE(from_right.init_check().has_value());
  EXPECT_FALSE(cursor == from_tiny);
}

TEST(CursorStateTest, ImageCursorsCompareByTheirPixels) {
  // What is tested: The CursorSpecs of two cursors made from the same
  // 2 × 2 bitmap, of a copy of one, of a cursor from another bitmap and of
  // a system cursor, compared.
  // Success criteria: Cursors of equal pixels are equal although their
  // images are separate; a copy equals its original; other pixels and a
  // system cursor are not equal to an image cursor, either way round.
  // Why it matters: The cursor state shows a cursor on the platform only
  // when it changes; image cursors made anew for each view must not be
  // set again and again, and a different one must not be skipped.
  //
  // Given
  gfx::Bitmap bitmap({0, 0, 2, 2}, gfx::ColorSpace::rgba32);
  bitmap.bits()[3] = 255;
  gfx::Bitmap other({0, 0, 2, 2}, gfx::ColorSpace::rgba32);
  other.bits()[7] = 255;

  // When
  const platform::extension::CursorSpec first = Cursor(bitmap, {0, 0}).shape();
  const platform::extension::CursorSpec second = Cursor(bitmap, {0, 0}).shape();
  // The copy is under test.
  // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
  const platform::extension::CursorSpec copy = first;
  const platform::extension::CursorSpec different =
      Cursor(other, {0, 0}).shape();
  const platform::extension::CursorSpec system =
      Cursor(StandardCursor::system_default).shape();

  // Then
  EXPECT_NE(first.image, second.image);
  EXPECT_EQ(first, second);
  EXPECT_EQ(first, copy);
  EXPECT_FALSE(first == different);
  EXPECT_FALSE(first == system);
  EXPECT_FALSE(system == first);
}

}  // namespace
