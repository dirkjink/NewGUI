/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/look/haiku_look.hpp>

#include <cstdlib>
#include <functional>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/test/gtest.hpp>
#include <libngui/test/render.hpp>

#include "look/look_gallery.hpp"
#include "rendered.hpp"
#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;

DisplayListRef gallery() { return look_gallery(*look::create_haiku_look()); }

Rgba gray(int value) { return {.r = value, .g = value, .b = value, .a = 255}; }

TEST(HaikuLookSkiaTest, ButtonEdgesAreHaikus) {
  // What is tested: The normal button of the gallery ([8, 58) × [8, 32))
  // rendered by Skia, read across its left edge and down its face.
  // Success criteria: The frame and bevel colors of Haiku's
  // _DrawButtonFrame() at the left edge, the dark frame 140 at x = 9; the
  // face is lighter at its top than at its bottom, as Haiku's glossy
  // gradient (tints 0.49 to 0.90 of 216) makes it.
  // Why it matters: The Haiku look draws with lines and gradients
  // (conformance level C2); the lines must land on whole pixels and the
  // gradient must run the right way.
  //
  // When
  const Rendered rendered(gallery(), {240, 136});

  // Then
  EXPECT_EQ(rendered.at(9, 20), gray(140));
  const Rgba top = rendered.at(33, 11);
  const Rgba bottom = rendered.at(33, 28);
  EXPECT_GT(top.r, bottom.r);
  EXPECT_EQ(top.r, top.b);
  EXPECT_EQ(bottom.r, bottom.b);
}

TEST(HaikuLookSkiaTest, GalleryMatchesItsSnapshot) {
  // What is tested: The gallery of controls in the Haiku look rendered by
  // Skia at scale 1 and 2 against HaikuLookSkiaTest_Gallery.haiku.skia.
  // {1,2}x.png.
  // Success criteria: Equal within the anti-aliasing tolerance (21.2):
  // the look has rounded corners, circles and gradients.
  // Why it matters: The look is a port of 3,900 lines; the reference,
  // checked by eye against Haiku, pins every control in every change to
  // the port, the compatibility layer or the backend.
  //
  // Given
  const DisplayListRef list = gallery();

  for (const float scale : {1.0F, 2.0F}) {
    // When
    SkiaBackend backend;
    const auto image = render_to_image(backend, *list, scale);

    // Then
    ASSERT_TRUE(image.has_value()) << image.error().message;
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, "Gallery",
                                  {.look = "haiku",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::anti_aliased()});
  }
}

}  // namespace
