/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/widgets/control.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

#include <gtest/gtest.h>

#include <libngui/gfx/bitmap.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/text/text_system.hpp>
#include <libngui/widgets/button.hpp>
#include <libngui/widgets/check_box.hpp>
#include <libngui/widgets/radio_button.hpp>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;

// An rgba32 bitmap of 8 × 8 pixels, transparent but for (2, 1) to (5, 4)
// in blue 200, green 100, red 50, alpha 255.
std::unique_ptr<gfx::Bitmap> Sample() {
  auto bitmap = std::make_unique<gfx::Bitmap>(gfx::Rect{0, 0, 8, 8},
                                              gfx::ColorSpace::rgba32);
  for (int32 y = 1; y <= 4; y++) {
    for (int32 x = 2; x <= 5; x++) {
      std::uint8_t* pixel =
          bitmap->bits().data() +
          static_cast<std::ptrdiff_t>(y * bitmap->bytes_per_row()) +
          static_cast<std::ptrdiff_t>(x * 4);
      pixel[0] = 200;
      pixel[1] = 100;
      pixel[2] = 50;
      pixel[3] = 255;
    }
  }
  return bitmap;
}

// The bytes of pixel (\a x, \a y) of \a bitmap.
std::array<std::uint8_t, 4> PixelOf(const gfx::Bitmap& bitmap, int32 x,
                                    int32 y) {
  const std::uint8_t* pixel =
      bitmap.bits().data() +
      static_cast<std::ptrdiff_t>(y * bitmap.bytes_per_row()) +
      static_cast<std::ptrdiff_t>(x * 4);
  return {pixel[0], pixel[1], pixel[2], pixel[3]};
}

// A control that draws nothing, to set icons on.
class PlainControl : public BControl {
 public:
  PlainControl()
      : BControl(gfx::Rect{0, 0, 20, 20}, "plain", "", nullptr, kFollowLeftTop,
                 BViewFlag::WillDraw) {}
};

