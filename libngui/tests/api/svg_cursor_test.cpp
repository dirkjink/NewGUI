/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/bytes.hpp"
#include "support/scoped_default.hpp"
#include <libngui/cursor.hpp>
#include <libngui/error.hpp>
#include <libngui/gfx/icon_utils.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/svg/lunasvg_renderer.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <future>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>

namespace {

using namespace ngui;

std::span<const std::byte> bytes(std::string_view text) {
  return ngui::test::bytes_of<std::byte>(text);
}

// A cursor as Haiku's: 22 × 22 pixels on a view box of 44 units, a black
// triangle from the top left, its tip the hot spot at the pixel (1, 1).
constexpr std::string_view arrow =
    R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="22" height="22" viewBox="0 0 44 44">
<path d="M2 2L2 34L24 24Z" fill="#000000"/>
<circle id="ngui.hotspot" cx="2" cy="2" r="0"/>
</svg>)svg";

// The same arrow without the circle.
constexpr std::string_view arrow_without_hotspot =
    R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="22" height="22" viewBox="0 0 44 44">
<path d="M2 2L2 34L24 24Z" fill="#000000"/>
</svg>)svg";

// Installs a renderer for the life of the object.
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

TEST(SvgCursorTest, TheRendererFindsTheCircleThroughEveryTransform) {
  // What is tested: intrinsic_size() and circle_center() of the lunasvg
  // renderer: a circle at (2, 4) on a view box of 44 units drawn at 22
  // pixels, in bitmaps of 22 × 22, 44 × 44 and 44 × 22; inside a group
  // moved by (10, 6); with "px", an exponent and white space; no such
  // element; a center in percent or no number; an SVG without size.
  // Success criteria: The size is 22 × 22. The center is (1, 2) at 22 ×
  // 22, (2, 4) at 44 × 44 and (12, 2) at 44 × 22 (fitted evenly and
  // centered, as render() draws), (6, 5) in the moved group; "2px",
  // " 2e0 " and "4" give (1, 2); a missing element gives nullopt; percent
  // and "abc" give bad_data, as does an SVG without size.
  // Why it matters: A cursor's hot spot must land on the pixel the SVG
  // marks, at any size the cursor is drawn.
  //
  // Given
  const svg::LunaSvgRenderer renderer;
  const auto svg_with = [](std::string_view inside) {
    return std::string(
               R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="22" )svg"
               R"svg(height="22" viewBox="0 0 44 44">)svg") +
           std::string(inside) + "</svg>";
  };
  const std::string plain =
      svg_with(R"svg(<circle id="ngui.hotspot" cx="2" cy="4" r="0"/>)svg");
  const std::string grouped =
      svg_with(R"svg(<g transform="translate(10 6)">)svg"
               R"svg(<circle id="ngui.hotspot" cx="2" cy="4" r="0"/></g>)svg");
  const std::string units = svg_with(
      R"svg(<circle id="ngui.hotspot" cx="2px" cy=" 4e0 " r="0"/>)svg");
  const std::string percent =
      svg_with(R"svg(<circle id="ngui.hotspot" cx="10%" cy="4" r="0"/>)svg");
  const std::string no_number =
      svg_with(R"svg(<circle id="ngui.hotspot" cx="abc" cy="4" r="0"/>)svg");
  const std::string sizeless =
      R"svg(<svg xmlns="http://www.w3.org/2000/svg"></svg>)svg";

  // When
  const auto size = renderer.intrinsic_size(bytes(plain));
  const auto at22 =
      renderer.circle_center(bytes(plain), "ngui.hotspot", {22, 22});
  const auto at44 =
      renderer.circle_center(bytes(plain), "ngui.hotspot", {44, 44});
  const auto wide =
      renderer.circle_center(bytes(plain), "ngui.hotspot", {44, 22});
  const auto moved =
      renderer.circle_center(bytes(grouped), "ngui.hotspot", {22, 22});
  const auto with_units =
      renderer.circle_center(bytes(units), "ngui.hotspot", {22, 22});
  const auto missing = renderer.circle_center(bytes(plain), "other", {22, 22});
  const auto in_percent =
      renderer.circle_center(bytes(percent), "ngui.hotspot", {22, 22});
  const auto not_a_number =
      renderer.circle_center(bytes(no_number), "ngui.hotspot", {22, 22});
  const auto without_size = renderer.intrinsic_size(bytes(sizeless));

  // Then
  ASSERT_TRUE(size.has_value());
  EXPECT_EQ(*size, (gfx::Size{22, 22}));
  ASSERT_TRUE(at22.has_value() && at22->has_value());
  // NOLINTBEGIN(bugprone-unchecked-optional-access): ASSERT_TRUE checked them
  // above
  EXPECT_EQ(**at22, (gfx::Point{1, 2}));
  ASSERT_TRUE(at44.has_value() && at44->has_value());
  EXPECT_EQ(**at44, (gfx::Point{2, 4}));
  ASSERT_TRUE(wide.has_value() && wide->has_value());
  EXPECT_EQ(**wide, (gfx::Point{12, 2}));
  ASSERT_TRUE(moved.has_value() && moved->has_value());
  EXPECT_EQ(**moved, (gfx::Point{6, 5}));
  ASSERT_TRUE(with_units.has_value() && with_units->has_value());
  EXPECT_EQ(**with_units, (gfx::Point{1, 2}));
  // NOLINTEND(bugprone-unchecked-optional-access)
  ASSERT_TRUE(missing.has_value());
  EXPECT_FALSE(missing->has_value());
  ASSERT_FALSE(in_percent.has_value());
  EXPECT_EQ(in_percent.error().code, ErrorCode::bad_data);
  ASSERT_FALSE(not_a_number.has_value());
  EXPECT_EQ(not_a_number.error().code, ErrorCode::bad_data);
  ASSERT_FALSE(without_size.has_value());
  EXPECT_EQ(without_size.error().code, ErrorCode::bad_data);
}

