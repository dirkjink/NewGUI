/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/flat_look.hpp>
#include <libngui/test/image_compare.hpp>

#include <gtest/gtest.h>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/test/gtest.hpp>
#include <libngui/test/render.hpp>

#include "look/look_gallery.hpp"
#include "rendered.hpp"
#include "support/fixed_text_system.hpp"
#include "support/rendered_with.hpp"

namespace {

using namespace ngui;
using namespace ngui::gfx;
using namespace ngui::test;

TEST(FlatLookSkiaTest, TheSliderIsFilledLeftOfItsThumb) {
  // What is tested: draw_slider_bar() of the flat look with the left fill
  // color red and the right one green at the value 0.5, horizontal on
  // [10, 110) × [10, 16) and vertical on [130, 136) × [10, 110), rendered
  // by Skia.
  // Success criteria: Horizontally red left of the middle and green right
  // of it; vertically red below the middle and green above it, as in the
  // Haiku look.
  // Why it matters: The fill shows how far a slider is set; Haiku's flat
  // look swaps the two colors, the port puts them where the Haiku look
  // does (a documented deviation).
  //
  // Given
  const auto look = look::create_flat_look();
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  gfx::Canvas canvas({0, 0, 140, 120});
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = look::Palette::get_default(),
                            .text = text,
                            .scale = 1};
  const gfx::Color panel =
      look::Palette::get_default().get(look::ColorRole::panel_background);
  canvas.fill_rect({0, 0, 140, 120}, {.color = panel});
  const gfx::Color red = gfx::Color::from_rgba8(255, 0, 0, 255);
  const gfx::Color green = gfx::Color::from_rgba8(0, 255, 0, 255);

  // When
  look->draw_slider_bar(context, {10, 10, 110, 16}, panel, red, green, 0.5F, {},
                        layout::Orientation::horizontal);
  look->draw_slider_bar(context, {130, 10, 136, 110}, panel, red, green, 0.5F,
                        {}, layout::Orientation::vertical);
  const Rendered rendered(canvas.finish(), {140, 120});

  // Then
  const auto reddish = [](Rgba pixel) {
    return pixel.r > 150 && pixel.g < 100;
  };
  const auto greenish = [](Rgba pixel) {
    return pixel.g > 150 && pixel.r < 100;
  };
  EXPECT_TRUE(reddish(rendered.at(30, 13)));
  EXPECT_TRUE(greenish(rendered.at(90, 13)));
  EXPECT_TRUE(reddish(rendered.at(133, 90)));
  EXPECT_TRUE(greenish(rendered.at(133, 30)));
}

TEST(FlatLookSkiaTest, GalleryMatchesItsSnapshot) {
  // What is tested: The gallery of controls (test::look_gallery()) in the
  // flat look rendered by Skia at scale 1 and 2 against
  // FlatLookSkiaTest_Gallery.flat.light.skia.{1,2}x.png.
  // Success criteria: Equal within the anti-aliasing tolerance (21.2):
  // buttons, menu field, scroll bar, slider and frames flatter than the
  // Haiku look's (HaikuLookSkiaTest_Gallery), check boxes and radio
  // buttons the same.
  // Why it matters: The look is a port of 2,200 lines; the reference,
  // checked by eye against Haiku's flat look, pins every control in every
  // change to the port, the Haiku look it derives from, the compatibility
  // layer or the backend.
  //
  // Given
  const gfx::DisplayListRef list = look_gallery(*look::create_flat_look());

  for (const float scale : {1.0F, 2.0F}) {
    // When
    SkiaBackend backend;
    const auto image = render_to_image(backend, *list, scale);

    // Then
    ASSERT_TRUE(image.has_value()) << image.error().message;
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, "Gallery",
                                  {.look = "flat",
                                   .scheme = "light",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::anti_aliased()});
  }
}

}  // namespace
