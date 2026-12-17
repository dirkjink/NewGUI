/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/look/be_look.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/palette.hpp>

#include <gtest/gtest.h>

#include <libngui/gfx/canvas.hpp>
#include <libngui/test/gtest.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/test/render.hpp>

#include "look/look_gallery.hpp"
#include "rendered.hpp"
#include "support/fixed_text_system.hpp"
#include "support/rendered_with.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;

// A button of 100 × 24 in the BeOS look, frame and background, rendered
// with Skia at scale 1 on white.
DisplayListRef button_event(look::ControlStateFlags flags) {
  const auto look = look::create_be_look();
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  gfx::Canvas canvas({0, 0, 100, 24});
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = look::Palette::get_default(),
                            .text = text,
                            .scale = 1};
  const gfx::Color panel =
      look::Palette::get_default().get(look::ColorRole::panel_background);
  gfx::Rect rect{0, 0, 100, 24};
  look->draw_button_frame(context, rect, panel, panel, flags);
  look->draw_button_background(context, rect, panel, flags);
  return canvas.finish();
}

Rgba gray(int value) { return {.r = value, .g = value, .b = value, .a = 255}; }

TEST(BeLookSkiaTest, ButtonPixelsAreHaikus) {
  // What is tested: A released BeOS button rendered by the Skia backend,
  // read pixel by pixel across its left edge and its top edge.
  // Success criteria: Exactly Haiku's bevel, without antialiasing: white
  // outside, the corner of the background ring (216), the dark border (96),
  // the light bevel (232), white, the inner shadow on the right (152 at
  // x = 97, 216 at x = 96), and the face in 231.
  // Why it matters: The 1 px lines of the line arrays must land on whole
  // pixels (rules A1 and A3) for the look to match Haiku pixel for pixel
  // (specification 21, conformance level C1).
  //
  // When
  const Rendered rendered(button_event({}), {100, 24});

  // Then
  EXPECT_EQ(rendered.at(0, 10), opaque_white);
  EXPECT_EQ(rendered.at(1, 0), gray(216));
  EXPECT_EQ(rendered.at(1, 10), gray(96));
  EXPECT_EQ(rendered.at(50, 0), gray(96));
  EXPECT_EQ(rendered.at(2, 10), gray(232));
  EXPECT_EQ(rendered.at(50, 1), gray(232));
  EXPECT_EQ(rendered.at(3, 10), gray(255));
  EXPECT_EQ(rendered.at(98, 10), gray(96));
  EXPECT_EQ(rendered.at(97, 10), gray(152));
  EXPECT_EQ(rendered.at(96, 10), gray(216));
  EXPECT_EQ(rendered.at(50, 23), gray(96));
  EXPECT_EQ(rendered.at(50, 10), gray(231));
}

TEST(BeLookSkiaTest, PressedButtonIsDarkened) {
  // What is tested: The pressed (activated) BeOS button, rendered by Skia.
  // Success criteria: The face is 152 over 231 at alpha 128, about 191;
  // the darkening reaches 3 px beyond the face, over the bevel, but not
  // the outer dark border at x = 1.
  // Why it matters: The replacement of B_OP_INVERT (specification 16) must
  // look pressed and stay inside the button.
  //
  // When
  const Rendered rendered(button_event(look::ControlState::activated),
                          {100, 24});

  // Then
  EXPECT_TRUE(near(rendered.at(50, 10), gray(191), 1))
      << ::testing::PrintToString(rendered.at(50, 10));
  EXPECT_TRUE(near(rendered.at(2, 10), gray(192), 1))
      << ::testing::PrintToString(rendered.at(2, 10));
  EXPECT_EQ(rendered.at(1, 10), gray(96));
}

TEST(BeLookSkiaTest, PressedButtonMatchesItsSnapshot) {
  // What is tested: The pressed BeOS button rendered by Skia at scale 1 and
  // 2, through render_to_image(), against the image snapshots
  // BeLookSkiaTest_PressedButton.be.skia.{1,2}x.png.
  // Success criteria: Pixel-identical to the references: the button is
  // made of axis-parallel rectangles and lines only (A1/A3), so no
  // tolerance applies (specification 21.2).
  // Why it matters: The pressed state replaces Haiku's inversion
  // (specification 16); like every reference (21.3) it is generated
  // here. It also runs the test kit end to end: rendering, PNG and
  // comparison.
  //
  // Given
  const DisplayListRef list = button_event(look::ControlState::activated);

  for (const float scale : {1.0F, 2.0F}) {
    // When
    SkiaBackend backend;
    const auto image = render_to_image(backend, *list, scale);

    // Then
    ASSERT_TRUE(image.has_value()) << image.error().message;
    EXPECT_EQ(image->width(), static_cast<int>(100 * scale));
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
        *image, "PressedButton",
        {.look = "be", .backend = "skia", .scale = scale});
  }
}

TEST(BeLookSkiaTest, GalleryMatchesItsSnapshot) {
  // What is tested: The gallery of controls (look_gallery()) in the BeOS
  //   look rendered by Skia at scale 1 and 2 against
  //   BeLookSkiaTest_Gallery.be.skia.{1,2}x.png.
  // Success criteria: Equal within the anti-aliasing tolerance (21.2):
  //   the radio buttons are circles, the check marks diagonal crosses and
  //   the scroll arrows triangles, unlike the button of the test above.
  // Why it matters: The BeOS look is the fallback look (L9); before, only
  //   its button had pixel checks and a reference, so a change to its check
  //   boxes, radio buttons, slider, scroll bar, menu field, text control or
  //   group frame went unnoticed as long as every backend drew it alike.
  //
  // Given
  const DisplayListRef list = look_gallery(*look::create_be_look());

  for (const float scale : {1.0F, 2.0F}) {
    // When
    SkiaBackend backend;
    const auto image = render_to_image(backend, *list, scale);

    // Then
    ASSERT_TRUE(image.has_value()) << image.error().message;
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, "Gallery",
                                  {.look = "be",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::anti_aliased()});
  }
}

}  // namespace
