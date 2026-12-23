/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/svg/private/icon_gamma.hpp>

#include <libngui/gfx/bitmap.hpp>
#include <libngui/private/foundation/byte_view.hpp>
#include <libngui/svg/lunasvg_renderer.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>

namespace {

using namespace ngui;

TEST(IconGammaTest, TheTableIsAggs) {
  // What is tested: Haiku's gamma table of 2.2 (agg::gamma_lut<int8u,
  // int8u>) at 0, 128, 255 and both ways.
  // Success criteria: dir() keeps 0 and 255 and takes 128 to 56; inv()
  // takes 56 back to 128 and 127 to 186.
  // Why it matters: Icons come out as Haiku's only with Haiku's own
  // table, rounding included.
  //
  // Given
  const svg::details::IconGamma& gamma = svg::details::IconGamma::haiku();

  // Then
  EXPECT_EQ(gamma.dir[0], 0);
  EXPECT_EQ(gamma.dir[255], 255);
  EXPECT_EQ(gamma.dir[128], 56);
  EXPECT_EQ(gamma.inv[56], 128);
  EXPECT_EQ(gamma.inv[127], 186);
  EXPECT_EQ(gamma.inv[255], 255);
}

TEST(IconGammaTest, ColorsGoIntoLinearLight) {
  // What is tested: linearize_colors() on the color properties as
  // attributes (" and ') and CSS declarations, in the forms #rgb, #rgba,
  // #rrggbb, #rrggbbaa, rgb() with numbers and percentages, rgba(), with
  // !important; and on what it must leave: fill-opacity, color-
  // interpolation, data-fill, names, url(), none, malformed colors, text.
  // Success criteria: Each component goes through the table (#808080 to
  // #383838), alpha stays; everything else stays as it is.
  // Why it matters: Haiku's IconRenderer draws with the colors in linear
  // light; the icons' SVGs give them in these forms.
  //
  // Then
  EXPECT_EQ(svg::details::linearize_colors(
                R"x(<rect fill="#808080" stroke='#88f'/>)x"),
            R"x(<rect fill="#383838" stroke='#4040ff'/>)x");
  EXPECT_EQ(
      svg::details::linearize_colors(
          R"x(<stop stop-color="#80808080"/><stop stop-color="#8888"/>)x"),
      R"x(<stop stop-color="#38383880"/><stop stop-color="#40404088"/>)x");
  EXPECT_EQ(svg::details::linearize_colors(
                "<style>.a{fill:#808080;stroke: rgb(128, 50%, 0)}</style>"),
            "<style>.a{fill:#383838;stroke:rgb(56,56,0)}</style>");
  EXPECT_EQ(svg::details::linearize_colors(
                R"x(<g style="color:rgba(128,128,128,0.5)">)x"),
            R"x(<g style="color:rgba(56,56,56,0.5)">)x");
  EXPECT_EQ(svg::details::linearize_colors(
                "<style>*{fill:#808080 !important}</style>"),
            "<style>*{fill:#383838 !important}</style>");
  for (const std::string_view unchanged :
       {R"x(<rect fill-opacity="0.5" color-interpolation="linearRGB"/>)x",
        R"x(<rect data-fill="#808080" fill="gray" stroke="url(#g)"/>)x",
        R"x(<rect fill="none" stroke="#12345" color="rgb(1,2)"/>)x",
        "<title>fill and stroke</title>", "fill=", "fill:", ""}) {
    SCOPED_TRACE(unchanged);
    EXPECT_EQ(svg::details::linearize_colors(unchanged), unchanged);
  }
}

TEST(IconGammaTest, ColorsAreReadStrictly) {
  // What is tested: linearize_colors() on colors in upper case, with
  // fractions, percentages and components above 255, with white space and
  // form feeds around them and around "="; then on what is no color it can
  // read: hex digits that are none, a number with two points, a component
  // that is no number, components without commas, hsl(), rgb without
  // parentheses or without the closing one, an empty value, white space
  // only, an unquoted value and a quote that is never closed.
  // Success criteria: The readable colors go through the table (128 to
  // 56, upper case hex written in lower case, components capped at 255);
  // everything else stays exactly as written.
  // Why it matters: SVGs come from anywhere (NGUI_ICON_DIR, applications);
  // a color must either be linearized correctly or left alone, never
  // garbled.
  //
  // Then
  EXPECT_EQ(svg::details::linearize_colors(R"x(<a fill = "#F0F"/>)x"),
            R"x(<a fill = "#ff00ff"/>)x");
  EXPECT_EQ(svg::details::linearize_colors(
                "<style>*{fill:\f RGB(127.6, 100%, 300)\t}</style>"),
            "<style>*{fill:rgb(56,255,255)}</style>");
  EXPECT_EQ(svg::details::linearize_colors(R"x(<a fill="#FfFfFf"/>)x"),
            R"x(<a fill="#ffffff"/>)x");
  for (const std::string_view unchanged :
       {R"x(<a fill="#ggg" stroke="#12g"/>)x",
        R"x(<a fill="rgb(1.2.3, 0, 0)" stroke="rgb(a, 0, 0)"/>)x",
        R"x(<a fill="rgb(1 2 3)" stroke="hsl(1,2,3)"/>)x",
        R"x(<a fill="rgb 1" stroke="rgb(1,2,3"/>)x",
        R"x(<a fill="" stroke="  "/>)x", "<a fill=#808080/>",
        "<a fill='#808080/>"}) {
    SCOPED_TRACE(unchanged);
    EXPECT_EQ(svg::details::linearize_colors(unchanged), unchanged);
  }
}

TEST(IconGammaTest, IconsBlendInLinearLight) {
  // What is tested: The lunasvg renderer drawing black at half opacity
  // over white, and a gradient from black to white, into 8 × 1 bitmaps.
  // Success criteria: Half black over white is 186, as Haiku's
  // IconRenderer gives it (linear 127, back through the table), not the
  // 128 of blending in sRGB; the gradient's middle is lighter than 128
  // for the same reason; white stays 255.
  // Why it matters: Haiku blends its icons in linear light; their
  // semi-transparent shadows and edges are lighter than an SVG renderer
  // alone draws them.
  //
  // Given
  const svg::LunaSvgRenderer renderer;
  constexpr std::string_view half_black_svg =
      R"x(<svg xmlns="http://www.w3.org/2000/svg" width="8" height="1">)x"
      R"x(<rect width="8" height="1" fill="#ffffff"/>)x"
      R"x(<rect width="8" height="1" fill="#000000" fill-opacity="0.5"/></svg>)x";
  constexpr std::string_view gradient_svg =
      R"x(<svg xmlns="http://www.w3.org/2000/svg" width="8" height="1"><defs>)x"
      R"x(<linearGradient id="g"><stop offset="0" stop-color="#000000"/>)x"
      R"x(<stop offset="1" stop-color="#ffffff"/></linearGradient></defs>)x"
      R"x(<rect width="8" height="1" fill="url(#g)"/></svg>)x";
  const auto bytes = [](std::string_view text) {
    return ngui::details::bytes_of<std::byte>(text);
  };
  gfx::Bitmap half({0, 0, 8, 1}, gfx::ColorSpace::rgba32);
  gfx::Bitmap gradient({0, 0, 8, 1}, gfx::ColorSpace::rgba32);

  // When
  ASSERT_TRUE(renderer.render(bytes(half_black_svg), half).has_value());
  ASSERT_TRUE(renderer.render(bytes(gradient_svg), gradient).has_value());

  // Then
  const std::span<const std::uint8_t> half_bits = std::as_const(half).bits();
  const std::span<const std::uint8_t> gradient_bits =
      std::as_const(gradient).bits();
  EXPECT_NEAR(half_bits[0], 186, 1);
  EXPECT_EQ(half_bits[3], 255);
  EXPECT_GT(gradient_bits[static_cast<std::size_t>(4 * 4)], 150);
  EXPECT_EQ(gradient_bits[(7 * 4) + 3], 255);
}

}  // namespace