TEST(SvgCursorTest, TheRendererFindsACircleWithARadiusByItsBox) {
  // What is tested: circle_center() of the lunasvg renderer for circles
  // with a radius, on a view box of 44 units drawn at 22 pixels into a
  // bitmap of 22 × 22: at (2, 4) with r="0.5" and fill="none"; with a
  // stroke 3 units wide; inside a group rotated by 90° around (22, 22);
  // with cx and cy in percent; clipped by a clip path of its own; inside
  // a group with that clip path; an ellipse in its place.
  // Success criteria: The plain and the stroked circle give (1, 2), as
  // r="0" does; the rotated one (20, 1); 25 % and 50 % give (5.5, 11);
  // the circle in the clipped group (1, 2); the clipped circle and the
  // ellipse give bad_data.
  // Why it matters: A circle with a radius can be picked and moved in an
  // SVG editor; its center must not depend on how it is drawn, and a box
  // whose center is not the circle's must not set the hot spot.
  //
  // Given
  const svg::LunaSvgRenderer renderer;
  const auto svg_with = [](std::string_view inside) {
    return std::string(
               R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="22" )svg"
               R"svg(height="22" viewBox="0 0 44 44">)svg") +
           std::string(inside) + "</svg>";
  };
  const std::string plain =
      svg_with(R"svg(<circle id="ngui.hotspot" cx="2" cy="4" r="0.5" )svg"
               R"svg(fill="none"/>)svg");
  const std::string stroked = svg_with(
      R"svg(<circle id="ngui.hotspot" cx="2" cy="4" r="1" fill="none" )svg"
      R"svg(stroke="black" stroke-width="3"/>)svg");
  const std::string rotated = svg_with(
      R"svg(<g transform="rotate(90 22 22)"><circle id="ngui.hotspot" )svg"
      R"svg(cx="2" cy="4" r="1" fill="none"/></g>)svg");
  const std::string percent =
      svg_with(R"svg(<circle id="ngui.hotspot" cx="25%" cy="50%" r="1" )svg"
               R"svg(fill="none"/>)svg");
  const std::string clipped = svg_with(
      R"svg(<clipPath id="cut"><rect width="3" height="10"/></clipPath>)svg"
      R"svg(<circle id="ngui.hotspot" cx="2" cy="4" r="2" fill="none" )svg"
      R"svg(clip-path="url(#cut)"/>)svg");
  const std::string group_clipped = svg_with(
      R"svg(<clipPath id="cut"><rect width="3" height="10"/></clipPath>)svg"
      R"svg(<g clip-path="url(#cut)"><circle id="ngui.hotspot" cx="2" )svg"
      R"svg(cy="4" r="2" fill="none"/></g>)svg");
  const std::string ellipse = svg_with(
      R"svg(<ellipse id="ngui.hotspot" cx="2" cy="4" rx="2" ry="1" )svg"
      R"svg(fill="none"/>)svg");

  // When
  const auto at_plain =
      renderer.circle_center(bytes(plain), "ngui.hotspot", {22, 22});
  const auto at_stroked =
      renderer.circle_center(bytes(stroked), "ngui.hotspot", {22, 22});
  const auto at_rotated =
      renderer.circle_center(bytes(rotated), "ngui.hotspot", {22, 22});
  const auto at_percent =
      renderer.circle_center(bytes(percent), "ngui.hotspot", {22, 22});
  const auto at_clipped =
      renderer.circle_center(bytes(clipped), "ngui.hotspot", {22, 22});
  const auto at_group_clipped =
      renderer.circle_center(bytes(group_clipped), "ngui.hotspot", {22, 22});
  const auto at_ellipse =
      renderer.circle_center(bytes(ellipse), "ngui.hotspot", {22, 22});

  // Then
  ASSERT_TRUE(at_plain.has_value() && at_plain->has_value());
  ASSERT_TRUE(at_stroked.has_value() && at_stroked->has_value());
  ASSERT_TRUE(at_rotated.has_value() && at_rotated->has_value());
  ASSERT_TRUE(at_percent.has_value() && at_percent->has_value());
  ASSERT_TRUE(at_group_clipped.has_value() && at_group_clipped->has_value());
  // NOLINTBEGIN(bugprone-unchecked-optional-access): ASSERT_TRUE checked them
  // above
  EXPECT_FLOAT_EQ((*at_plain)->x, 1);
  EXPECT_FLOAT_EQ((*at_plain)->y, 2);
  EXPECT_FLOAT_EQ((*at_stroked)->x, 1);
  EXPECT_FLOAT_EQ((*at_stroked)->y, 2);
  EXPECT_NEAR((*at_rotated)->x, 20, 1e-4);
  EXPECT_NEAR((*at_rotated)->y, 1, 1e-4);
  EXPECT_FLOAT_EQ((*at_percent)->x, 5.5F);
  EXPECT_FLOAT_EQ((*at_percent)->y, 11);
  EXPECT_FLOAT_EQ((*at_group_clipped)->x, 1);
  EXPECT_FLOAT_EQ((*at_group_clipped)->y, 2);
  // NOLINTEND(bugprone-unchecked-optional-access)
  ASSERT_FALSE(at_clipped.has_value());
  EXPECT_EQ(at_clipped.error().code, ErrorCode::bad_data);
  ASSERT_FALSE(at_ellipse.has_value());
  EXPECT_EQ(at_ellipse.error().code, ErrorCode::bad_data);
}

TEST(SvgCursorTest, TheCircleCenterNeedsTheSizeOfABitmap) {
  // What is tested: circle_center() of the arrow for the sizes NaN × NaN,
  // 3e9 × 22, 22 × 0.5, 22 × -1 and 1 × 1.
  // Success criteria: NaN, 3e9 (beyond int), below 1 and negative are
  // invalid_argument; 1 × 1 gives a center.
  // Why it matters: The size was cast to int unchecked, which is
  // undefined for NaN and beyond int; on x86 it gave a center far
  // outside.
  //
  // Given
  const svg::LunaSvgRenderer renderer;
  constexpr float na_n = std::numeric_limits<float>::quiet_NaN();

  // When
  const auto undefined =
      renderer.circle_center(bytes(arrow), "ngui.hotspot", {na_n, na_n});
  const auto huge =
      renderer.circle_center(bytes(arrow), "ngui.hotspot", {3e9F, 22});
  const auto thin =
      renderer.circle_center(bytes(arrow), "ngui.hotspot", {22, 0.5F});
  const auto negative =
      renderer.circle_center(bytes(arrow), "ngui.hotspot", {22, -1});
  const auto tiny =
      renderer.circle_center(bytes(arrow), "ngui.hotspot", {1, 1});

  // Then
  for (const auto* wrong : {&undefined, &huge, &thin, &negative}) {
    ASSERT_FALSE(wrong->has_value());
    EXPECT_EQ(wrong->error().code, ErrorCode::invalid_argument);
  }
  ASSERT_TRUE(tiny.has_value() && tiny->has_value());
}

TEST(SvgCursorTest, ACursorFromSvgHasTheHotspotTheSvgMarks) {
  // What is tested: Cursor::from_svg() of a 22-pixel arrow whose circle
  // "ngui.hotspot" lies at (2, 2) on a view box of 44 units, at scale 1
  // and 2; the same arrow without the circle.
  // Success criteria: At scale 1 the image is 22 × 22 with the hot spot at
  // (1, 1), at scale 2 44 × 44 at (2, 2); the arrow is drawn (the pixel
  // at (2, 4) is opaque black, the far corner transparent); the circle
  // of radius 0 draws nothing (both images are equal); without the circle
  // the hot spot is (0, 0).
  // Why it matters: The SVG alone describes the cursor, artwork and hot
  // spot, at every screen density.
  //
  // Given
  const InstalledRenderer renderer;

  // When
  const std::expected<Cursor, Error> at1 = Cursor::from_svg(bytes(arrow));
  const std::expected<Cursor, Error> at2 = Cursor::from_svg(bytes(arrow), 2);
  const std::expected<Cursor, Error> without =
      Cursor::from_svg(bytes(arrow_without_hotspot));

  // Then
  ASSERT_TRUE(at1.has_value());
  ASSERT_TRUE(at2.has_value());
  ASSERT_TRUE(without.has_value());
  const platform::extension::CursorImage* small = at1->shape().image.get();
  const platform::extension::CursorImage* large = at2->shape().image.get();
  const platform::extension::CursorImage* plain = without->shape().image.get();
  ASSERT_NE(small, nullptr);
  ASSERT_NE(large, nullptr);
  ASSERT_NE(plain, nullptr);
  EXPECT_EQ(small->width, 22);
  EXPECT_EQ(small->height, 22);
  EXPECT_EQ(small->hotspot, (gfx::Point{1, 1}));
  EXPECT_EQ(large->width, 44);
  EXPECT_EQ(large->height, 44);
  EXPECT_EQ(large->hotspot, (gfx::Point{2, 2}));
  const auto pixel = [](const platform::extension::CursorImage& image, int x,
                        int y) {
    const std::size_t at =
        (static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) +
         static_cast<std::size_t>(x)) *
        4;
    return std::array<std::uint8_t, 4>{image.rgba[at], image.rgba[at + 1],
                                       image.rgba[at + 2], image.rgba[at + 3]};
  };
  EXPECT_EQ(pixel(*small, 2, 4), (std::array<std::uint8_t, 4>{0, 0, 0, 255}));
  EXPECT_EQ(pixel(*small, 21, 21)[3], 0);
  EXPECT_EQ(small->rgba, plain->rgba);
  EXPECT_EQ(plain->hotspot, (gfx::Point{0, 0}));
}

TEST(SvgCursorTest, CursorsFromSvgRefuseWhatTheyCannotDraw) {
  // What is tested: Cursor::from_svg() without a renderer, with the scale
  // 0 and NaN, with an SVG larger than svg_max_size, with bytes that are
  // no SVG and with a hot spot in percent.
  // Success criteria: not_supported without a renderer; invalid_argument
  // for the scales and the size; bad_data for the bytes and the hot spot.
  // Why it matters: A cursor file comes from outside the program; a bad
  // one must give an error, not a crash or a huge bitmap.
  //
  // Given
  const std::string huge =
      R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="4000" )svg"
      R"svg(height="4000"></svg>)svg";
  const std::string percent =
      R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="22" )svg"
      R"svg(height="22"><circle id="ngui.hotspot" cx="5%" cy="0" r="0"/></svg>)svg";

  // When
  const auto without_renderer = Cursor::from_svg(bytes(arrow));
  std::optional<ErrorCode> zero;
  std::optional<ErrorCode> not_a_number;
  std::optional<ErrorCode> too_large;
  std::optional<ErrorCode> no_svg;
  std::optional<ErrorCode> in_percent;
  {
    const InstalledRenderer renderer;
    const auto code = [](const std::expected<Cursor, Error>& cursor) {
      return cursor.has_value() ? std::nullopt
                                : std::optional(cursor.error().code);
    };
    zero = code(Cursor::from_svg(bytes(arrow), 0));
    not_a_number = code(Cursor::from_svg(
        bytes(arrow), std::numeric_limits<float>::quiet_NaN()));
    too_large = code(Cursor::from_svg(bytes(huge)));
    no_svg = code(Cursor::from_svg(bytes("no svg")));
    in_percent = code(Cursor::from_svg(bytes(percent)));
  }

  // Then
  ASSERT_FALSE(without_renderer.has_value());
  EXPECT_EQ(without_renderer.error().code, ErrorCode::not_supported);
  EXPECT_EQ(zero, ErrorCode::invalid_argument);
  EXPECT_EQ(not_a_number, ErrorCode::invalid_argument);
  EXPECT_EQ(too_large, ErrorCode::invalid_argument);
  EXPECT_EQ(no_svg, ErrorCode::bad_data);
  EXPECT_EQ(in_percent, ErrorCode::bad_data);
}

