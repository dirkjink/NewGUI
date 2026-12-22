/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fixed_text_system.hpp"
#include "support/scoped_default.hpp"
#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/gfx/size.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/view.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/control.hpp>
#include <libngui/widgets/radio_button.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

namespace {

using namespace ngui;
using namespace ngui::test;

// An rgba32 bitmap of 8 × 8 pixels, transparent but for (2, 1) to (5, 4)
// in blue 200, green 100, red 50, alpha 255.
std::unique_ptr<gfx::Bitmap> make_sample() {
  auto bitmap = std::make_unique<gfx::Bitmap>(gfx::Rect{0, 0, 8, 8},
                                              gfx::ColorSpace::rgba32);
  for (std::int32_t y = 1; y <= 4; y++) {
    for (std::int32_t x = 2; x <= 5; x++) {
      const std::int32_t at = (y * bitmap->bytes_per_row()) + (x * 4);
      const std::span<std::uint8_t> pixel =
          bitmap->bits().subspan(static_cast<std::size_t>(at), 4);
      pixel[0] = 200;
      pixel[1] = 100;
      pixel[2] = 50;
      pixel[3] = 255;
    }
  }
  return bitmap;
}

// The bytes of pixel (\a x, \a y) of \a bitmap.
std::array<std::uint8_t, 4> pixel_of(const gfx::Bitmap& bitmap, std::int32_t x,
                                     std::int32_t y) {
  const std::int32_t at = (y * bitmap.bytes_per_row()) + (x * 4);
  const std::span<const std::uint8_t> pixel =
      bitmap.bits().subspan(static_cast<std::size_t>(at), 4);
  return {pixel[0], pixel[1], pixel[2], pixel[3]};
}

// A control that draws nothing, to set icons on.
class PlainControl : public widgets::Control {
 public:
  PlainControl()
      : widgets::Control(gfx::Rect{0, 0, 20, 20}, "plain", "", nullptr,
                         follow_left_top, ViewFlag::will_draw) {}
};

TEST(ControlIconTest, IconsAreMadeAsInHaiku) {
  // What is tested: set_icon() of a control with an 8 × 8 rgba32 bitmap,
  // transparent but for a 4 × 4 square at (2, 1): plain; trimmed; trimmed
  // keeping the aspect; with active, partially active and disabled
  // bitmaps; then nullptr. An rgb32 bitmap; an invalid one; a fully
  // transparent one trimmed; set_icon_bitmap() of one bitmap.
  // Success criteria: Plain: the inactive bitmap is a copy, nothing else
  // is made. Trimmed: 4 × 4, the square; keeping the aspect: cut by the
  // smallest margin (1) on every side, 6 × 6. The active bitmap is 0.8 as
  // bright with the same alpha; the disabled one is Haiku's pale gray
  // (gray of 10 % blue, 60 % green, 30 % red, 30 % of the contrast) with
  // 30 % of the alpha; the partially active ones copy the active ones.
  // nullptr removes the icon. rgb32 becomes rgba32, opaque. An invalid
  // bitmap and nothing to trim are invalid_argument and keep the icon.
  // set_icon_bitmap() sets just that bitmap.
  // Why it matters: Haiku's buttons, check boxes and radio buttons show
  // icons made this way (BIcon).
  //
  // Given
  PlainControl control;
  const std::unique_ptr<gfx::Bitmap> sample = make_sample();
  const gfx::Bitmap opaque({0, 0, 3, 2}, gfx::ColorSpace::rgb32);
  const gfx::Bitmap empty({0, 0, 4, 4}, gfx::ColorSpace::rgba32);
  const gfx::Bitmap invalid({0, 0, -1, -1}, gfx::ColorSpace::rgba32);

  // When
  ASSERT_TRUE(control.set_icon(sample.get()).has_value());
  const bool plain_copy =
      control.icon_bitmap(IconState::inactive) != nullptr &&
      control.icon_bitmap(IconState::inactive) != sample.get() &&
      control.icon_bitmap(IconState::inactive)->bounds() == sample->bounds();
  const bool plain_only =
      control.icon_bitmap(IconState::active) == nullptr &&
      control.icon_bitmap(IconState::inactive, true) == nullptr;
  ASSERT_TRUE(control.set_icon(sample.get(), IconFlag::trim).has_value());
  const gfx::Rect trimmed = control.icon_bitmap(IconState::inactive)->bounds();
  const auto trimmed_corner =
      pixel_of(*control.icon_bitmap(IconState::inactive), 0, 0);
  ASSERT_TRUE(
      control.set_icon(sample.get(), IconFlag::trim_keep_aspect).has_value());
  const gfx::Rect kept = control.icon_bitmap(IconState::inactive)->bounds();
  ASSERT_TRUE(
      control
          .set_icon(sample.get(), IconFlag::create_active |
                                      IconFlag::create_partially_active |
                                      IconFlag::create_disabled)
          .has_value());
  const auto active = pixel_of(*control.icon_bitmap(IconState::active), 2, 1);
  const auto disabled =
      pixel_of(*control.icon_bitmap(IconState::inactive, true), 2, 1);
  const auto disabled_active =
      pixel_of(*control.icon_bitmap(IconState::active, true), 2, 1);
  const auto partial =
      pixel_of(*control.icon_bitmap(IconState::partially_active), 2, 1);
  const auto partial_disabled =
      pixel_of(*control.icon_bitmap(IconState::partially_active, true), 2, 1);
  const auto clear = pixel_of(*control.icon_bitmap(IconState::active), 0, 0);
  ASSERT_TRUE(control.set_icon(nullptr).has_value());
  const bool removed = control.icon_bitmap(IconState::inactive) == nullptr;
  ASSERT_TRUE(control.set_icon(&opaque).has_value());
  const gfx::Bitmap* converted = control.icon_bitmap(IconState::inactive);
  const auto invalid_result = control.set_icon(&invalid);
  const auto empty_result = control.set_icon(&empty, IconFlag::trim);
  const bool kept2 = control.icon_bitmap(IconState::inactive) == converted;
  ASSERT_TRUE(control.set_icon_bitmap(sample.get(), IconState::active, true)
                  .has_value());

  // Then
  EXPECT_TRUE(plain_copy);
  EXPECT_TRUE(plain_only);
  EXPECT_EQ(trimmed, (gfx::Rect{0, 0, 4, 4}));
  EXPECT_EQ(trimmed_corner, (std::array<std::uint8_t, 4>{200, 100, 50, 255}));
  EXPECT_EQ(kept, (gfx::Rect{0, 0, 6, 6}));
  EXPECT_EQ(active, (std::array<std::uint8_t, 4>{160, 80, 40, 255}));
  // gray (200 * 10 + 100 * 60 + 50 * 30) / 100 = 95; 95 + (c - 95) * 0.3
  EXPECT_EQ(disabled, (std::array<std::uint8_t, 4>{126, 96, 81, 76}));
  EXPECT_EQ(disabled_active, (std::array<std::uint8_t, 4>{100, 76, 64, 76}));
  EXPECT_EQ(partial, active);
  EXPECT_EQ(partial_disabled, disabled_active);
  EXPECT_EQ(clear[3], 0);
  EXPECT_TRUE(removed);
  ASSERT_NE(converted, nullptr);
  EXPECT_EQ(converted->color_space(), gfx::ColorSpace::rgba32);
  EXPECT_EQ(pixel_of(*converted, 0, 0)[3], 255);
  ASSERT_FALSE(invalid_result.has_value());
  EXPECT_EQ(invalid_result.error().code, ErrorCode::invalid_argument);
  ASSERT_FALSE(empty_result.has_value());
  EXPECT_EQ(empty_result.error().code, ErrorCode::invalid_argument);
  EXPECT_TRUE(kept2);
  ASSERT_NE(control.icon_bitmap(IconState::active, true), nullptr);
  EXPECT_EQ(control.icon_bitmap(IconState::active, true)->bounds(),
            sample->bounds());
}

TEST(ControlIconTest, BitmapsAwayFromTheOriginKeepTheirLastColumn) {
  // What is tested: set_icon() with a trimmed and an active icon of an
  // rgba32 bitmap with bounds {4048.1877, 0, 4219.6436, 10} (172 × 10
  // pixels; bounds().width() is 171.99976 in float), transparent but for
  // its last column, x 171, in blue 200, green 100, red 50.
  // Success criteria: Trimming finds the last column (1 × 10 pixels, its
  // color); the active bitmap has it 0.8 as bright.
  // Why it matters: The width truncated from bounds().width() left out
  // the last column: the icon was "fully transparent", or lost a pixel.
  //
  // Given
  PlainControl control;
  gfx::Bitmap bitmap({4048.1877F, 0, 4219.6436F, 10}, gfx::ColorSpace::rgba32);
  ASSERT_EQ(bitmap.pixel_width(), 172);
  for (std::int32_t y = 0; y < 10; y++) {
    const std::int32_t at = (y * bitmap.bytes_per_row()) + (171 * 4);
    const std::span<std::uint8_t> pixel =
        bitmap.bits().subspan(static_cast<std::size_t>(at), 4);
    pixel[0] = 200;
    pixel[1] = 100;
    pixel[2] = 50;
    pixel[3] = 255;
  }

  // When
  const auto trimmed_result = control.set_icon(&bitmap, IconFlag::trim);
  const gfx::Bitmap* trimmed = control.icon_bitmap(IconState::inactive);
  const gfx::Rect trimmed_bounds =
      trimmed != nullptr ? trimmed->bounds() : gfx::Rect{0, 0, 0, 0};
  const auto trimmed_pixel = trimmed != nullptr ? pixel_of(*trimmed, 0, 9)
                                                : std::array<std::uint8_t, 4>{};
  const auto active_result = control.set_icon(&bitmap, IconFlag::create_active);
  const gfx::Bitmap* active = control.icon_bitmap(IconState::active);

  // Then
  ASSERT_TRUE(trimmed_result.has_value()) << trimmed_result.error().message;
  EXPECT_EQ(trimmed_bounds, (gfx::Rect{0, 0, 1, 10}));
  EXPECT_EQ(trimmed_pixel, (std::array<std::uint8_t, 4>{200, 100, 50, 255}));
  ASSERT_TRUE(active_result.has_value());
  ASSERT_NE(active, nullptr);
  EXPECT_EQ(pixel_of(*active, 171, 9),
            (std::array<std::uint8_t, 4>{160, 80, 40, 255}));
}

TEST(ControlIconTest, ButtonsAndBoxesMakeRoomForTheirIcon) {
  // What is tested: A button labeled "Process everything" (wider than
  // Haiku's minimum width of buttons), a check box and a radio button "OK"
  // (fixed text system): their preferred sizes, then with an 8 × 8 icon,
  // and which bitmaps their set_icon() makes.
  // Success criteria: Each becomes wider by the icon's width and the
  // look's label spacing (Haiku's sizes); the button makes an active and
  // disabled bitmaps, the boxes disabled ones only; the heights do not
  // shrink.
  // Why it matters: A control with an icon must not cut off its label.
  //
  // Given
  FixedTextSystem text;
  const ScopedDefault<text::TextSystem> scoped_text(&text);
  const std::unique_ptr<gfx::Bitmap> icon = make_sample();
  widgets::Button button({0, 0, 80, 30}, "button", "Process everything",
                         nullptr);
  widgets::CheckBox check({0, 0, 80, 30}, "check", "OK", nullptr);
  widgets::RadioButton radio({0, 0, 80, 30}, "radio", "OK", nullptr);
  const float spacing = button.look().default_label_spacing(text);
  std::array<gfx::Size, 3> before{};
  std::array<gfx::Size, 3> after{};
  auto controls = std::to_array<widgets::Control*>({&button, &check, &radio});

  // When
  for (std::size_t i = 0; i < 3; i++) {
    controls.at(i)->get_preferred_size(&before.at(i).w, &before.at(i).h);
  }
  for (widgets::Control* control : controls) {
    ASSERT_TRUE(control->set_icon(icon.get()).has_value());
  }
  for (std::size_t i = 0; i < 3; i++) {
    controls.at(i)->get_preferred_size(&after.at(i).w, &after.at(i).h);
  }

  // Then
  for (std::size_t i = 0; i < 3; i++) {
    EXPECT_EQ(after.at(i).w, before.at(i).w + 8 + spacing) << i;
    EXPECT_GE(after.at(i).h, before.at(i).h) << i;
  }
  EXPECT_NE(button.icon_bitmap(IconState::active), nullptr);
  EXPECT_NE(button.icon_bitmap(IconState::inactive, true), nullptr);
  EXPECT_EQ(check.icon_bitmap(IconState::active), nullptr);
  EXPECT_NE(check.icon_bitmap(IconState::inactive, true), nullptr);
  EXPECT_NE(radio.icon_bitmap(IconState::inactive, true), nullptr);
}

TEST(ControlIconTest, SingleBitmapsComeAndGo) {
  // What is tested: set_icon_bitmap() of a control without an icon with
  //   nothing; with an invalid bitmap; with the 8 × 8 sample as the active
  //   bitmap; with nothing for it again.
  // Success criteria: Nothing without an icon changes nothing; the invalid
  //   bitmap is invalid_argument and makes no icon; the sample becomes the
  //   active bitmap, a copy; taking it away leaves no bitmap at all.
  // Why it matters: Haiku's SetIconBitmap() sets the bitmaps one by one;
  //   an icon without bitmaps must not be measured or drawn.
  //
  // Given
  PlainControl control;
  const std::unique_ptr<gfx::Bitmap> sample = make_sample();
  const gfx::Bitmap invalid({0, 0, -1, -1}, gfx::ColorSpace::rgba32);

  // When
  const auto nothing =
      control.set_icon_bitmap(nullptr, IconState::inactive, false);
  const auto refused =
      control.set_icon_bitmap(&invalid, IconState::inactive, false);
  const gfx::Bitmap* after_refused =
      control.icon_bitmap(IconState::inactive, false);
  const auto set = control.set_icon_bitmap(sample.get(), IconState::active);
  const gfx::Bitmap* active = control.icon_bitmap(IconState::active);
  // read before the bitmap goes away with the next call
  const bool is_copy = active != nullptr && active != sample.get();
  const gfx::Rect active_bounds =
      active != nullptr ? active->bounds() : gfx::Rect{0, 0, -1, -1};
  const auto removed = control.set_icon_bitmap(nullptr, IconState::active);

  // Then
  EXPECT_TRUE(nothing.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(after_refused, nullptr);
  EXPECT_TRUE(set.has_value());
  EXPECT_TRUE(is_copy);
  EXPECT_EQ(active_bounds, sample->bounds());
  EXPECT_TRUE(removed.has_value());
  EXPECT_EQ(control.icon_bitmap(IconState::active), nullptr);
  EXPECT_EQ(control.icon_bitmap(IconState::inactive), nullptr);
}

TEST(ControlIconTest, AnIconStateOutsideTheEnumerationIsRefused) {
  // What is tested: set_icon_bitmap() and icon_bitmap() of a control with
  //   an icon state that is no enumerator (7, by a cast).
  // Success criteria: In a release build the bitmap is not set
  //   (invalid_argument), there is no such bitmap, and the bitmaps of the
  //   states that exist stay. In a debug build each call asserts.
  // Why it matters: The state indexed an array of three with at(), so
  //   std::out_of_range crossed the API; ADR-138 makes an enumerator
  //   outside its enumeration a programming error, asserted and ignored.
  //
  // Given
  PlainControl control;
  const std::unique_ptr<gfx::Bitmap> sample = make_sample();
  ASSERT_TRUE(
      control.set_icon_bitmap(sample.get(), IconState::active).has_value());
  // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): on purpose
  const auto no_state = static_cast<IconState>(7);

  // When / Then
#ifdef NDEBUG
  const auto refused = control.set_icon_bitmap(sample.get(), no_state);
  ASSERT_FALSE(refused.has_value());
  EXPECT_EQ(refused.error().code, ErrorCode::invalid_argument);
  EXPECT_EQ(control.icon_bitmap(no_state), nullptr);
  EXPECT_NE(control.icon_bitmap(IconState::active), nullptr);
#else
  EXPECT_DEATH((void)control.set_icon_bitmap(sample.get(), no_state),
               "icon state outside");
  EXPECT_DEATH((void)control.icon_bitmap(no_state), "icon state outside");
#endif
}

}  // namespace
