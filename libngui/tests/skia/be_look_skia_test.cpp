/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/interface_defs.hpp>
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

// The states of the BeOS look that the gallery leaves out, without labels,
// on a panel of 240 × 200: a disabled default button, a button with a
// pop-up arrow and a raised border; check boxes pressed (off and on), radio
// buttons focused (off and on) and a focused menu field; a horizontal scroll
// bar with the keyboard focus, its left arrow pressed and a thumb with
// dots, and disabled hash marks under a disabled slider bar; vertical
// scroll bars with lines and dots, a vertical slider with hash marks on
// both sides and a triangle thumb, splitters with borders (one pressed) and
// tabs at the bottom whose first tab is not selected.
gfx::DisplayListRef be_states() {
  const auto look = look::create_be_look();
  const look::Palette& palette = look::Palette::get_default();
  const gfx::Color panel = palette.get(look::ColorRole::panel_background);
  const gfx::Color arrow = palette.get(look::ColorRole::control_text);
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  gfx::Canvas canvas({0, 0, 240, 200});
  look::DrawContext context{.canvas = canvas,
                            .caps = caps,
                            .palette = palette,
                            .text = text,
                            .scale = 1};
  canvas.fill_rect({0, 0, 240, 200}, {.color = panel});
  using look::ControlState;
  constexpr auto horizontal = layout::Orientation::horizontal;
  constexpr auto vertical = layout::Orientation::vertical;

  gfx::Rect default_button{8, 5, 72, 35};
  const look::ControlStateFlags off =
      ControlState::default_button | ControlState::disabled;
  look->draw_button_frame(context, default_button, panel, panel, off);
  look->draw_button_background(context, default_button, panel, off);
  gfx::Rect pop_up{80, 8, 150, 32};
  look->draw_button_frame(context, pop_up, panel, panel);
  look->draw_button_with_pop_up_background(context, pop_up, panel);
  gfx::Rect raised{160, 8, 232, 32};
  look->draw_raised_border(context, raised, panel);

  float x = 8;
  for (const look::ControlStateFlags flags :
       {look::ControlStateFlags(ControlState::clicked),
        ControlState::clicked | ControlState::activated}) {
    gfx::Rect box{x, 44, x + 14, 58};
    look->draw_check_box(context, box, panel, flags);
    x += 20;
  }
  for (const look::ControlStateFlags flags :
       {look::ControlStateFlags(ControlState::focused),
        ControlState::focused | ControlState::activated}) {
    gfx::Rect radio{x, 44, x + 14, 58};
    look->draw_radio_button(context, radio, panel, flags);
    x += 20;
  }
  gfx::Rect menu_field{100, 40, 232, 62};
  look->draw_menu_field_frame(context, menu_field, panel, panel,
                              ControlState::focused);
  look->draw_menu_field_background(context, menu_field, panel, true,
                                   ControlState::focused);

  look->draw_scroll_bar_border(context, {8, 70, 120, 84}, panel,
                               ControlState::focused, horizontal);
  gfx::Rect track{22, 71, 106, 83};
  look->draw_scroll_bar_background(context, track, panel, {}, horizontal);
  gfx::Rect dots{40, 71, 80, 83};
  look->draw_scroll_bar_thumb(context, dots, panel, {}, horizontal,
                              look::KnobStyle::dots);
  look->draw_scroll_bar_button(context, {9, 71, 22, 83}, panel, arrow, {},
                               look::ArrowDirection::left, horizontal, true);
  look->draw_scroll_bar_button(context, {106, 71, 119, 83}, panel, arrow, {},
                               look::ArrowDirection::right, horizontal);

  gfx::Rect marks{130, 66, 232, 88};
  look->draw_slider_hash_marks(context, marks, panel, 6, HashMarkLocation::both,
                               ControlState::disabled, horizontal);
  look->draw_slider_bar(context, {130, 74, 232, 80}, panel,
                        palette.get(look::ColorRole::control_highlight),
                        look->slider_bar_color(palette, panel), 0.5F,
                        ControlState::disabled, horizontal);

  x = 8;
  for (const look::KnobStyle knob :
       {look::KnobStyle::lines, look::KnobStyle::dots}) {
    look->draw_scroll_bar_border(context, {x, 96, x + 14, 196}, panel, {},
                                 vertical);
    gfx::Rect column{x + 1, 110, x + 13, 182};
    look->draw_scroll_bar_background(context, column, panel, {}, vertical);
    gfx::Rect thumb{x + 1, 125, x + 13, 165};
    look->draw_scroll_bar_thumb(context, thumb, panel, {}, vertical, knob);
    look->draw_scroll_bar_button(context, {x + 1, 97, x + 13, 110}, panel,
                                 arrow, {}, look::ArrowDirection::up, vertical);
    look->draw_scroll_bar_button(context, {x + 1, 182, x + 13, 195}, panel,
                                 arrow, {}, look::ArrowDirection::down,
                                 vertical);
    x += 20;
  }

  gfx::Rect vertical_marks{52, 100, 76, 190};
  look->draw_slider_hash_marks(context, vertical_marks, panel, 5,
                               HashMarkLocation::both, {}, vertical);
  look->draw_slider_bar(context, {61, 100, 67, 190}, panel,
                        palette.get(look::ColorRole::control_highlight),
                        look->slider_bar_color(palette, panel), 0.3F, {},
                        vertical);
  gfx::Rect triangle{56, 120, 72, 136};
  look->draw_slider_triangle(context, triangle, panel, {}, vertical);

  gfx::Rect side_by_side{90, 96, 98, 160};
  look->draw_splitter(context, side_by_side, panel, horizontal);
  gfx::Rect stacked{106, 96, 232, 104};
  look->draw_splitter(context, stacked, panel, vertical, ControlState::clicked);

  return canvas.finish();
}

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
  // BeLookSkiaTest_PressedButton.be.light.skia.{1,2}x.png.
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
        {.look = "be", .scheme = "light", .backend = "skia", .scale = scale});
  }
}

TEST(BeLookSkiaTest, GalleryMatchesItsSnapshot) {
  // What is tested: The gallery of controls (look_gallery()) in the BeOS
  //   look rendered by Skia at scale 1 and 2 against
  //   BeLookSkiaTest_Gallery.be.light.skia.{1,2}x.png.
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
                                   .scheme = "light",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::anti_aliased()});
  }
}

TEST(BeLookSkiaTest, StatesMatchTheirSnapshot) {
  // What is tested: The states of the BeOS look that the gallery leaves
  //   out (be_states()), rendered by Skia at scale 1 and 2 against
  //   BeLookSkiaTest_States.be.light.skia.{1,2}x.png.
  // Success criteria: Equal within the anti-aliasing tolerance (21.2):
  //   pressed check boxes darkened, the focus rings in the keyboard
  //   navigation color, the pressed arrow sunken, the grips as Haiku draws
  //   them, the disabled marks pale.
  // Why it matters: These branches of the ported look were drawn by no
  //   snapshot; a change to them went unnoticed as long as every backend
  //   drew it alike.
  //
  // Given
  const DisplayListRef list = be_states();

  for (const float scale : {1.0F, 2.0F}) {
    // When
    SkiaBackend backend;
    const auto image = render_to_image(backend, *list, scale);

    // Then
    ASSERT_TRUE(image.has_value()) << image.error().message;
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(*image, "States",
                                  {.look = "be",
                                   .scheme = "light",
                                   .backend = "skia",
                                   .scale = scale,
                                   .tolerance = Tolerance::anti_aliased()});
  }
}

}  // namespace