TEST(SvgCursorTest, UseElementsThatMultiplyAreLimited) {
  // What is tested: Cursor::from_svg(), on a thread of its own, of an SVG of
  // under 2 KB with nine groups, each of ten <use> elements of the group
  // before it; and of one whose square is drawn by a <use> of a <use>.
  // Success criteria: The first is done within 10 seconds (well under one);
  // the second is a cursor whose image is not empty.
  // Why it matters: lunasvg copies the element a <use> refers to, and the
  // copies of its <use> elements copy theirs: 10^9 elements here, which take
  // the memory of the machine. Cursors and icons come from themes of any
  // origin.
  //
  // Given
  constexpr std::string_view start =
      R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="22" )svg"
      R"svg(height="22" viewBox="0 0 44 44">)svg"
      R"svg(<circle id="ngui.hotspot" cx="2" cy="2" r="0"/>)svg";
  std::string multiplied =
      std::string(start) +
      R"svg(<g id="g0"><rect width="4" height="4"/></g>)svg";
  for (int level = 1; level <= 9; level++) {
    multiplied += "<g id=\"g" + std::to_string(level) + "\">";
    for (int i = 0; i < 10; i++) {
      multiplied += "<use href=\"#g" + std::to_string(level - 1) + "\"/>";
    }
    multiplied += "</g>";
  }
  multiplied += "</svg>";
  const std::string plain =
      std::string(start) +
      R"svg(<defs><rect id="a" width="40" height="40"/>)svg"
      R"svg(<g id="b"><use href="#a"/></g></defs><use href="#b"/></svg>)svg";
  // for the life of the program: a thread left running still draws with it
  static const svg::LunaSvgRenderer renderer;
  const test::ScopedDefault<gfx::VectorIconRenderer> scoped_renderer(&renderer);

  // When
  auto finished = std::make_shared<std::promise<void>>();
  const std::future<void> done = finished->get_future();
  std::thread([finished, multiplied] {
    (void)Cursor::from_svg(bytes(multiplied));
    finished->set_value();
  }).detach();
  const bool in_time =
      done.wait_for(std::chrono::seconds(10)) == std::future_status::ready;
  const auto cursor = Cursor::from_svg(bytes(plain));

  // Then
  ASSERT_TRUE(in_time) << "<use> elements multiplied for over 10 seconds";
  ASSERT_TRUE(cursor.has_value()) << cursor.error().message;
  ASSERT_NE(cursor->shape().image, nullptr);
  EXPECT_TRUE(std::ranges::any_of(cursor->shape().image->rgba,
                                  [](auto byte) { return byte != 0; }));
}

