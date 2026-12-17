/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// The pictures of every look (be, haiku, flat), each in the light and the
// dark colors, rendered by Skia against their snapshots: the gallery of
// controls, the states it leaves out, and a pressed button.

#include <memory>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/look_registry.hpp>
#include <libngui/look/palette.hpp>

#include <gtest/gtest.h>

#include <libngui/test/gtest.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/test/render.hpp>

#include "look/look_gallery.hpp"
#include "support/fixed_text_system.hpp"
#include "support/look_variants.hpp"

namespace {

using namespace ngui;
using namespace ngui::test;

// A pressed button of 100 × 24 of the current look, frame and background,
// on the panel color.
gfx::DisplayListRef pressed_button() {
  const std::shared_ptr<const look::ControlLook> look =
      look::LookRegistry::default_look();
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  gfx::Canvas canvas({0, 0, 100, 24});
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = scheme_palette(),
                            .text = text,
                            .scale = 1};
  const gfx::Color panel =
      scheme_palette().get(look::ColorRole::panel_background);
  canvas.fill_rect({0, 0, 100, 24}, {.color = panel});
  gfx::Rect rect{0, 0, 100, 24};
  look->draw_button_frame(context, rect, panel, panel,
                          look::ControlState::activated);
  look->draw_button_background(context, rect, panel,
                               look::ControlState::activated);
  return canvas.finish();
}

// \a list rendered by Skia at scale 1 and 2 against the snapshot \a name of
// \a variant.
void expect_snapshots(const gfx::DisplayListRef& list, const char* name,
                      const LookVariant& variant, Tolerance tolerance) {
  for (const float scale : {1.0F, 2.0F}) {
    gfx::SkiaBackend backend;
    const auto image = render_to_image(backend, *list, scale);
    ASSERT_TRUE(image.has_value()) << image.error().message;
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, name,
                                  variant_options(variant, scale, tolerance));
  }
}

TEST(LookSkiaTest, GalleriesMatchTheirSnapshots) {
  // What is tested: The gallery of controls (look_gallery()) of each look
  //   (be, haiku, flat) in the light and the dark colors, rendered by Skia
  //   at scale 1 and 2 against LookSkiaTest_Gallery.<look>.<scheme>.skia.
  //   {1,2}x.png.
  // Success criteria: Equal within the anti-aliasing tolerance (21.2):
  //   buttons, check boxes, radio buttons, a slider, a scroll bar, a menu
  //   field, a text control and a group frame as the look draws them, on
  //   the panel color of the scheme; the radio buttons are circles and the
  //   check marks diagonal, so they are not pixel-exact.
  // Why it matters: A change to how a look draws a control, or to the
  //   colors it takes from the palette, goes unnoticed as long as every
  //   backend draws it alike; dark mode changes every color a look uses.
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);

    // When
    const gfx::DisplayListRef list =
        look_gallery(*look::LookRegistry::default_look());

    // Then
    expect_snapshots(list, "Gallery", variant, Tolerance::anti_aliased());
  }
}

TEST(LookSkiaTest, StatesMatchTheirSnapshots) {
  // What is tested: The states the gallery leaves out (look_states()) in
  //   each look (be, haiku, flat) in the light and the dark colors,
  //   rendered by Skia at scale 1 and 2 against
  //   LookSkiaTest_States.<look>.<scheme>.skia.{1,2}x.png.
  // Success criteria: Equal within the anti-aliasing tolerance (21.2):
  //   pressed check boxes, focus marks in the keyboard navigation color, a
  //   pressed scroll arrow, the scroll bar grips, disabled hash marks,
  //   splitters and a triangle thumb, as each look draws them.
  // Why it matters: These branches of the looks were drawn by no snapshot;
  //   a change to them went unnoticed as long as every backend drew it
  //   alike.
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);

    // When
    const gfx::DisplayListRef list =
        look_states(*look::LookRegistry::default_look());

    // Then
    expect_snapshots(list, "States", variant, Tolerance::anti_aliased());
  }
}

TEST(LookSkiaTest, PressedButtonsMatchTheirSnapshots) {
  // What is tested: A pressed button of 100 × 24 (frame and background,
  //   ControlState::activated) in each look (be, haiku, flat) in the light
  //   and the dark colors, rendered by Skia at scale 1 and 2 against
  //   LookSkiaTest_PressedButton.<look>.<scheme>.skia.{1,2}x.png.
  // Success criteria: Equal within the anti-aliasing tolerance (21.2): the
  //   BeOS button darkened, the Haiku and flat buttons in their pressed
  //   gradients, each on the panel color of the scheme.
  // Why it matters: The pressed state replaces Haiku's inversion
  //   (specification 16) in the BeOS look and is a state of its own in the
  //   others; every look must show it in both schemes.
  //
  // Given
  for (const LookVariant& variant : look_variants) {
    const ScopedLookVariant scoped(variant);

    // When
    const gfx::DisplayListRef list = pressed_button();

    // Then
    expect_snapshots(list, "PressedButton", variant, Tolerance::anti_aliased());
  }
}

}  // namespace
