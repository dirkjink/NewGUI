// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#include <libngui/gfx/color.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/look/private/brightness.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <limits>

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
  // What is tested: Some colors of Palette::light() and set().
  // Success criteria: Panel background 216, control border 172, control
  // mark (27, 82, 140), failure (255, 65, 54); set() changes only its role.
  // Why it matters: The ported looks derive all their colors from the
  // palette (specification 18.1, L3); with other defaults they could not
  // match Haiku's reference images.
  //
  // Given
  const Palette& palette = Palette::light();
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

TEST(PaletteTest, InvertedBrightnessTurnsLightColorsDark) {
  // What is tested: with_inverted_brightness() of Haiku's light palette:
  //   grays, the yellow window tab, the alpha of a half-transparent color,
  //   and the roles that keep their color.
  // Success criteria: The result is dark. The panel background 216 becomes
  //   39, the document's white black and its text white. The tab's
  //   perceived brightness 209 becomes 46 within one step, still without
  //   blue and with more red than green; the alpha stays. Shine, shadow,
  //   desktop, success, failure and the four roles of the accent are the
  //   light palette's.
  // Why it matters: DarkColors::inverted shows these colors. A tab that
  //   stayed bright under a text that turned white could not be read, and
  //   with shine and shadow swapped every raised edge would look sunken.
  //
  // Given
  Palette light = Palette::light();
  light.set(ColorRole::link_text, Color::from_rgba8(216, 216, 216, 128));

  // When
  const Palette inverted = light.with_inverted_brightness();

  // Then
  EXPECT_TRUE(inverted.is_dark());
  EXPECT_EQ(inverted.get(ColorRole::panel_background),
            Color::from_rgba8(39, 39, 39));
  EXPECT_EQ(inverted.get(ColorRole::document_background),
            Color::from_rgba8(0, 0, 0));
  EXPECT_EQ(inverted.get(ColorRole::document_text),
            Color::from_rgba8(255, 255, 255));
  EXPECT_EQ(inverted.get(ColorRole::link_text),
            Color::from_rgba8(39, 39, 39, 128));
  const Color tab = inverted.get(ColorRole::window_tab);
  EXPECT_NEAR(ngui::look::details::perceived_brightness(tab), 46, 1);
  EXPECT_EQ(byte(tab.b), 0);
  EXPECT_GT(tab.r, tab.g);
  for (const ColorRole kept :
       {ColorRole::shine, ColorRole::shadow, ColorRole::desktop,
        ColorRole::success, ColorRole::failure, ColorRole::status_bar,
        ColorRole::control_highlight, ColorRole::control_mark,
        ColorRole::keyboard_navigation}) {
    EXPECT_EQ(inverted.get(kept), light.get(kept)) << static_cast<int>(kept);
  }
}

TEST(PaletteTest, AnUnknownRoleThrowsNothing) {
  // What is tested: get() and set() of a palette with a ColorRole cast from
  // a value beyond the enum.
  // Success criteria: In a release build get() gives transparent black and
  // set() changes nothing, neither throwing; in a debug build both assert.
  // Why it matters: .at() threw std::out_of_range across the API, against
  // N2.2 (no exception crosses it); a programming error asserts and is
  // ignored (ADR-138, API consistency analysis 2026-12-16T15-02-14, finding
  // 44).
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

TEST(PaletteTest, OnlyColorsEnterAPalette) {
  // What is tested: set() with a red of 1.5 and an alpha of -1; set() with
  // a green that is not a number; with_accent() of such a color;
  // tint_color() with a tint that is not a number, with infinite tints
  // for black and white, and of a color with such a component.
  // Success criteria: The components out of range are clamped to 1 and 0.
  // The color with NaN changes nothing, and neither does such an accent.
  // A tint that is not a number tints nothing (no_tint); the infinite
  // tints give a color with components in [0, 1]; the NaN component of a
  // tinted color counts as 0.
  // Why it matters: The looks turn the palette's colors into bytes, and
  // the conversion of NaN to an integer is undefined; a color computed
  // from a division by zero must not reach it.
  //
  // Given
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float infinity = std::numeric_limits<float>::infinity();
  Palette palette = Palette::light();
  const Color before = palette.get(ColorRole::control_border);

  // When
  palette.set(ColorRole::panel_background, {1.5F, 0.5F, 0.25F, -1});
  palette.set(ColorRole::control_border, {0.5F, nan, 0.5F, 1});
  const Palette accented = Palette::light().with_accent({nan, 0.5F, 0.5F, 1});
  const Color untinted = tint_color(Color::from_rgba8(216, 100, 0), nan);
  const Color white = tint_color(Color::from_rgba8(255, 255, 255), -infinity);
  const Color black = tint_color(Color::from_rgba8(0, 0, 0), infinity);
  const Color tinted = tint_color({nan, 1, 1, 1}, ngui::look::no_tint);

  // Then
  EXPECT_EQ(palette.get(ColorRole::panel_background),
            (Color{1, 0.5F, 0.25F, 0}));
  EXPECT_EQ(palette.get(ColorRole::control_border), before);
  EXPECT_EQ(accented, Palette::light());
  EXPECT_EQ(untinted, Color::from_rgba8(216, 100, 0));
  EXPECT_TRUE(white.is_valid());
  EXPECT_TRUE(black.is_valid());
  EXPECT_EQ(tinted, Color::from_rgba8(0, 255, 255));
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
