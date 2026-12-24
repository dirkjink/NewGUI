/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/icon_utils.hpp>

#include "support/scoped_default.hpp"
#include "support/scoped_environment.hpp"
#include <libngui/details/platform_config.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/bitmap.hpp>
#include <libngui/mime_type.hpp>
#include <libngui/private/foundation/byte_view.hpp>
#include <libngui/private/foundation/mime_table.hpp>
#include <libngui/svg/lunasvg_renderer.hpp>
#include <libngui/test/gtest.hpp>
#include <libngui/test/image_compare.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {

using namespace ngui;

std::span<const std::byte> bytes(std::string_view text) {
  return ngui::details::bytes_of<std::byte>(text);
}

// B, G, R, A of pixel (\a x, \a y) of a B_RGBA32 bitmap.
std::array<std::uint8_t, 4> pixel(const gfx::Bitmap& bitmap, std::int32_t x,
                                  std::int32_t y) {
  const int offset = (y * bitmap.bytes_per_row()) + (x * 4);
  const auto at = static_cast<std::size_t>(offset);
  const std::span<const std::uint8_t> bits = bitmap.bits();
  return {bits[at], bits[at + 1], bits[at + 2], bits[at + 3]};
}

// The lunasvg renderer installed for the duration of a test.
class InstalledRenderer {
 public:
  InstalledRenderer() { gfx::VectorIconRenderer::set_default(&renderer_); }

  ~InstalledRenderer() { gfx::VectorIconRenderer::set_default(nullptr); }
  InstalledRenderer(const InstalledRenderer&) = delete;
  InstalledRenderer& operator=(const InstalledRenderer&) = delete;
  InstalledRenderer(InstalledRenderer&&) = delete;
  InstalledRenderer& operator=(InstalledRenderer&&) = delete;

 private:
  svg::LunaSvgRenderer renderer_;
};

// Whether some pixel of \a bitmap is opaque.
bool opaque(const gfx::Bitmap& bitmap) {
  const std::span<const std::uint8_t> bits = bitmap.bits();
  for (std::size_t at = 3; at < bits.size(); at += 4) {
    if (bits[at] == 255) {
      return true;
    }
  }
  return false;
}

constexpr std::string_view red_square =
    R"(<svg xmlns="http://www.w3.org/2000/svg" width="4" height="4">)"
    R"(<rect width="4" height="4" fill="#ff0000"/></svg>)";