TEST(ControlIconTest, IconsAreMadeAsInHaiku) {
  // What is tested: SetIcon() of a control with an 8 × 8 rgba32 bitmap,
  // transparent but for a 4 × 4 square at (2, 1): plain; trimmed; trimmed
  // keeping the aspect; with active, partially active and disabled
  // bitmaps; then nullptr. An rgb32 bitmap; an invalid one; a fully
  // transparent one trimmed; SetIconBitmap() of one bitmap.
  // Success criteria: Plain: the inactive bitmap is a copy, nothing else
  // is made. Trimmed: 4 × 4, the square; keeping the aspect: cut by the
  // smallest margin (1) on every side, 6 × 6. The active bitmap is 0.8 as
  // bright with the same alpha; the disabled one is Haiku's pale gray
  // (gray of 10 % blue, 60 % green, 30 % red, 30 % of the contrast) with
  // 30 % of the alpha; the partially active ones copy the active ones.
  // nullptr removes the icon. rgb32 becomes rgba32, opaque. An invalid
  // bitmap and nothing to trim are InvalidArgument and keep the icon.
  // SetIconBitmap() sets just that bitmap.
  // Why it matters: Haiku's buttons, check boxes and radio buttons show
  // icons made this way (BIcon).
  //
  // Given
  PlainControl control;
  const std::unique_ptr<gfx::Bitmap> sample = Sample();
  gfx::Bitmap opaque({0, 0, 3, 2}, gfx::ColorSpace::rgb32);
  gfx::Bitmap empty({0, 0, 4, 4}, gfx::ColorSpace::rgba32);
  gfx::Bitmap invalid({0, 0, -1, -1}, gfx::ColorSpace::rgba32);

  // When
  ASSERT_TRUE(control.SetIcon(sample.get()).has_value());
  const bool plainCopy =
      control.IconBitmap(BIconState::Inactive) != nullptr &&
      control.IconBitmap(BIconState::Inactive) != sample.get() &&
      control.IconBitmap(BIconState::Inactive)->bounds() == sample->bounds();
  const bool plainOnly =
      control.IconBitmap(BIconState::Active) == nullptr &&
      control.IconBitmap(BIconState::Inactive, true) == nullptr;
  ASSERT_TRUE(control.SetIcon(sample.get(), BIconFlag::Trim).has_value());
  const gfx::Rect trimmed = control.IconBitmap(BIconState::Inactive)->bounds();
  const auto trimmedCorner =
      PixelOf(*control.IconBitmap(BIconState::Inactive), 0, 0);
  ASSERT_TRUE(
      control.SetIcon(sample.get(), BIconFlag::TrimKeepAspect).has_value());
  const gfx::Rect kept = control.IconBitmap(BIconState::Inactive)->bounds();
  ASSERT_TRUE(control
                  .SetIcon(sample.get(), BIconFlag::CreateActive |
                                             BIconFlag::CreatePartiallyActive |
                                             BIconFlag::CreateDisabled)
                  .has_value());
  const auto active = PixelOf(*control.IconBitmap(BIconState::Active), 2, 1);
  const auto disabled =
      PixelOf(*control.IconBitmap(BIconState::Inactive, true), 2, 1);
  const auto disabledActive =
      PixelOf(*control.IconBitmap(BIconState::Active, true), 2, 1);
  const auto partial =
      PixelOf(*control.IconBitmap(BIconState::PartiallyActive), 2, 1);
  const auto partialDisabled =
      PixelOf(*control.IconBitmap(BIconState::PartiallyActive, true), 2, 1);
  const auto clear = PixelOf(*control.IconBitmap(BIconState::Active), 0, 0);
  ASSERT_TRUE(control.SetIcon(nullptr).has_value());
  const bool removed = control.IconBitmap(BIconState::Inactive) == nullptr;
  ASSERT_TRUE(control.SetIcon(&opaque).has_value());
  const gfx::Bitmap* converted = control.IconBitmap(BIconState::Inactive);
  const auto invalidResult = control.SetIcon(&invalid);
  const auto emptyResult = control.SetIcon(&empty, BIconFlag::Trim);
  const bool kept2 = control.IconBitmap(BIconState::Inactive) == converted;
  ASSERT_TRUE(control.SetIconBitmap(sample.get(), BIconState::Active, true)
                  .has_value());

  // Then
  EXPECT_TRUE(plainCopy);
  EXPECT_TRUE(plainOnly);
  EXPECT_EQ(trimmed, (gfx::Rect{0, 0, 4, 4}));
  EXPECT_EQ(trimmedCorner, (std::array<std::uint8_t, 4>{200, 100, 50, 255}));
  EXPECT_EQ(kept, (gfx::Rect{0, 0, 6, 6}));
  EXPECT_EQ(active, (std::array<std::uint8_t, 4>{160, 80, 40, 255}));
  // gray (200 * 10 + 100 * 60 + 50 * 30) / 100 = 95; 95 + (c - 95) * 0.3
  EXPECT_EQ(disabled, (std::array<std::uint8_t, 4>{126, 96, 81, 76}));
  EXPECT_EQ(disabledActive, (std::array<std::uint8_t, 4>{100, 76, 64, 76}));
  EXPECT_EQ(partial, active);
  EXPECT_EQ(partialDisabled, disabledActive);
  EXPECT_EQ(clear[3], 0);
  EXPECT_TRUE(removed);
  ASSERT_NE(converted, nullptr);
  EXPECT_EQ(converted->color_space(), gfx::ColorSpace::rgba32);
  EXPECT_EQ(PixelOf(*converted, 0, 0)[3], 255);
  ASSERT_FALSE(invalidResult.has_value());
  EXPECT_EQ(invalidResult.error().code, ErrorCode::InvalidArgument);
  ASSERT_FALSE(emptyResult.has_value());
  EXPECT_EQ(emptyResult.error().code, ErrorCode::InvalidArgument);
  EXPECT_TRUE(kept2);
  ASSERT_NE(control.IconBitmap(BIconState::Active, true), nullptr);
  EXPECT_EQ(control.IconBitmap(BIconState::Active, true)->bounds(),
            sample->bounds());
}

