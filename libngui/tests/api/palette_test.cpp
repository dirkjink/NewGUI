/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/color.hpp>
#include <libngui/look/palette.hpp>

#include <cstddef>
#include <cstdint>

#include <gtest/gtest.h>

namespace {

using ngui::gfx::Color;
using ngui::look::ColorRole;
using ngui::look::Palette;
using ngui::look::tint_color;

std::uint8_t byte(float value) {
  // Values in [0, 1], as in the library.
  // NOLINTNEXTLINE(bugprone-incorrect-roundings)
  return static_cast<std::uint8_t>((value * 255.0F) + 0.5F);
}

TEST(PaletteTest, DefaultsAreHaikus) {
  // What is tested: Some colors of Palette::get_default() and set().
  // Success criteria: Panel background 216, control border 172, control
  // mark (27, 82, 140), failure (255, 65, 54); set() changes only its role.
  // Why it matters: The ported looks derive all their colors from the
  // palette (specification 18.1, L3); with other defaults they could not
  // match Haiku's reference images.
  //
  // Given
  const Palette& palette = Palette::get_default();
  Palette changed = palette;

  // When
  changed.set(ColorRole::panel_background, {1, 0, 0, 1});

  // Then
  EXPECT_EQ(palette.get(ColorRole::panel_background),
            Color::from_rgba8(216, 216, 216));
  EXPECT_EQ(palette.get(ColorRole::control_border),
            Color::from_rgba8(172, 172, 172));
  EXPECT_EQ(palette.get(ColorRole::control_mark),
            Color::from_rgba8(27, 82, 140));
  EXPECT_EQ(palette.get(ColorRole::failure), Color::from_rgba8(255, 65, 54));
  EXPECT_EQ(changed.get(ColorRole::panel_background), (Color{1, 0, 0, 1}));
  EXPECT_EQ(changed.get(ColorRole::menu_background),
            palette.get(ColorRole::menu_background));
  EXPECT_FALSE(changed == palette);
}

TEST(PaletteTest, AnUnknownRoleThrowsNothing) {
  // What is tested: get() and set() of a palette with a ColorRole cast from
  // a value beyond the enum.
  // Success criteria: In a release build get() gives transparent black and
  // set() changes nothing, neither throwing; in a debug build both assert.
  // Why it matters: .at() threw std::out_of_range across the API, against
  // N2.2 (no exception crosses it); a programming error asserts and is
  // ignored (ADR-138, API consistency finding 44).
  //
  // Given
  Palette palette;
  const std::size_t beyond_index = ngui::look::color_role_count + 3;
  // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): on purpose
  const auto beyond = static_cast<ColorRole>(beyond_index);

  // When / Then
#ifdef NDEBUG
  const Palette before = palette;
  EXPECT_NO_THROW({
    EXPECT_EQ(palette.get(beyond), Color{});
    palette.set(beyond, Color::from_rgba8(1, 2, 3, 255));
  });
  for (std::size_t i = 0; i < ngui::look::color_role_count; i++) {
    const auto role = static_cast<ColorRole>(i);
    EXPECT_EQ(palette.get(role), before.get(role));
  }
#else
  EXPECT_DEATH((void)palette.get(beyond), "unknown role");
  EXPECT_DEATH(palette.set(beyond, Color{}), "unknown role");
#endif
}

TEST(PaletteTest, TintColorMatchesHaiku) {
  // What is tested: tint_color() of the panel gray 216 with every named
  // tint, and of a color with alpha.
  // Success criteria: Exactly what Haiku's tint_color() computes: 255,
  // 239, 231, 216, 184, 152, 128, 96, 0; alpha stays unchanged. (The
  // comments in Haiku's InterfaceDefs.h say 240 and 232 for the two
  // lighten tints, but the code truncates 239.985 and 231.99.)
  // Why it matters: tint_color() works on 8-bit components and truncates;
  // the bevels of the ported looks are made of such tints, so a float
  // formula, or rounding, would shift them by one step.
  //
  // Given
  const Color gray = Color::from_rgba8(216, 216, 216);

  // When / Then
  EXPECT_EQ(byte(tint_color(gray, ngui::look::lighten_max_tint).r), 255);
  EXPECT_EQ(byte(tint_color(gray, ngui::look::lighten2_tint).r), 239);
  EXPECT_EQ(byte(tint_color(gray, ngui::look::lighten1_tint).r), 231);
  EXPECT_EQ(byte(tint_color(gray, ngui::look::no_tint).r), 216);
  EXPECT_EQ(byte(tint_color(gray, ngui::look::darken1_tint).r), 184);
  EXPECT_EQ(byte(tint_color(gray, ngui::look::darken2_tint).r), 152);
  EXPECT_EQ(byte(tint_color(gray, ngui::look::darken3_tint).r), 128);
  EXPECT_EQ(byte(tint_color(gray, ngui::look::darken4_tint).r), 96);
  EXPECT_EQ(byte(tint_color(gray, ngui::look::darken_max_tint).r), 0);
  EXPECT_EQ(byte(tint_color(Color::from_rgba8(216, 100, 0, 128),
                            ngui::look::darken1_tint)
                     .a),
            128);
}

}  // namespace