TEST(IconUtilsTest, VectorIconsFillTheBitmap) {
  // What is tested: A red SVG square of 4 × 4 drawn with the lunasvg
  // renderer into an 8 × 8 B_RGBA32 bitmap, into one of 8 × 4, into a
  // B_GRAY8 bitmap; a square of half opacity.
  // Success criteria: The icon fills the square bitmap (red, opaque, B,
  // G, R, A in memory). In the wide bitmap it is fitted evenly and
  // centered: transparent columns 0, 1, 6 and 7, red between. Into
  // B_GRAY8 it is converted: Haiku's brightness of red, 255 · 308 / 1024
  // = 76. Half opacity gives alpha 128 and red, not premultiplied.
  // Why it matters: Icons are drawn at any size into bitmaps of any color
  // space, as with Haiku's BIconUtils::GetVectorIcon().
  //
  // Given
  const InstalledRenderer renderer;
  gfx::Bitmap square({0, 0, 8, 8}, gfx::ColorSpace::rgba32);
  gfx::Bitmap wide({0, 0, 8, 4}, gfx::ColorSpace::rgba32);
  gfx::Bitmap gray({0, 0, 8, 8}, gfx::ColorSpace::gray8);
  gfx::Bitmap half({0, 0, 4, 4}, gfx::ColorSpace::rgba32);

  // When
  const auto drawn_square =
      gfx::IconUtils::get_vector_icon(bytes(red_square), square);
  const auto drawn_wide =
      gfx::IconUtils::get_vector_icon(bytes(red_square), wide);
  const auto drawn_gray =
      gfx::IconUtils::get_vector_icon(bytes(red_square), gray);
  const auto drawn_half = gfx::IconUtils::get_vector_icon(
      bytes(
          R"(<svg xmlns="http://www.w3.org/2000/svg" width="4" height="4">)"
          R"(<rect width="4" height="4" fill="#ff0000" fill-opacity="0.5"/></svg>)"),
      half);

  // Then
  ASSERT_TRUE(drawn_square.has_value());
  ASSERT_TRUE(drawn_wide.has_value());
  ASSERT_TRUE(drawn_gray.has_value());
  ASSERT_TRUE(drawn_half.has_value());
  using Color = std::array<std::uint8_t, 4>;
  EXPECT_EQ(pixel(square, 0, 0), (Color{0, 0, 255, 255}));
  EXPECT_EQ(pixel(square, 7, 7), (Color{0, 0, 255, 255}));
  EXPECT_EQ(pixel(wide, 1, 2), (Color{0, 0, 0, 0}));
  EXPECT_EQ(pixel(wide, 2, 2), (Color{0, 0, 255, 255}));
  EXPECT_EQ(pixel(wide, 5, 2), (Color{0, 0, 255, 255}));
  EXPECT_EQ(pixel(wide, 6, 2), (Color{0, 0, 0, 0}));
  EXPECT_EQ(gray.bits()[0], 76);
  const Color half_red = pixel(half, 1, 1);
  EXPECT_NEAR(half_red[3], 128, 1);
  EXPECT_EQ(half_red[2], 255);
  EXPECT_EQ(half_red[0], 0);
}

TEST(IconUtilsTest, BitmapsAwayFromTheOriginAreFilled) {
  // What is tested: The red SVG square drawn into an rgba32 bitmap with
  // bounds {4048.1877, 0, 4219.6436, 172}: 172 × 172 pixels, although
  // bounds().width() is 171.99976 in float.
  // Success criteria: The square fills the bitmap: its last column,
  // x 171, is red and opaque from the top to the bottom.
  // Why it matters: The renderer took the width truncated from
  // bounds().width(), drew 171 columns and left the last one empty.
  //
  // Given
  const InstalledRenderer renderer;
  gfx::Bitmap bitmap({4048.1877F, 0, 4219.6436F, 172}, gfx::ColorSpace::rgba32);
  ASSERT_EQ(bitmap.pixel_width(), 172);

  // When
  const auto drawn = gfx::IconUtils::get_vector_icon(bytes(red_square), bitmap);

  // Then
  ASSERT_TRUE(drawn.has_value()) << drawn.error().message;
  using Color = std::array<std::uint8_t, 4>;
  EXPECT_EQ(pixel(bitmap, 0, 0), (Color{0, 0, 255, 255}));
  EXPECT_EQ(pixel(bitmap, 171, 0), (Color{0, 0, 255, 255}));
  EXPECT_EQ(pixel(bitmap, 171, 171), (Color{0, 0, 255, 255}));
}

TEST(IconUtilsTest, ContentFarOutsideIsRefused) {
  // What is tested: SVGs of 20 × 10 drawn into a 10 × 5 bitmap (scale
  // 0.5): lines to x 23 333 330, 100 000, 200 000 and 1000; a short line
  // stroked 300 000 wide; a rectangle moved by a transform to x 200 000.
  // Success criteria: Content reaching more than 65 536 pixels out of the
  // bitmap is bad_data, measured with its stroke and transform: the lines
  // to 11.7 million and 100 000 pixels, the stroke reaching 75 000, the
  // rectangle at 100 000. The lines to 50 000 and 500 pixels are drawn.
  // Why it matters: plutovg's rasterizer computes with long, 32 bits on
  // Windows, and hung on the far line there (found by the fuzz target
  // VectorIcon); far content is never part of an icon.
  //
  // Given
  const InstalledRenderer renderer;
  gfx::Bitmap bitmap({0, 0, 10, 5}, gfx::ColorSpace::rgba32);
  const auto draw = [&](std::string_view content) {
    const std::string svg =
        std::string(
            R"(<svg xmlns="http://www.w3.org/2000/svg" width="20" height="10">)") +
        std::string(content) + "</svg>";
    const auto result = gfx::IconUtils::get_vector_icon(bytes(svg), bitmap);
    return result.has_value() ? std::optional<ErrorCode>()
                              : result.error().code;
  };

  // When / Then
  EXPECT_EQ(draw(R"(<path d="M0 0L23333330 10" stroke="#000"/>)"),
            ErrorCode::bad_data);
  EXPECT_EQ(draw(R"(<path d="M0 0L100000 10" stroke="#000"/>)"), std::nullopt);
  EXPECT_EQ(draw(R"(<path d="M0 0L200000 10" stroke="#000"/>)"),
            ErrorCode::bad_data);
  EXPECT_EQ(
      draw(R"(<path d="M0 5L10 5" stroke="#000" stroke-width="300000"/>)"),
      ErrorCode::bad_data);
  EXPECT_EQ(
      draw(
          R"svg(<g transform="translate(200000 0)"><rect width="1" height="1"/></g>)svg"),
      ErrorCode::bad_data);
  EXPECT_EQ(draw(R"(<path d="M0 0L1000 10" stroke="#000"/>)"), std::nullopt);
}

TEST(IconUtilsTest, FarClipPathsAndMasksAreDrawnClamped) {
  // What is tested: SVGs of 16 × 16 drawn into a 16 × 16 bitmap: a black
  // rectangle over the whole icon, clipped by a triangle to x and y 1e30;
  // the same rectangle under a white mask of that triangle.
  // Success criteria: Both are drawn: the pixel in the middle, inside the
  // triangle, is opaque.
  // Why it matters: lunasvg's bounding box, which NewGUI measures to
  // refuse far content, leaves out clip paths and masks, so plutovg
  // rasterized their far points: undefined, nothing drawn on Linux, a
  // hang where long has 32 bits (Windows). The overlay port
  // vcpkg-ports/plutovg clamps them.
  //
  // Given
  const InstalledRenderer renderer;
  gfx::Bitmap clipped({0, 0, 16, 16}, gfx::ColorSpace::rgba32);
  gfx::Bitmap masked({0, 0, 16, 16}, gfx::ColorSpace::rgba32);
  const std::string head =
      R"(<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16">)";
  const std::string triangle = R"(<path d="M0 0L1e30 0L0 1e30z" fill="#fff"/>)";

  // When
  const auto clip = gfx::IconUtils::get_vector_icon(
      bytes(
          head + R"(<clipPath id="c">)" + triangle + "</clipPath>" +
          R"svg(<rect width="16" height="16" clip-path="url(#c)"/></svg>)svg"),
      clipped);
  const auto mask = gfx::IconUtils::get_vector_icon(
      bytes(head + R"(<mask id="m">)" + triangle + "</mask>" +
            R"svg(<rect width="16" height="16" mask="url(#m)"/></svg>)svg"),
      masked);

  // Then
  ASSERT_TRUE(clip.has_value());
  ASSERT_TRUE(mask.has_value());
  EXPECT_EQ(pixel(clipped, 8, 8)[3], 255);
  EXPECT_EQ(pixel(masked, 8, 8)[3], 255);
}

TEST(IconUtilsTest, DashesAreDrawnDashed) {
  // What is tested: An SVG of 10 × 10 with a horizontal line through its
  // middle, stroked 2 wide with dashes of 2 and gaps of 2, drawn into a
  // 10 × 10 bitmap.
  // Success criteria: The dashes are opaque (x 0 and 4), the gap between
  // them is transparent (x 2).
  // Why it matters: Until NewGUI's plutovg bounded the dashes
  // (bounded-dashes.patch), LunaSvgRenderer drew every dashed stroke solid.
  //
  // Given
  const InstalledRenderer renderer;
  gfx::Bitmap bitmap({0, 0, 9, 9}, gfx::ColorSpace::rgba32);

  // When
  const auto drawn = gfx::IconUtils::get_vector_icon(
      bytes(R"(<svg xmlns="http://www.w3.org/2000/svg" width="10" height="10">)"
            R"(<path d="M0 5L10 5" stroke="#000" stroke-width="2")"
            R"( stroke-dasharray="2 2"/></svg>)"),
      bitmap);

  // Then
  ASSERT_TRUE(drawn.has_value());
  EXPECT_EQ(pixel(bitmap, 0, 4)[3], 255);
  EXPECT_EQ(pixel(bitmap, 2, 4)[3], 0);
  EXPECT_EQ(pixel(bitmap, 4, 4)[3], 255);
}

TEST(IconUtilsTest, LongAndFineDashesAreBounded) {
  // What is tested: Two SVGs of 10 × 10 with a horizontal line through
  // the middle, stroked 2 wide, drawn into 10 × 10 bitmaps: to x 60 000
  // with dashes of 0.001 and gaps of 0.002; to x 20 with dashes and gaps
  // of 0.0000001.
  // Success criteria: Both are drawn at once. The first is dashed finer
  // than a pixel, so the pixel at x 1 on the line is partly covered; the
  // second would need 100 million dashes where it can be seen and is
  // drawn solid, so that pixel is opaque.
  // Why it matters: plutovg makes every dash a path of its own; both
  // took gigabytes or crashed (found by the fuzz target VectorIcon,
  // sammycage/plutovg#98), and past x 32 768 a float no longer grows by
  // 0.001. NewGUI's plutovg dashes only what can be seen, in double, at
  // most 100 000 dashes per path (bounded-dashes.patch). Lines reaching
  // farther than 65 536 pixels are refused before plutovg
  // (ContentFarOutsideIsRefused).
  //
  // Given
  const InstalledRenderer renderer;
  const auto line = [](const char* end, const char* dashes) {
    return std::string(
               R"(<svg xmlns="http://www.w3.org/2000/svg" width="10" height="10">)") +
           R"(<path d="M0 5L)" + end +
           R"( 5" stroke="#000" stroke-width="2" stroke-dasharray=")" + dashes +
           R"("/></svg>)";
  };
  gfx::Bitmap fine({0, 0, 9, 9}, gfx::ColorSpace::rgba32);
  gfx::Bitmap tiny({0, 0, 9, 9}, gfx::ColorSpace::rgba32);

  // When
  const auto fine_drawn = gfx::IconUtils::get_vector_icon(
      bytes(line("60000", "0.001 0.002")), fine);
  const auto tiny_drawn = gfx::IconUtils::get_vector_icon(
      bytes(line("20", "0.0000001 0.0000001")), tiny);

  // Then
  ASSERT_TRUE(fine_drawn.has_value());
  ASSERT_TRUE(tiny_drawn.has_value());
  EXPECT_GT(pixel(fine, 1, 4)[3], 0);
  EXPECT_LT(pixel(fine, 1, 4)[3], 255);
  EXPECT_EQ(pixel(tiny, 1, 4)[3], 255);
}

TEST(IconUtilsTest, SystemIconsAndErrors) {
  // What is tested: The four built-in system icons, Haiku's alert icons,
  // drawn into 32 × 32 bitmaps, without an icon directory; an unknown
  // name; then the errors: no renderer installed, an invalid bitmap
  // (a missing one cannot be passed: a reference, API consistency analysis
  // 2026-12-16T15-02-14, finding 63), data that is no SVG, an empty one, an SVG
  // of width 0, and the renderer given a bitmap other than B_RGBA32.
  // Success criteria: Each system icon draws something opaque and leaves
  // a corner transparent. An unknown name is not_found and has no data.
  // Without a renderer get_vector_icon() is not_supported; a
  // invalid bitmap is invalid_argument; unreadable or empty
  // SVG is bad_data; the renderer itself takes B_RGBA32 only
  // (invalid_argument).
  // Why it matters: Alert shows these icons; applications must learn why
  // an icon could not be drawn.
  //
  // Given
  gfx::Bitmap icon({0, 0, 32, 32}, gfx::ColorSpace::rgba32);
  const gfx::Bitmap invalid({0, 0, 0, 0}, gfx::ColorSpace::rgba32);
  gfx::Bitmap invalid_copy = invalid;
  gfx::Bitmap gray({0, 0, 8, 8}, gfx::ColorSpace::gray8);
  const svg::LunaSvgRenderer direct;

  // When / Then
  const auto without_renderer =
      gfx::IconUtils::get_vector_icon(bytes(red_square), icon);
  ASSERT_FALSE(without_renderer.has_value());
  EXPECT_EQ(without_renderer.error().code, ErrorCode::not_supported);

  const InstalledRenderer renderer;
  for (const std::string_view name :
       {"Alert_Info", "Alert_Idea", "Alert_Warning", "Alert_Stop"}) {
    SCOPED_TRACE(name);
    gfx::Bitmap system({0, 0, 32, 32}, gfx::ColorSpace::rgba32);
    EXPECT_FALSE(gfx::IconUtils::system_icon_data(name).empty());
    ASSERT_TRUE(gfx::IconUtils::get_system_icon(name, system).has_value());
    EXPECT_TRUE(opaque(system));
    EXPECT_EQ(pixel(system, 0, 0)[3], 0);
  }
  const auto unknown = gfx::IconUtils::get_system_icon("Alert_Question", icon);
  ASSERT_FALSE(unknown.has_value());
  EXPECT_EQ(unknown.error().code, ErrorCode::not_found);
  EXPECT_TRUE(gfx::IconUtils::system_icon_data("Alert_Question").empty());

  const auto code_of = [](const std::expected<void, Error>& result) {
    return result.has_value() ? std::optional<ErrorCode>()
                              : result.error().code;
  };
  EXPECT_EQ(
      code_of(gfx::IconUtils::get_vector_icon(bytes(red_square), invalid_copy)),
      ErrorCode::invalid_argument);
  EXPECT_EQ(code_of(gfx::IconUtils::get_vector_icon(bytes("not an svg"), icon)),
            ErrorCode::bad_data);
  EXPECT_EQ(code_of(gfx::IconUtils::get_vector_icon({}, icon)),
            ErrorCode::bad_data);
  EXPECT_EQ(
      code_of(gfx::IconUtils::get_vector_icon(
          bytes(
              R"(<svg xmlns="http://www.w3.org/2000/svg" width="0" height="4"/>)"),
          icon)),
      ErrorCode::bad_data);
  EXPECT_EQ(code_of(direct.render(bytes(red_square), gray)),
            ErrorCode::invalid_argument);
}

// The icon directory set for the duration of a test.
class IconDirectory {
 public:
  explicit IconDirectory(const std::filesystem::path& directory) {
    gfx::IconUtils::set_system_icon_directory(directory);
  }

  ~IconDirectory() { gfx::IconUtils::set_system_icon_directory({}); }
  IconDirectory(const IconDirectory&) = delete;
  IconDirectory& operator=(const IconDirectory&) = delete;
  IconDirectory(IconDirectory&&) = delete;
  IconDirectory& operator=(IconDirectory&&) = delete;
};

// Whether some pixel of \a bitmap is not transparent.
bool draws_something(const gfx::Bitmap& bitmap) {
  const std::span<const std::uint8_t> bits = bitmap.bits();
  for (std::size_t at = 3; at < bits.size(); at += 4) {
    if (bits[at] != 0) {
      return true;
    }
  }
  return false;
}

TEST(IconUtilsTest, TheLevelOfDetailFollowsTheSize) {
  // What is tested: An SVG as Haiku's icons say their levels of detail
  // (64 wide): a red left half of class lod1, hidden up to 21.07 px; a
  // blue right half of class lod2, display="none" but shown up to
  // 21.08 px; drawn at 16 × 16 and at 64 × 64.
  // Success criteria: At 16 px the left half is transparent and the right
  // one blue; at 64 px the left half is red and the right one
  // transparent.
  // Why it matters: lunasvg ignores media queries; resolved for the width
  // drawn, a small icon shows Haiku's simpler drawing, as Haiku's renderer
  // does.
  //
  // Given
  constexpr std::string_view levels =
      R"(<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64"><style>)"
      R"(@media (max-width:21.07px){.lod1{display:none}})"
      R"(@media (max-width:21.08px){.lod2{display:inline}}</style>)"
      R"(<rect class="lod1" width="32" height="64" fill="#ff0000"/>)"
      R"(<rect class="lod2" display="none" x="32" width="32" height="64" fill="#0000ff"/>)"
      R"(</svg>)";
  const InstalledRenderer renderer;
  gfx::Bitmap small({0, 0, 16, 16}, gfx::ColorSpace::rgba32);
  gfx::Bitmap large({0, 0, 64, 64}, gfx::ColorSpace::rgba32);

  // When
  ASSERT_TRUE(
      gfx::IconUtils::get_vector_icon(bytes(levels), small).has_value());
  ASSERT_TRUE(
      gfx::IconUtils::get_vector_icon(bytes(levels), large).has_value());

  // Then
  EXPECT_EQ(pixel(small, 4, 8)[3], 0);
  EXPECT_EQ(pixel(small, 12, 8), (std::array<std::uint8_t, 4>{255, 0, 0, 255}));
  EXPECT_EQ(pixel(large, 16, 32),
            (std::array<std::uint8_t, 4>{0, 0, 255, 255}));
  EXPECT_EQ(pixel(large, 48, 32)[3], 0);
}

TEST(IconUtilsTest, TheIconDirectoryGivesHaikusOtherIcons) {
  // What is tested: Haiku's icons not built in (Folder_generic, a flag in
  // a subdirectory with spaces, "flags/DE Germany"), asked with the icon
  // directory set to data/icons/haiku/svg/, then with NGUI_ICON_DIR only, then
  // without either; names leading out of the directory ("../README",
  // "/etc/passwd", "flags/../Alert_Info", "a\b", "C:x"); an unknown
  // name.
  // Success criteria: With the directory set or the variable given the
  // icons draw something; the same name gives the same data twice (read
  // once). Without a directory they are not_found, while the built-in
  // alert icons still draw. Names leading out and unknown ones are
  // not_found.
  // Why it matters: Applications show any of Haiku's 708 icons by name
  // without the library carrying them all; a name must not read files
  // outside the icon directory.
  //
  // Given
  const InstalledRenderer renderer;
  gfx::Bitmap icon({0, 0, 32, 32}, gfx::ColorSpace::rgba32);
  const auto draws = [&icon](std::string_view name) {
    icon = gfx::Bitmap({0, 0, 32, 32}, gfx::ColorSpace::rgba32);
    return gfx::IconUtils::get_system_icon(name, icon).has_value() &&
           draws_something(icon);
  };

  // When / Then
  {
    const IconDirectory directory(LIBNGUI_HAIKU_ICONS_DIR);
    EXPECT_TRUE(draws("Folder_generic"));
    EXPECT_TRUE(draws("flags/DE Germany"));
    EXPECT_EQ(gfx::IconUtils::system_icon_data("Folder_generic").data(),
              gfx::IconUtils::system_icon_data("Folder_generic").data());
    for (const std::string_view name :
         {"../README", "/etc/passwd", "flags/../Alert_Info",
          "flags//DE Germany", "./Folder_generic", "a\\b", "C:x",
          "No_Such_Icon"}) {
      SCOPED_TRACE(name);
      EXPECT_TRUE(gfx::IconUtils::system_icon_data(name).empty());
    }
  }
  {
    const test::ScopedEnvironment variable("NGUI_ICON_DIR",
                                           LIBNGUI_HAIKU_ICONS_DIR);
    EXPECT_EQ(gfx::IconUtils::system_icon_directory(),
              std::filesystem::path(LIBNGUI_HAIKU_ICONS_DIR));
    EXPECT_TRUE(draws("App_CD-Burner"));
  }
  EXPECT_TRUE(gfx::IconUtils::system_icon_directory().empty());
  const auto missing = gfx::IconUtils::get_system_icon("App_Magnify", icon);
  ASSERT_FALSE(missing.has_value());
  EXPECT_EQ(missing.error().code, ErrorCode::not_found);
  EXPECT_TRUE(draws("Alert_Warning"));
}

TEST(IconUtilsTest, EveryHaikuIconDraws) {
  // What is tested: Each of the SVGs in data/icons/haiku/svg/ (708, with
  // flags/ and Pulse/), drawn at 16, 32 and 64 pixels.
  // Success criteria: Every one draws without an error and shows something
  // at each size, except Misc_Hand at 16 pixels, which Haiku's icon hides
  // below 32 (its level of detail); there are 708.
  // Why it matters: These are the icons NewGUI and its applications show;
  // none may be one lunasvg cannot read, nor vanish at a level of detail.
  //
  // Given
  const InstalledRenderer renderer;
  std::vector<std::filesystem::path> files;
  for (const auto& entry :
       std::filesystem::recursive_directory_iterator(LIBNGUI_HAIKU_ICONS_DIR)) {
    if (entry.is_regular_file() && entry.path().extension() == ".svg") {
      files.push_back(entry.path());
    }
  }

  // When / Then
  EXPECT_EQ(files.size(), 708U);
  for (const std::filesystem::path& file : files) {
    SCOPED_TRACE(file.string());
    std::ifstream stream(file, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(stream)),
                           std::istreambuf_iterator<char>());
    for (const float size : {16.0F, 32.0F, 64.0F}) {
      gfx::Bitmap icon({0, 0, size, size}, gfx::ColorSpace::rgba32);
      const auto drawn = gfx::IconUtils::get_vector_icon(bytes(text), icon);
      ASSERT_TRUE(drawn.has_value()) << size << ": " << drawn.error().message;
      // Haiku's hand shows from 32 pixels on only: all its shapes are of
      // a level of detail hidden below
      const bool hidden = file.filename() == "Misc_Hand.svg" && size < 32;
      EXPECT_EQ(draws_something(icon), !hidden) << size;
    }
  }
}

TEST(IconUtilsTest, HaikusIconsMatchTheirSnapshots) {
  // What is tested: Icons with levels of detail and the alert icons
  // (App_CD-Burner, Folder_generic, App_Magnify, Action_Search,
  // Alert_Warning, Alert_Stop), side by side at 16, 32 and 64 pixels,
  // drawn by lunasvg.
  // Success criteria: Each row matches its reference ("HaikuIcons16",
  // "HaikuIcons32", "HaikuIcons64"), compared with the tolerance for
  // anti-aliased edges.
  // Why it matters: These are Haiku's icons as NewGUI shows them; a change
  // to the renderer or the resolving of the levels of detail shows here.
  //
  // Given
  const InstalledRenderer renderer;
  const IconDirectory directory(LIBNGUI_HAIKU_ICONS_DIR);
  const std::array<std::string_view, 6> names = {
      "App_CD-Burner", "Folder_generic", "App_Magnify",
      "Action_Search", "Alert_Warning",  "Alert_Stop"};

  for (const int size : {16, 32, 64}) {
    SCOPED_TRACE(size);
    // When
    const auto side = static_cast<float>(size);
    gfx::Bitmap row({0, 0, side * static_cast<float>(names.size()), side},
                    gfx::ColorSpace::rgba32);
    for (std::size_t i = 0; i < names.size(); i++) {
      gfx::Bitmap icon({0, 0, side, side}, gfx::ColorSpace::rgba32);
      ASSERT_TRUE(
          gfx::IconUtils::get_system_icon(names.at(i), icon).has_value())
          << names.at(i);
      const std::span<const std::uint8_t> from = icon.bits();
      const std::span<std::uint8_t> to = row.bits();
      for (int y = 0; y < size; y++) {
        // A byte offset in int.
        // NOLINTNEXTLINE(bugprone-misplaced-widening-cast)
        const auto source = static_cast<std::size_t>(y * icon.bytes_per_row());
        const auto target = static_cast<std::size_t>(y * row.bytes_per_row()) +
                            (i * static_cast<std::size_t>(size) * 4);
        std::copy_n(from.begin() + static_cast<std::ptrdiff_t>(source),
                    size * 4, to.begin() + static_cast<std::ptrdiff_t>(target));
      }
    }

    // Then
    LIBNGUI_EXPECT_IMAGE_SNAPSHOT(
        row, "HaikuIcons" + std::to_string(size),
        {.look = "none",
         .backend = "lunasvg",
         .tolerance = test::Tolerance::anti_aliased()});
  }
}

// Whether \a drawn shows the system icon \a name at its size.
bool shows_icon(const gfx::Bitmap& drawn, std::string_view name) {
  gfx::Bitmap expected(drawn.bounds(), gfx::ColorSpace::rgba32);
  if (!gfx::IconUtils::get_system_icon(name, expected).has_value()) {
    return false;
  }
  return std::ranges::equal(drawn.bits(), expected.bits());
}

TEST(IconUtilsTest, EveryTypesIconIsOneOfHaikus) {
  // What is tested: Each type of the database (Haiku's src/data/mime_db)
  // with an icon, drawn by MimeType::get_icon() at 32 pixels with the
  // icon directory set; a type without one (image/png).
  // Success criteria: All 74 draw the system icon the table names; image/png
  // has none of its own (not_found).
  // Why it matters: The table was made by hand from Haiku's data
  // (tools/mime/generate-mime-table.py); each name must be an icon that
  // exists, or a file list would show nothing.
  //
  // Given
  const InstalledRenderer renderer;
  const IconDirectory directory(LIBNGUI_HAIKU_ICONS_DIR);
  int with_icon = 0;

  // When / Then
  for (const ngui::details::MimeTableEntry& entry : details::mime_table) {
    if (entry.icon.empty()) {
      continue;
    }
    SCOPED_TRACE(std::string(entry.type));
    with_icon++;
    gfx::Bitmap icon({0, 0, 32, 32}, gfx::ColorSpace::rgba32);
    ASSERT_TRUE(MimeType(entry.type).get_icon(icon).has_value());
    EXPECT_TRUE(shows_icon(icon, entry.icon));
  }
  EXPECT_EQ(with_icon, 74);
  gfx::Bitmap icon({0, 0, 32, 32}, gfx::ColorSpace::rgba32);
  const auto none = MimeType("image/png").get_icon(icon);
  ASSERT_FALSE(none.has_value());
  EXPECT_EQ(none.error().code, ErrorCode::not_found);
}

TEST(IconUtilsTest, TypesFallBackToTheirSupertype) {
  // What is tested: get_type_icon() for application/pdf (an icon of its
  // own), image/png (none, its supertype has one), application/octet-stream
  // (not in the database), text/x-unknown, x-unknown/y and the supertype
  // x-unknown; then PDF and PNG into an invalid bitmap.
  // Success criteria: PDF shows File_PDF; PNG the image supertype's
  // File_Image_1; octet-stream the generic file icon File_Generic (of the
  // supertype application); text/x-unknown text's File_Text; the unknown
  // supertype and its type have none (not_found). The icons that are there
  // but cannot be drawn into the invalid bitmap give invalid_argument, the
  // error of get_vector_icon() (it was not_found; API consistency analysis
  // 2026-12-16T15-02-14, finding 63).
  // Why it matters: This is how Haiku's Tracker finds a type's icon
  // (BNodeInfo::GetTrackerIcon()); most types have none of their own.
  //
  // Given
  const InstalledRenderer renderer;
  const IconDirectory directory(LIBNGUI_HAIKU_ICONS_DIR);
  const auto icon_of = [](std::string_view type) -> std::optional<gfx::Bitmap> {
    gfx::Bitmap icon({0, 0, 32, 32}, gfx::ColorSpace::rgba32);
    if (!gfx::IconUtils::get_type_icon(MimeType(type), icon).has_value()) {
      return std::nullopt;
    }
    return icon;
  };

  // When
  const auto pdf = icon_of("application/pdf");
  const auto png = icon_of("image/png");
  const auto file = icon_of(file_mime_type);
  const auto text = icon_of("text/x-unknown");

  // Then
  ASSERT_TRUE(pdf && png && file && text);
  // NOLINTBEGIN(bugprone-unchecked-optional-access): asserted above
  EXPECT_TRUE(shows_icon(*pdf, "File_PDF"));
  EXPECT_TRUE(shows_icon(*png, "File_Image_1"));
  EXPECT_TRUE(shows_icon(*file, "File_Generic"));
  EXPECT_TRUE(shows_icon(*text, "File_Text"));
  // NOLINTEND(bugprone-unchecked-optional-access)
  gfx::Bitmap invalid({0, 0, 0, 0}, gfx::ColorSpace::rgba32);
  EXPECT_EQ(gfx::IconUtils::get_type_icon(MimeType("x-unknown/y"), invalid)
                .error()
                .code,
            ErrorCode::not_found);
  EXPECT_EQ(gfx::IconUtils::get_type_icon(MimeType("application/pdf"), invalid)
                .error()
                .code,
            ErrorCode::invalid_argument);
  EXPECT_EQ(gfx::IconUtils::get_type_icon(MimeType("image/png"), invalid)
                .error()
                .code,
            ErrorCode::invalid_argument);
  EXPECT_FALSE(icon_of("x-unknown/y").has_value());
  EXPECT_FALSE(icon_of("x-unknown").has_value());
}

TEST(IconUtilsTest, FilesShowTheIconsTrackerShows) {
  // What is tested: get_file_icon() in a temporary folder for: a folder, a
  // zip file, a file without extension, a program (on POSIX a file its
  // owner may run, on Windows tool.exe), a link to the zip file and one
  // to nothing (where links can be made), the root of the file system,
  // and a path that does not exist.
  // Success criteria: Folder_generic, File_Archive_ZIP, File_Generic,
  // App_Generic_2, the zip icon for the link, File_Broken_Link for the
  // dangling one, Device_Volume for the root; not_found for the missing
  // path.
  // Why it matters: A file list in an application shows each file with
  // the icon Haiku's Tracker would show; NewGUI has neither types in
  // attributes nor sniffing, so the kind of file and its name decide.
  //
  // Given
  const InstalledRenderer renderer;
  const IconDirectory directory(LIBNGUI_HAIKU_ICONS_DIR);
  const std::filesystem::path folder =
      std::filesystem::temp_directory_path() /
      ("ngui-file-icons-" +
       std::to_string(::testing::UnitTest::GetInstance()->random_seed()));
  std::filesystem::remove_all(folder);
  std::filesystem::create_directories(folder / "sub");
  const auto touch = [&folder](const char* name) {
    std::ofstream(folder / name) << "x";
    return folder / name;
  };
  const std::filesystem::path zip = touch("a.zip");
  touch("notes");
#if LIBNGUI_IS(OS_WINDOWS)
  const std::filesystem::path program = touch("tool.exe");
#else
  const std::filesystem::path program = touch("tool");
  std::filesystem::permissions(program, std::filesystem::perms::owner_exec,
                               std::filesystem::perm_options::add);
#endif
  std::error_code link_error;
  std::filesystem::create_symlink(zip, folder / "link", link_error);
  if (!link_error) {
    std::filesystem::create_symlink(folder / "gone", folder / "dangling",
                                    link_error);
  }
  const auto shows = [](const std::filesystem::path& path,
                        std::string_view name) {
    gfx::Bitmap icon({0, 0, 32, 32}, gfx::ColorSpace::rgba32);
    return gfx::IconUtils::get_file_icon(path, icon).has_value() &&
           shows_icon(icon, name);
  };

  // Then
  EXPECT_TRUE(shows(folder / "sub", "Folder_generic"));
  EXPECT_TRUE(shows(zip, "File_Archive_ZIP"));
  EXPECT_TRUE(shows(folder / "notes", "File_Generic"));
  EXPECT_TRUE(shows(program, "App_Generic_2"));
  if (!link_error) {
    EXPECT_TRUE(shows(folder / "link", "File_Archive_ZIP"));
    EXPECT_TRUE(shows(folder / "dangling", "File_Broken_Link"));
  }
  EXPECT_TRUE(shows(folder.root_path(), "Device_Volume"));
  gfx::Bitmap icon({0, 0, 32, 32}, gfx::ColorSpace::rgba32);
  const auto missing = gfx::IconUtils::get_file_icon("/no/such/file.zip", icon);
  ASSERT_FALSE(missing.has_value());
  EXPECT_EQ(missing.error().code, ErrorCode::not_found);
  std::filesystem::remove_all(folder);
}

TEST(IconUtilsTest, NamesThatAreNoUtf8FindNoIcon) {
  // What is tested: get_system_icon() of "Folder_\xFF", with Haiku's icons
  // installed; the bytes are no UTF-8.
  // Success criteria: It is not_found; nothing is thrown.
  // Why it matters: Open question Q1 of the defect analysis of 2026-11-30: the
  // names reached std::filesystem::path, which MSVC lets throw for text that is
  // no UTF-8; an exception escaped the icon functions under Windows.
  // get_file_icon() takes a std::filesystem::path now (API consistency
  // analysis 2026-12-16T15-02-14, finding 69): the caller makes it.
  //
  // Given
  const InstalledRenderer renderer;
  const IconDirectory directory(LIBNGUI_HAIKU_ICONS_DIR);
  gfx::Bitmap icon({0, 0, 32, 32}, gfx::ColorSpace::rgba32);

  // When
  const auto system = gfx::IconUtils::get_system_icon("Folder_\xFF", icon);

  // Then
  ASSERT_FALSE(system.has_value());
  EXPECT_EQ(system.error().code, ErrorCode::not_found);
}

// A renderer that only draws: it paints every pixel opaque green.
class GreenRenderer : public gfx::VectorIconRenderer {
 public:
  GreenRenderer() = default;

  std::expected<void, Error> render(std::span<const std::byte> icon,
                                    gfx::Bitmap& result) const override {
    if (icon.empty()) {
      return failure(ErrorCode::bad_data, "no icon");
    }
    const std::span<std::uint8_t> bits = result.bits();
    for (std::size_t at = 0; at + 3 < bits.size(); at += 4) {
      bits[at] = 0;
      bits[at + 1] = 255;
      bits[at + 2] = 0;
      bits[at + 3] = 255;
    }
    return {};
  }
};

TEST(IconUtilsTest, ARendererNeedsOnlyToDraw) {
  // What is tested: A renderer that implements only render(): its
  // intrinsic_size() and circle_center(), and get_vector_icon() through it
  // into a B_GRAY8 bitmap, with an icon it draws and one it refuses.
  // Success criteria: intrinsic_size() and circle_center() are
  // not_supported; the gray bitmap gets the brightness of green (149) in
  // every pixel; the refused icon's error (bad_data) reaches the caller.
  // Why it matters: Applications may install their own renderer
  // (VectorIconRenderer::set_default()); the other two methods have
  // defaults, and bitmaps in other color spaces are drawn through a
  // B_RGBA32 one.
  //
  // Given
  const GreenRenderer green;
  const test::ScopedDefault<gfx::VectorIconRenderer> scoped_renderer(&green);
  gfx::Bitmap gray({0, 0, 4, 4}, gfx::ColorSpace::gray8);
  gfx::Bitmap refused({0, 0, 4, 4}, gfx::ColorSpace::gray8);

  // When
  const auto size = green.intrinsic_size(bytes(red_square));
  const auto center = green.circle_center(bytes(red_square), "dot", {4, 4});
  const auto drawn = gfx::IconUtils::get_vector_icon(bytes(red_square), gray);
  const auto refusal = gfx::IconUtils::get_vector_icon({}, refused);

  // Then
  ASSERT_FALSE(size.has_value());
  EXPECT_EQ(size.error().code, ErrorCode::not_supported);
  ASSERT_FALSE(center.has_value());
  EXPECT_EQ(center.error().code, ErrorCode::not_supported);
  EXPECT_TRUE(drawn.has_value());
  EXPECT_EQ(gray.bits()[0], 149);
  EXPECT_EQ(gray.bits()[static_cast<std::size_t>(3 * gray.bytes_per_row()) + 3],
            149);
  ASSERT_FALSE(refusal.has_value());
  EXPECT_EQ(refusal.error().code, ErrorCode::bad_data);
}

TEST(IconUtilsTest, FilesThatAreNoIconsAreNotRead) {
  // What is tested: system_icon_data() in an icon directory with a
  // directory named like an icon, an empty icon file, one of 5 MB and a
  // valid one.
  // Success criteria: Only the valid one gives data; the directory, the
  // empty and the oversized file give none.
  // Why it matters: The icon directory is the user's (NGUI_ICON_DIR); a
  // name must not make the library read a huge file into memory or
  // something that is no file.
  //
  // Given
  const std::filesystem::path folder =
      std::filesystem::temp_directory_path() /
      ("ngui-odd-icons-" +
       std::to_string(::testing::UnitTest::GetInstance()->random_seed()));
  std::filesystem::remove_all(folder);
  std::filesystem::create_directories(folder / "Folder.svg");
  std::ofstream(folder / "Empty.svg").close();
  std::ofstream(folder / "Huge.svg").close();
  std::filesystem::resize_file(folder / "Huge.svg", std::uintmax_t{5} << 20U);
  std::ofstream(folder / "Good.svg", std::ios::binary) << red_square;
  const IconDirectory directory(folder);

  // When
  const bool folder_read = !gfx::IconUtils::system_icon_data("Folder").empty();
  const bool empty_read = !gfx::IconUtils::system_icon_data("Empty").empty();
  const bool huge_read = !gfx::IconUtils::system_icon_data("Huge").empty();
  const std::span<const std::byte> good =
      gfx::IconUtils::system_icon_data("Good");

  // Then
  EXPECT_FALSE(folder_read);
  EXPECT_FALSE(empty_read);
  EXPECT_FALSE(huge_read);
  EXPECT_EQ(good.size(), red_square.size());
  std::error_code ignored;
  std::filesystem::remove_all(folder, ignored);
}

// An SVG of 10 × 10 with a circle of radius 0 at (\a cx, \a cy), as written,
// under \a transform.
std::string dot(std::string_view cx, std::string_view cy,
                std::string_view transform = "") {
  return std::string(R"(<svg xmlns="http://www.w3.org/2000/svg" width="10")"
                     R"( height="10"><circle id="dot" r="0" cx=")") +
         std::string(cx) + R"(" cy=")" + std::string(cy) + R"(" transform=")" +
         std::string(transform) + R"("/></svg>)";
}

TEST(IconUtilsTest, CircleCentersAreReadAsSvgNumbers) {
  // What is tested: LunaSvgRenderer::circle_center() of circles of radius
  // 0 whose center is written with white space, a plus sign, "px", a
  // decimal point first, exponents with and without a sign; written as
  // something that is no user unit ("2em", "1.2.3", "3e", "-", "1e31");
  // moved beyond float by a transform; and asked for bitmaps of no size,
  // of a NaN size and of a size beyond int.
  // Success criteria: The numbers give their value in the bitmap of
  // 10 × 10 ((2, 2.5) for " 2 " and "+2.5px", (0.5, 30) for ".5" and
  // "3e1", (0.3, 10) for "3E-1" and "1e+1"); the others are bad_data; the
  // sizes are invalid_argument.
  // Why it matters: A cursor's hot spot is such a circle (Cursor::from_svg());
  // SVG numbers must be read without the locale, and a center that cannot
  // be told must be an error, not a wrong hot spot.
  //
  // Given
  const svg::LunaSvgRenderer renderer;
  const auto center = [&renderer](const std::string& svg,
                                  gfx::Size size = {10, 10}) {
    return renderer.circle_center(bytes(svg), "dot", size);
  };
  const auto code_of = [](const auto& result) {
    return result.has_value() ? std::optional<ErrorCode>()
                              : result.error().code;
  };
  const auto point_of = [](const auto& result) {
    return result.has_value() && result->has_value() ? **result
                                                     : gfx::Point{-1, -1};
  };
  const float nan = std::numeric_limits<float>::quiet_NaN();

  // When / Then
  EXPECT_EQ(point_of(center(dot(" 2 ", "+2.5px"))), (gfx::Point{2, 2.5F}));
  EXPECT_EQ(point_of(center(dot(".5", "3e1"))), (gfx::Point{0.5F, 30}));
  EXPECT_EQ(point_of(center(dot("3E-1", "1e+1"))), (gfx::Point{0.3F, 10}));
  for (const std::string_view bad : {"2em", "1.2.3", "3e", "-", "1e31"}) {
    EXPECT_EQ(code_of(center(dot(bad, "1"))), ErrorCode::bad_data) << bad;
  }
  EXPECT_EQ(code_of(center(dot("1e20", "1", "scale(1e30)"))),
            ErrorCode::bad_data);
  EXPECT_EQ(code_of(center(dot("1", "1"), {0, 10})),
            ErrorCode::invalid_argument);
  EXPECT_EQ(code_of(center(dot("1", "1"), {10, nan})),
            ErrorCode::invalid_argument);
  EXPECT_EQ(code_of(center(dot("1", "1"), {3e9F, 10})),
            ErrorCode::invalid_argument);
  EXPECT_EQ(code_of(center(dot("1", "1"), {10, 3e9F})),
            ErrorCode::invalid_argument);
  EXPECT_EQ(code_of(renderer.circle_center({}, "dot", {10, 10})),
            ErrorCode::bad_data);
}

TEST(IconUtilsTest, NestedSvgElementsAreCounted) {
  // What is tested: intrinsic_size() and render() of an SVG with nine
  // nested <svg> elements, and of one with eight and names that only
  // start like it ("<svgA", "<svg1", "<svg_", "<svg:", "<svg-", "<svg.",
  // "<svgz") in a comment; intrinsic_size() of nothing.
  // Success criteria: Nine <svg> elements are bad_data for both; the
  // other names do not count, so eight elements and the comment are read
  // (10 × 10) and drawn; nothing is bad_data.
  // Why it matters: lunasvg's work grows exponentially with nested <svg>
  // elements (found by the fuzz target SvgCursor); the count must not
  // refuse icons for names that merely start with "svg".
  //
  // Given
  const svg::LunaSvgRenderer renderer;
  const auto nested = [](int count, std::string_view comment) {
    std::string text = std::string("<!--") + std::string(comment) + "-->";
    for (int i = 0; i < count; i++) {
      text += R"(<svg xmlns="http://www.w3.org/2000/svg" width="10")"
              R"( height="10">)";
    }
    text += R"(<rect width="10" height="10" fill="#ff0000"/>)";
    for (int i = 0; i < count; i++) {
      text += "</svg>";
    }
    return text;
  };
  const std::string nine = nested(9, "");
  const std::string eight =
      nested(8, "<svgA <svg1 <svg_ <svg: <svg- <svg. <svgz");
  gfx::Bitmap bitmap({0, 0, 10, 10}, gfx::ColorSpace::rgba32);
  gfx::Bitmap refused({0, 0, 10, 10}, gfx::ColorSpace::rgba32);

  // When
  const auto nine_size = renderer.intrinsic_size(bytes(nine));
  const auto nine_drawn = renderer.render(bytes(nine), refused);
  const auto eight_size = renderer.intrinsic_size(bytes(eight));
  const auto eight_drawn = renderer.render(bytes(eight), bitmap);
  const auto empty_size = renderer.intrinsic_size({});

  // Then
  ASSERT_FALSE(nine_size.has_value());
  EXPECT_EQ(nine_size.error().code, ErrorCode::bad_data);
  ASSERT_FALSE(nine_drawn.has_value());
  EXPECT_EQ(nine_drawn.error().code, ErrorCode::bad_data);
  ASSERT_TRUE(eight_size.has_value()) << eight_size.error().message;
  EXPECT_EQ(*eight_size, (gfx::Size{10, 10}));
  EXPECT_TRUE(eight_drawn.has_value());
  EXPECT_EQ(pixel(bitmap, 5, 5), (std::array<std::uint8_t, 4>{0, 0, 255, 255}));
  ASSERT_FALSE(empty_size.has_value());
  EXPECT_EQ(empty_size.error().code, ErrorCode::bad_data);
}

TEST(IconUtilsTest, SvgElementsAMediaQueryLeavesBehindAreCounted) {
  // What is tested: render() of an SVG in which each of ten nested elements
  // stands as "<", a media query, "svg>": taking the queries out makes <svg>
  // elements of them.
  // Success criteria: It is bad_data, as nested <svg> elements in the text
  // itself are.
  // Why it matters: The elements were counted before the queries were taken
  // out only, and lunasvg's work grows exponentially with them (defect
  // analysis 2026-12-23T20-33-14, finding 10).
  //
  // Given
  const svg::LunaSvgRenderer renderer;
  std::string text =
      R"(<svg xmlns="http://www.w3.org/2000/svg" width="10" height="10">)"
      "<!--x--@media all{>}";
  for (int i = 0; i < 10; i++) {
    text += "<@media all{svg}>";
  }
  for (int i = 0; i < 10; i++) {
    text += "</@media all{svg}>";
  }
  text += "<!-- --></svg>";
  gfx::Bitmap bitmap({0, 0, 10, 10}, gfx::ColorSpace::rgba32);

  // When
  const auto drawn = renderer.render(bytes(text), bitmap);

  // Then
  ASSERT_FALSE(drawn.has_value());
  EXPECT_EQ(drawn.error().code, ErrorCode::bad_data);
}

}  // namespace