TEST(ControlIconTest, BitmapsAwayFromTheOriginKeepTheirLastColumn) {
  // What is tested: SetIcon() with a trimmed and an active icon of an
  // rgba32 bitmap with bounds {4048.1877, 0, 4219.6436, 10} (172 × 10
  // pixels; Bounds().Width() is 171.99976 in float), transparent but for
  // its last column, x 171, in blue 200, green 100, red 50.
  // Success criteria: Trimming finds the last column (1 × 10 pixels, its
  // color); the active bitmap has it 0.8 as bright.
  // Why it matters: The width truncated from Bounds().Width() left out
  // the last column: the icon was "fully transparent", or lost a pixel.
  //
  // Given
  PlainControl control;
  gfx::Bitmap bitmap({4048.1877f, 0, 4219.6436f, 10}, gfx::ColorSpace::rgba32);
  ASSERT_EQ(bitmap.pixel_width(), 172);
  for (int32 y = 0; y < 10; y++) {
    std::uint8_t* pixel =
        bitmap.bits().data() +
        static_cast<std::ptrdiff_t>(y * bitmap.bytes_per_row()) +
        static_cast<std::ptrdiff_t>(171 * 4);
    pixel[0] = 200;
    pixel[1] = 100;
    pixel[2] = 50;
    pixel[3] = 255;
  }

  // When
  const auto trimmedResult = control.SetIcon(&bitmap, BIconFlag::Trim);
  const gfx::Bitmap* trimmed = control.IconBitmap(BIconState::Inactive);
  const gfx::Rect trimmedBounds =
      trimmed != nullptr ? trimmed->bounds() : gfx::Rect{0, 0, 0, 0};
  const auto trimmedPixel = trimmed != nullptr ? PixelOf(*trimmed, 0, 9)
                                               : std::array<std::uint8_t, 4>{};
  const auto activeResult = control.SetIcon(&bitmap, BIconFlag::CreateActive);
  const gfx::Bitmap* active = control.IconBitmap(BIconState::Active);

  // Then
  ASSERT_TRUE(trimmedResult.has_value()) << trimmedResult.error().message;
  EXPECT_EQ(trimmedBounds, (gfx::Rect{0, 0, 1, 10}));
  EXPECT_EQ(trimmedPixel, (std::array<std::uint8_t, 4>{200, 100, 50, 255}));
  ASSERT_TRUE(activeResult.has_value());
  ASSERT_NE(active, nullptr);
  EXPECT_EQ(PixelOf(*active, 171, 9),
            (std::array<std::uint8_t, 4>{160, 80, 40, 255}));
}

TEST(ControlIconTest, ButtonsAndBoxesMakeRoomForTheirIcon) {
  // What is tested: A button labeled "Process everything" (wider than
  // Haiku's minimum width of buttons), a check box and a radio button "OK"
  // (fixed text system): their preferred sizes, then with an 8 × 8 icon,
  // and which bitmaps their SetIcon() makes.
  // Success criteria: Each becomes wider by the icon's width and the
  // look's label spacing (Haiku's sizes); the button makes an active and
  // disabled bitmaps, the boxes disabled ones only; the heights do not
  // shrink.
  // Why it matters: A control with an icon must not cut off its label.
  //
  // Given
  FixedTextSystem text;
  text::TextSystem::set_default(&text);
  const std::unique_ptr<gfx::Bitmap> icon = Sample();
  BButton button({0, 0, 80, 30}, "button", "Process everything", nullptr);
  BCheckBox check({0, 0, 80, 30}, "check", "OK", nullptr);
  BRadioButton radio({0, 0, 80, 30}, "radio", "OK", nullptr);
  const float spacing = button.Look().default_label_spacing(text);
  std::array<gfx::Size, 3> before;
  std::array<gfx::Size, 3> after;
  BControl* controls[] = {&button, &check, &radio};

  // When
  for (std::size_t i = 0; i < 3; i++) {
    controls[i]->GetPreferredSize(&before[i].w, &before[i].h);
  }
  for (BControl* control : controls) {
    ASSERT_TRUE(control->SetIcon(icon.get()).has_value());
  }
  for (std::size_t i = 0; i < 3; i++) {
    controls[i]->GetPreferredSize(&after[i].w, &after[i].h);
  }
  text::TextSystem::set_default(nullptr);

  // Then
  for (std::size_t i = 0; i < 3; i++) {
    EXPECT_EQ(after[i].w, before[i].w + 8 + spacing) << i;
    EXPECT_GE(after[i].h, before[i].h) << i;
  }
  EXPECT_NE(button.IconBitmap(BIconState::Active), nullptr);
  EXPECT_NE(button.IconBitmap(BIconState::Inactive, true), nullptr);
  EXPECT_EQ(check.IconBitmap(BIconState::Active), nullptr);
  EXPECT_NE(check.IconBitmap(BIconState::Inactive, true), nullptr);
  EXPECT_NE(radio.IconBitmap(BIconState::Inactive, true), nullptr);
}

}  // namespace