TEST(SvgCursorTest, NestedSvgElementsAreLimited) {
  // What is tested: Cursor::from_svg() of an SVG with 40 <svg> elements
  // nested in each other without a view box (under 500 bytes), on a
  // thread of its own, and of one with 8, the most it takes, around the
  // arrow.
  // Success criteria: The 40 are refused with bad_data within 10 seconds
  // (in microseconds); the 8 give a cursor with the arrow's hot spot.
  // Why it matters: lunasvg finds the viewport of each nested <svg> by
  // asking for the one around it twice, so its work doubles with every
  // level: 2^40 here. A cursor of 4 KB from the fuzz target SvgCursor
  // took two minutes; cursors and icons come from themes of any origin.
  //
  // Given
  const auto nested = [](int count, std::string_view content) {
    std::string svg =
        R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="22" )svg"
        R"svg(height="22" viewBox="0 0 44 44">)svg";
    for (int i = 1; i < count; i++) {
      svg += "<svg>";
    }
    svg += content;
    for (int i = 1; i < count; i++) {
      svg += "</svg>";
    }
    return svg + "</svg>";
  };
  const std::string deep = nested(40, R"svg(<rect width="4" height="4"/>)svg");
  const std::string allowed =
      nested(8, R"svg(<path d="M2 2L2 34L24 24Z"/>)svg"
                R"svg(<circle id="ngui.hotspot" cx="2" cy="2" r="0"/>)svg");
  // for the life of the program: a thread left running still draws with it
  static const svg::LunaSvgRenderer renderer;
  const test::ScopedDefault<gfx::VectorIconRenderer> scoped_renderer(&renderer);

  // When
  auto refused = std::make_shared<std::promise<std::optional<ErrorCode>>>();
  std::future<std::optional<ErrorCode>> deep_result = refused->get_future();
  std::thread([refused, deep] {
    const auto cursor = Cursor::from_svg(bytes(deep));
    refused->set_value(cursor.has_value() ? std::nullopt
                                          : std::optional(cursor.error().code));
  }).detach();
  const bool deep_done = deep_result.wait_for(std::chrono::seconds(10)) ==
                         std::future_status::ready;
  const auto cursor = Cursor::from_svg(bytes(allowed));

  // Then
  ASSERT_TRUE(deep_done)
      << "40 nested <svg> elements took longer than 10 seconds";
  EXPECT_EQ(deep_result.get(), ErrorCode::bad_data);
  ASSERT_TRUE(cursor.has_value()) << cursor.error().message;
  ASSERT_NE(cursor->shape().image, nullptr);
  EXPECT_EQ(cursor->shape().image->hotspot, (gfx::Point{1, 1}));
}

}  // namespace
