/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// What ControlLook draws for every look that does not override it (the
// switch, the color well, the overlay scroll bar, the material) and the
// colors Palette::with_accent() derives, on the edges the gallery tests do
// not reach.

#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/interface_defs.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/haiku_look.hpp>
#include <libngui/look/material.hpp>
#include <libngui/look/palette.hpp>

#include <cstddef>
#include <limits>
#include <string>

#include <gtest/gtest.h>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/dump.hpp>
#include <libngui/look/be_look.hpp>

#include "support/fixed_text_system.hpp"

namespace {

using namespace ngui;
using ngui::test::FixedTextSystem;

// A Canvas of 100 × 100 and a DrawContext over it with the fixed metrics.
class Drawing {
 public:
  Drawing()
      : canvas_({0, 0, 100, 100}),
        context_{.canvas = canvas_,
                 .caps = caps_,
                 .palette = look::Palette::get_default(),
                 .text = text_,
                 .scale = 1} {}

  look::DrawContext& context() { return context_; }

  gfx::DisplayListRef finish() { return canvas_.finish(); }

 private:
  gfx::Canvas canvas_;
  const gfx::extension::Caps caps_;
  const FixedTextSystem text_;
  look::DrawContext context_;
};

const gfx::Color panel =
    look::Palette::get_default().get(look::ColorRole::panel_background);
constexpr gfx::Color red = {1, 0, 0, 1};

TEST(LookDefaultsTest, NoRoomMeansNothingDrawn) {
  // What is tested: draw_switch() on a rectangle without height,
  // draw_color_well() on a rectangle with a NaN edge, one without width and
  // one without height, and draw_overlay_scroll_bar() fully faded out and
  // shown, in the Haiku look (which keeps ControlLook's versions).
  // Success criteria: Nothing is recorded, except for the shown overlay
  // scroll bar.
  // Why it matters: Controls can be squeezed to nothing and overlay scroll
  // bars fade out; the defaults must not draw stray or invalid shapes then.
  //
  // Given
  const auto look = look::create_haiku_look();
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const auto ops = [](auto&& draw) {
    Drawing drawing;
    draw(drawing.context());
    return drawing.finish()->op_count();
  };

  // When
  const std::size_t flat_switch = ops([&](look::DrawContext& context) {
    gfx::Rect rect{10, 10, 60, 10};
    look->draw_switch(context, rect, panel, {});
  });
  const std::size_t nan_well = ops([&](look::DrawContext& context) {
    look->draw_color_well(context, {10, 10, nan, 30}, panel, red,
                          look::ColorWellStyle::standard, {});
  });
  const std::size_t narrow_well = ops([&](look::DrawContext& context) {
    look->draw_color_well(context, {10, 10, 10, 30}, panel, red,
                          look::ColorWellStyle::standard, {});
  });
  const std::size_t flat_well = ops([&](look::DrawContext& context) {
    look->draw_color_well(context, {10, 10, 40, 10}, panel, red,
                          look::ColorWellStyle::standard, {});
  });
  const std::size_t faded = ops([&](look::DrawContext& context) {
    look->draw_overlay_scroll_bar(context, {0, 90, 100, 100}, {20, 90, 60, 100},
                                  panel, {}, layout::Orientation::horizontal,
                                  0);
  });
  const std::size_t shown = ops([&](look::DrawContext& context) {
    look->draw_overlay_scroll_bar(context, {0, 90, 100, 100}, {20, 90, 60, 100},
                                  panel, {}, layout::Orientation::horizontal,
                                  1);
  });

  // Then
  EXPECT_EQ(flat_switch, 0U);
  EXPECT_EQ(nan_well, 0U);
  EXPECT_EQ(narrow_well, 0U);
  EXPECT_EQ(flat_well, 0U);
  EXPECT_EQ(faded, 0U);
  EXPECT_GT(shown, 0U);
}

TEST(LookDefaultsTest, ColorWellsDimTheirColorAndNeedRoomForIt) {
  // What is tested: draw_color_well() in the minimal style enabled and
  // disabled, and in the standard style on a well of 6 × 6 pixels.
  // Success criteria: The minimal well is filled with the color, at half
  // its alpha when disabled; the tiny standard well draws its button but
  // not the color, which has no room inside it.
  // Why it matters: A disabled color control shows its color dimmed as
  // other disabled controls (18.18); a well too small for the color must
  // not paint it over the button's frame.
  //
  // Given
  const auto look = look::create_haiku_look();
  const auto dump = [&](gfx::Rect rect, look::ColorWellStyle style,
                        look::ControlStateFlags flags) {
    Drawing drawing;
    look->draw_color_well(drawing.context(), rect, panel, red, style, flags);
    return gfx::dump_text(*drawing.finish());
  };

  // When
  const std::string enabled =
      dump({10, 10, 40, 30}, look::ColorWellStyle::minimal, {});
  const std::string disabled =
      dump({10, 10, 40, 30}, look::ColorWellStyle::minimal,
           look::ControlState::disabled);
  const std::string tiny =
      dump({10, 10, 16, 16}, look::ColorWellStyle::standard, {});

  // Then
  EXPECT_NE(enabled.find("FillRect rect=[10 10 40 30] color=(1 0 0 1)"),
            std::string::npos)
      << enabled;
  EXPECT_NE(disabled.find("FillRect rect=[10 10 40 30] color=(1 0 0 0.5)"),
            std::string::npos)
      << disabled;
  EXPECT_EQ(tiny.find("color=(1 0 0"), std::string::npos) << tiny;
  EXPECT_NE(tiny.find("FillRect"), std::string::npos) << tiny;
}

TEST(LookDefaultsTest, PortedLooksAskForNoMaterial) {
  // What is tested: material_tint() of the Haiku and the BeOS look for a
  // menu, with the light and the dark palette.
  // Success criteria: std::nullopt each time.
  // Why it matters: Without a tint a look draws its menus opaquely, as in
  // Haiku, even where the platform has materials (18.20).
  //
  // Given
  const auto haiku = look::create_haiku_look();
  const auto be = look::create_be_look();

  // When / Then
  for (const look::Palette& palette :
       {look::Palette::get_default(), look::Palette::dark()}) {
    EXPECT_FALSE(haiku->material_tint(look::Material::menu, palette));
    EXPECT_FALSE(be->material_tint(look::Material::menu, palette));
  }
}

TEST(LookDefaultsTest, GrayAndPaleAccentsDeriveTintedColors) {
  // What is tested: Palette::with_accent() with a gray accent and with a
  // pale pink one (lighter than the middle, its hue past two thirds of the
  // circle).
  // Success criteria: The status bar takes the accent; the gray accent
  // gives the least saturation Haiku allows (0.2) at hue 0, so a reddish
  // highlight and mark; the pink accent gives a pink highlight (red the
  // strongest, blue above green) and a mark darker than the accent.
  // Why it matters: Haiku's Appearance preferences derive these colors from
  // the accent the user picks (ColorsView::_SetColor()); gray and pale
  // accents are common choices and take their own branches of the HSL
  // conversion.
  //
  // Given
  const look::Palette base = look::Palette::get_default();
  const gfx::Color gray = gfx::Color::from_rgba8(128, 128, 128, 255);
  const gfx::Color pink = gfx::Color::from_rgba8(255, 182, 193, 255);

  // When
  const look::Palette grayed = base.with_accent(gray);
  const look::Palette pinked = base.with_accent(pink);

  // Then
  EXPECT_EQ(grayed.get(look::ColorRole::status_bar), gray);
  const gfx::Color gray_highlight =
      grayed.get(look::ColorRole::control_highlight);
  EXPECT_GT(gray_highlight.r, gray_highlight.g);
  EXPECT_EQ(gray_highlight.g, gray_highlight.b);
  const gfx::Color gray_mark = grayed.get(look::ColorRole::control_mark);
  EXPECT_GT(gray_mark.r, gray_mark.g);

  EXPECT_EQ(pinked.get(look::ColorRole::status_bar), pink);
  const gfx::Color pink_highlight =
      pinked.get(look::ColorRole::control_highlight);
  EXPECT_GT(pink_highlight.r, pink_highlight.b);
  EXPECT_GT(pink_highlight.b, pink_highlight.g);
  const gfx::Color pink_mark = pinked.get(look::ColorRole::control_mark);
  EXPECT_LT(pink_mark.r, pink.r);
  EXPECT_GT(pink_mark.r, pink_mark.g);
}

}  // namespace
