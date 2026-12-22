/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/rendered_with.hpp"
#include <libngui/error.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/blend2d_backend.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/image_registry.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/polygon.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/shape.hpp>
#include <libngui/test/image.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <future>
#include <ios>
#include <iterator>
#include <limits>
#include <memory>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace ngui::gfx;
using namespace ngui::test;

using Rendered = RenderedWith<Blend2DBackend>;

const Paint red_paint = {.color = {1, 0, 0, 1}};

TEST(Blend2DBackendTest, RectanglesFollowRuleA1) {
  // What is tested: fill_rect at scale 1 and at scale 1.5, with fractional
  // edges, through Canvas, DisplayList and the Blend2D backend.
  // Success criteria: Exactly the pixels between the rounded device edges
  // are red, without antialiasing: at scale 1.5 the rectangle [1, 3) maps
  // to device [2, 5) (1.5 rounds up to 2, 4.5 up to 5).
  // Why it matters: Rule A1 (specification 4.4): the bevels of the ported
  // looks are 1 px lines, which antialiasing or a different rounding would
  // blur or shift.
  //
  // Given
  Canvas canvas({0, 0, 10, 10});
  canvas.fill_rect({1, 1, 3, 3}, red_paint);
  const DisplayListRef list = canvas.finish();

  // When
  const Rendered plain(list, {10, 10});
  const Rendered scaled(list, {15, 15}, 1.5F);

  // Then
  EXPECT_EQ(plain.at(1, 1), opaque_red);
  EXPECT_EQ(plain.at(2, 2), opaque_red);
  EXPECT_EQ(plain.at(3, 3), opaque_white);
  EXPECT_EQ(plain.at(0, 0), opaque_white);
  EXPECT_EQ(scaled.at(1, 1), opaque_white);
  EXPECT_EQ(scaled.at(2, 2), opaque_red);
  EXPECT_EQ(scaled.at(4, 4), opaque_red);
  EXPECT_EQ(scaled.at(5, 5), opaque_white);
}

TEST(Blend2DBackendTest, FramesLieInsideTheRectangle) {
  // What is tested: stroke_rect with width 1 and width 2.
  // Success criteria: The frame covers exactly the outermost 1 or 2 pixel
  // rows and columns of the rectangle; inside it stays white.
  // Why it matters: Specification 6.1: the frame lies inside, flush with
  // the outer edge; Blend2D strokes centered, so the backend draws the
  // frame as four device rectangles (14.1).
  //
  // Given
  Canvas canvas({0, 0, 20, 10});
  canvas.stroke_rect({0, 0, 10, 10}, red_paint);
  canvas.stroke_rect({10, 0, 20, 10},
                     {.color = {0, 0, 1, 1}, .stroke_width = 2});
  const DisplayListRef list = canvas.finish();

  // When
  const Rendered rendered(list, {20, 10});

  // Then
  EXPECT_EQ(rendered.at(0, 0), opaque_red);
  EXPECT_EQ(rendered.at(9, 5), opaque_red);
  EXPECT_EQ(rendered.at(5, 9), opaque_red);
  EXPECT_EQ(rendered.at(1, 1), opaque_white);
  EXPECT_EQ(rendered.at(8, 8), opaque_white);
  EXPECT_EQ(rendered.at(11, 1), opaque_blue);
  EXPECT_EQ(rendered.at(12, 2), opaque_white);
  EXPECT_EQ(rendered.at(18, 8), opaque_blue);
}

TEST(Blend2DBackendTest, HugeCoordinatesAreClampedAsInSkia) {
  // What is tested: fill_rect from x -3e9 to 3e9 over the top half of a
  // 10 × 10 surface, and stroke_rect of the bottom half with a stroke
  // 3e9 wide.
  // Success criteria: Both cover their half of the surface: the device
  // coordinates are clamped to ±2^29 as in the Skia backend.
  // Why it matters: The device rectangle was cast to int unclamped, which
  // is undefined beyond int; on x86 both edges became -2^31 and the
  // rectangle vanished. The backends are to draw the same pixels
  // (conformance level C1x).
  //
  // Given
  Canvas canvas({0, 0, 10, 10});
  canvas.fill_rect({-3e9F, 0, 3e9F, 5}, red_paint);
  canvas.stroke_rect({0, 5, 10, 10},
                     {.color = {0, 0, 1, 1}, .stroke_width = 3e9F});
  const DisplayListRef list = canvas.finish();

  // When
  const Rendered rendered(list, {10, 10});

  // Then
  EXPECT_EQ(rendered.at(0, 0), opaque_red);
  EXPECT_EQ(rendered.at(9, 4), opaque_red);
  EXPECT_EQ(rendered.at(0, 5), opaque_blue);
  EXPECT_EQ(rendered.at(5, 7), opaque_blue);
  EXPECT_EQ(rendered.at(9, 9), opaque_blue);
}

TEST(Blend2DBackendTest, AxisParallelLinesFollowRuleA3) {
  // What is tested: draw_lines with a horizontal line through pixel centers
  // (as the compatibility layer passes Haiku's StrokeLine) with butt and
  // with square caps.
  // Success criteria: Width 1 at y = 2.5 covers exactly row 2; butt ends at
  // the end points, square extends half the width beyond both.
  // Why it matters: Rule A3 makes Haiku's 1 px lines pixel-exact; the
  // bevels of the BeOS look consist of them.
  //
  // Given
  const std::array<Line, 1> butt = {
      {{.p0 = {2.5F, 2.5F}, .p1 = {6.5F, 2.5F}, .color = {1, 0, 0, 1}}}};
  const std::array<Line, 1> square = {
      {{.p0 = {2.5F, 5.5F}, .p1 = {6.5F, 5.5F}, .color = {0, 0, 1, 1}}}};
  Canvas canvas({0, 0, 10, 10});
  canvas.draw_lines(butt, 1, Paint::Cap::butt);
  canvas.draw_lines(square, 1, Paint::Cap::square);
  const DisplayListRef list = canvas.finish();

  // When
  const Rendered rendered(list, {10, 10});

  // Then
  EXPECT_EQ(rendered.at(3, 2), opaque_red);
  EXPECT_EQ(rendered.at(5, 2), opaque_red);
  EXPECT_EQ(rendered.at(3, 1), opaque_white);
  EXPECT_EQ(rendered.at(3, 3), opaque_white);
  EXPECT_EQ(rendered.at(2, 5), opaque_blue);
  EXPECT_EQ(rendered.at(6, 5), opaque_blue);
  EXPECT_EQ(rendered.at(7, 5), opaque_white);
}

TEST(Blend2DBackendTest, ClipRegionsAreRespected) {
  // What is tested: A fill under a clip with a hole (clip_out_rect), and a
  // nested list drawn at an offset under a narrower clip of the parent.
  // Success criteria: Nothing is drawn in the hole; the child appears at
  // its offset only where the parent's clip allows.
  // Why it matters: Blend2D clips to one rectangle only; the region with
  // a hole is four rectangles, each drawn in its own pass (fan-out, 14.2);
  // nested lists are how windows compose their views (11.4).
  //
  // Given
  Canvas child({0, 0, 10, 10});
  child.fill_rect({0, 0, 10, 10}, {.color = {0, 0, 1, 1}});
  const DisplayListRef child_list = child.finish();
  Canvas canvas({0, 0, 30, 10});
  canvas.save();
  canvas.clip_out_rect({4, 4, 6, 6});
  canvas.fill_rect({0, 0, 10, 10}, red_paint);
  canvas.restore();
  canvas.clip_rect({12, 0, 16, 10});
  canvas.draw_list(child_list, {10, 0});
  const DisplayListRef list = canvas.finish();

  // When
  const Rendered rendered(list, {30, 10});

  // Then
  EXPECT_EQ(rendered.at(3, 3), opaque_red);
  EXPECT_EQ(rendered.at(4, 4), opaque_white);
  EXPECT_EQ(rendered.at(5, 5), opaque_white);
  EXPECT_EQ(rendered.at(6, 6), opaque_red);
  EXPECT_EQ(rendered.at(11, 5), opaque_white);
  EXPECT_EQ(rendered.at(12, 5), opaque_blue);
  EXPECT_EQ(rendered.at(15, 5), opaque_blue);
  EXPECT_EQ(rendered.at(16, 5), opaque_white);
}

TEST(Blend2DBackendTest, GradientsInterpolateWithoutPremultiplying) {
  // What is tested: A vertical gradient from opaque black to opaque white,
  // and one from transparent red to opaque blue, both over white.
  // Success criteria: The middle row of the first is mid-gray; the second
  // gives (191, 128, 191) in the middle, the result of interpolating the
  // unpremultiplied colors, not (128, 128, 255) as premultiplied
  // interpolation would; within 3/255 (specification 21.2).
  // Why it matters: Specification 8 interpolates not premultiplied;
  // Blend2D interpolates premultiplied, so the backend subdivides stops of
  // different opacity (14.1: to be checked against section 8).
  //
  // Given
  const std::array<GradientStop, 2> gray = {
      {{.offset = 0, .color = {0, 0, 0, 1}},
       {.offset = 1, .color = {1, 1, 1, 1}}}};
  const std::array<GradientStop, 2> fade = {
      {{.offset = 0, .color = {1, 0, 0, 0}},
       {.offset = 1, .color = {0, 0, 1, 1}}}};
  Canvas canvas({0, 0, 20, 11});
  canvas.fill_rect({0, 0, 10, 11}, {.gradient = *LinearGradient::create(
                                        {0, 0}, {0, 11}, gray)});
  canvas.fill_rect({10, 0, 20, 11}, {.gradient = *LinearGradient::create(
                                         {0, 0}, {0, 11}, fade)});
  const DisplayListRef list = canvas.finish();

  // When
  const Rendered rendered(list, {20, 11});

  // Then
  EXPECT_TRUE(near(rendered.at(5, 5), {128, 128, 128, 255}, 3))
      << ::testing::PrintToString(rendered.at(5, 5));
  EXPECT_TRUE(near(rendered.at(15, 5), {191, 128, 191, 255}, 3))
      << ::testing::PrintToString(rendered.at(15, 5));
}

TEST(Blend2DBackendTest, ShapesAreAntialiased) {
  // What is tested: fill_ellipse with and without antialiasing in the paint.
  // Success criteria: The center is fully red and the corners white in both;
  // both have blended edge pixels.
  // Why it matters: Rule A2: non-axis-parallel geometry is antialiased.
  // Blend2D always rasterizes analytically with antialiasing (14.1), so
  // Paint::antialias false has no effect; this test pins that difference
  // to the Skia backend.
  //
  // Given
  Canvas canvas({0, 0, 40, 20});
  canvas.fill_ellipse({0, 0, 20, 20}, red_paint);
  canvas.fill_ellipse({20, 0, 40, 20},
                      {.color = {1, 0, 0, 1}, .antialias = false});
  const DisplayListRef list = canvas.finish();

  // When
  const Rendered rendered(list, {40, 20});
  bool blended_with_aa = false;
  bool blended_without_aa = false;
  for (int y = 0; y < 20; y++) {
    for (int x = 0; x < 20; x++) {
      const Rgba left = rendered.at(x, y);
      const Rgba right = rendered.at(20 + x, y);
      blended_with_aa |= left != opaque_red && left != opaque_white;
      blended_without_aa |= right != opaque_red && right != opaque_white;
    }
  }

  // Then
  EXPECT_EQ(rendered.at(10, 10), opaque_red);
  EXPECT_EQ(rendered.at(0, 0), opaque_white);
  EXPECT_EQ(rendered.at(30, 10), opaque_red);
  EXPECT_TRUE(blended_with_aa);
  EXPECT_TRUE(blended_without_aa);
}

TEST(Blend2DBackendTest, PathsAreDrawnNatively) {
  // What is tested: The extended profile's paths: a five-pointed star
  // (one self-crossing contour) filled with the nonzero rule at the left,
  // with the even-odd rule at the right; a curve (one cubic) stroked 3
  // wide below them.
  // Success criteria: The upper arm and the center of the nonzero star
  // are red; the even-odd star is red in its arm but white in its center
  // (the pentagon crossed twice). The stroked curve is red in its middle,
  // white above and below it.
  // Why it matters: Blend2D reports Caps::bezier_paths and
  // concave_polygons; Shape and Polygon draw with them as Haiku's
  // FillShape() does.
  //
  // Given
  const auto star = [](float cx, FillRule rule) {
    Path path;
    path.set_fill_rule(rule);
    for (int i = 0; i < 5; i++) {
      // every second corner of a pentagon of radius 18
      const double angle = -1.5707963 + (i * 2 * 2 * std::numbers::pi / 5);
      const Point corner = {cx + (18 * static_cast<float>(std::cos(angle))),
                            20 + (18 * static_cast<float>(std::sin(angle)))};
      if (i == 0) {
        path.move_to(corner);
      } else {
        path.line_to(corner);
      }
    }
    path.close();
    return path;
  };
  Path curve;
  curve.move_to({4, 50});
  curve.cubic_to({24, 40}, {56, 60}, {76, 50});
  Canvas canvas({0, 0, 80, 60});

  // When
  canvas.fill_path(star(20, FillRule::non_zero), red_paint);
  canvas.fill_path(star(60, FillRule::even_odd), red_paint);
  canvas.stroke_path(curve, {.color = {1, 0, 0, 1}, .stroke_width = 3});
  const DisplayListRef list = canvas.finish();
  const Rendered rendered(list, {80, 60});

  // Then
  EXPECT_EQ(rendered.at(20, 20), opaque_red);
  EXPECT_EQ(rendered.at(20, 8), opaque_red);
  EXPECT_EQ(rendered.at(60, 20), opaque_white);
  EXPECT_EQ(rendered.at(60, 8), opaque_red);
  EXPECT_EQ(rendered.at(40, 50), opaque_red);
  EXPECT_EQ(rendered.at(40, 55), opaque_white);
  EXPECT_EQ(rendered.at(40, 45), opaque_white);
}

TEST(Blend2DBackendTest, ShapesAndPolygonsAreDrawn) {
  // What is tested: A Shape of two half circle arcs (radius 10 around
  // (15, 15)), filled; an L-shaped Polygon (concave) filled at the right.
  // Success criteria: The circle is red in its middle and white in the
  // corner of its square; the L is red in both arms and white in the
  // notch between them.
  // Why it matters: Haiku's FillShape() and FillPolygon() become
  // fill_path() of to_path(); arcs and concave polygons need the extended
  // profile.
  //
  // Given
  ngui::gfx::Shape circle;
  circle.move_to({5, 15});
  circle.arc_to(10, 10, 0, false, false, {25, 15});
  circle.arc_to(10, 10, 0, false, false, {5, 15});
  circle.close();
  const std::array<Point, 6> corners = {
      {{40, 5}, {50, 5}, {50, 20}, {65, 20}, {65, 30}, {40, 30}}};
  const ngui::gfx::Polygon l(corners);
  Canvas canvas({0, 0, 70, 35});

  // When
  canvas.fill_path(circle.to_path(), red_paint);
  canvas.fill_path(l.to_path(), red_paint);
  const DisplayListRef list = canvas.finish();
  const Rendered rendered(list, {70, 35});

  // Then
  EXPECT_EQ(rendered.at(15, 15), opaque_red);
  EXPECT_EQ(rendered.at(15, 6), opaque_red);
  EXPECT_EQ(rendered.at(6, 6), opaque_white);
  EXPECT_EQ(rendered.at(44, 10), opaque_red);
  EXPECT_EQ(rendered.at(60, 25), opaque_red);
  EXPECT_EQ(rendered.at(60, 10), opaque_white);
}

TEST(Blend2DBackendTest, ImagesComeFromTheRegistry) {
  // What is tested: draw_image of a 2 × 2 image registered with
  // ImageRegistry::get_default(), drawn 1:1 and with half alpha.
  // Success criteria: The four pixels appear exactly (nearest sampling at
  // 1:1); with alpha 0.5 the red pixel blends with white to (255, 128,
  // 128); the backend's resource is freed with the last reference.
  // Why it matters: Images are frontend-wide handles mapped to each
  // backend's resources (specification 9); the backend must find them and
  // sample them as 6.1 says.
  //
  // Given
  const std::array<std::uint8_t, 16> pixels = {
      255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 0, 0, 0, 255};
  ImageRegistry& registry = ImageRegistry::get_default();
  const ImageHandle image =
      *registry.add({.width = 2, .height = 2, .stride = 8, .bytes = pixels});
  Canvas canvas({0, 0, 10, 4});
  canvas.draw_image(image, {0, 0, 2, 2}, {0, 0, 2, 2});
  canvas.draw_image(image, {0, 0, 2, 2}, {4, 0, 6, 2}, 0.5F);
  DisplayListRef list = canvas.finish();
  (void)registry.release(image);

  // When
  {
    const Rendered rendered(list, {10, 4});

    // Then
    EXPECT_EQ(rendered.at(0, 0), opaque_red);
    EXPECT_EQ(rendered.at(1, 0), (Rgba{0, 255, 0, 255}));
    EXPECT_EQ(rendered.at(0, 1), opaque_blue);
    EXPECT_EQ(rendered.at(1, 1), (Rgba{0, 0, 0, 255}));
    EXPECT_TRUE(near(rendered.at(4, 0), {255, 128, 128, 255}, 1));
  }
  list.reset();
  EXPECT_EQ(registry.reference_count(image), std::nullopt);
}

TEST(Blend2DBackendTest, PartsOfAnImageMayBeginBetweenPixels) {
  // What is tested: draw_image of an image of 4 × 1 pixels with the grays 0,
  // 80, 160 and 240: its part from 0.75 to 2.25 four times as large; its part
  // from -1 to 3 twice as large; a part that lies outside the image.
  // Success criteria: The first is sampled between the pixels' centers, 30 to
  // 130 in steps of 20; the second leaves the two pixels before the image
  // empty, goes on from 0 and ends with 160, without the pixel beyond the
  // part; the third draws nothing.
  // Why it matters: One backend rounded the part to whole pixels, the other
  // did not, so the same list looked different (finding 100 of the defect
  // analysis 2026-12-19T20-52-47). The test is the same for both.
  //
  // Given
  const std::array<std::uint8_t, 16> pixels = {
      0, 0, 0, 255, 80, 80, 80, 255, 160, 160, 160, 255, 240, 240, 240, 255};
  ImageRegistry& registry = ImageRegistry::get_default();
  const ImageHandle image =
      *registry.add({.width = 4, .height = 1, .stride = 16, .bytes = pixels});
  Canvas canvas({0, 0, 10, 12});
  canvas.draw_image(image, {0.75F, 0, 2.25F, 1}, {0, 0, 6, 4});
  canvas.draw_image(image, {-1, 0, 3, 1}, {0, 4, 8, 6});
  canvas.draw_image(image, {5, 0, 7, 1}, {0, 8, 8, 12});
  const DisplayListRef list = canvas.finish();
  (void)registry.release(image);

  // When
  const Rendered rendered(list, {10, 12});

  // Then
  const auto is_gray = [&rendered](int x, int y, std::uint8_t gray) {
    return near(rendered.at(x, y), {.r = gray, .g = gray, .b = gray, .a = 255},
                2);
  };
  const std::array<std::uint8_t, 6> between = {30, 50, 70, 90, 110, 130};
  for (int x = 0; x < 6; x++) {
    EXPECT_TRUE(is_gray(x, 2, between.at(static_cast<std::size_t>(x)))) << x;
  }
  EXPECT_EQ(rendered.at(0, 4), opaque_white);
  EXPECT_EQ(rendered.at(1, 4), opaque_white);
  const std::array<std::uint8_t, 6> beyond = {0, 20, 60, 100, 140, 160};
  for (int x = 0; x < 6; x++) {
    EXPECT_TRUE(is_gray(x + 2, 4, beyond.at(static_cast<std::size_t>(x)))) << x;
  }
  EXPECT_EQ(rendered.at(4, 10), opaque_white);
}

TEST(Blend2DBackendTest, SurfacesAndRegistration) {
  // What is tested: Offscreen surfaces (size, scale, pixel access, invalid
  // arguments), resizing, add(), and encode_png() of opaque pixels.
  // Success criteria: A surface has the rounded device size, its pixels are
  // readable as premultiplied 8-bit data; invalid sizes or scales give no
  // surface; "blend2d" registers once with a higher priority than "dump";
  // it draws the paths of the extended profile (Caps::bezier_paths,
  // concave_polygons); the PNG decodes to the same pixels.
  // Why it matters: Tests and the CPU presenter read these pixels
  // (specification 13.3); the registry decides which backend a program
  // starts with.
  //
  // Given
  Blend2DBackend backend;
  BackendRegistry registry;
  (void)registry.add("dump", 0, [] { return nullptr; });
  const std::array<std::uint8_t, 16> pixels = {
      255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 10, 20, 30, 255};

  // When
  const extension::SurfaceRef surface =
      backend.create_offscreen_surface({30.4F, 20}, 2);
  backend.resize_surface(*surface, {12, 8}, 1);
  const auto png = backend.encode_png(
      {.width = 2, .height = 2, .stride = 8, .bytes = pixels});

  // Then
  ASSERT_NE(surface, nullptr);
  EXPECT_EQ(surface->device_size(), (Size{12, 8}));
  EXPECT_EQ(surface->scale(), 1.0F);
  const auto surface_pixels = surface->pixels();
  if (!surface_pixels.has_value()) {
    FAIL() << "the surface has no pixels";
  }
  EXPECT_EQ(surface_pixels->width, 12);
  EXPECT_GE(surface_pixels->stride, 48U);
  EXPECT_EQ(backend.create_offscreen_surface({0, 10}, 1), nullptr);
  EXPECT_EQ(backend.create_offscreen_surface({10, 10}, 0), nullptr);
  EXPECT_TRUE(Blend2DBackend::add_to_registry(registry).has_value());
  EXPECT_EQ(Blend2DBackend::add_to_registry(registry).error().code,
            ngui::ErrorCode::already_exists);
  EXPECT_EQ(registry.names().front(), "blend2d");
  ASSERT_TRUE(png.has_value()) << png.error().message;
  const auto decoded = decode_png(*png);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_TRUE(std::ranges::equal(decoded->bytes(), pixels));
  EXPECT_EQ(backend.capabilities(),
            (extension::Caps{.bezier_paths = true, .concave_polygons = true}));
}

}  // namespace

namespace {

TEST(Blend2DBackendTest, ARoundedClipCutsByPixelCentres) {
  // What is tested: A red fill of a canvas of 40 x 40 under the rounded
  //   clip (0, 0, 40, 40) with radius 12, rendered by Blend2D at scale 1 on
  //   white.
  // Success criteria: The corner pixel stays white, the middle is red, the
  //   pixel at (3, 3), whose center lies outside the corner's circle,
  //   white, the one at (4, 4), inside, red; no pixel between the two.
  // Why it matters: Blend2D clips to rectangles only; it cuts the rounded
  //   corners in whole pixels by their centers, the fallback specification
  //   7.1 allows.
  //
  // Given
  Canvas canvas({0, 0, 40, 40});
  canvas.clip_rrect({.rect = {0, 0, 40, 40}, .radii = Radii::uniform(12)});
  canvas.fill_rect({0, 0, 40, 40}, red_paint);
  const DisplayListRef list = canvas.finish();

  // When
  const Rendered rendered(list, {40, 40});

  // Then
  EXPECT_EQ(rendered.at(0, 0), opaque_white);
  EXPECT_EQ(rendered.at(20, 20), opaque_red);
  EXPECT_EQ(rendered.at(3, 3), opaque_white);
  EXPECT_EQ(rendered.at(4, 4), opaque_red);
  for (int i = 0; i < 12; i++) {
    const Rgba pixel = rendered.at(i, i);
    EXPECT_TRUE(pixel == opaque_white || pixel == opaque_red) << i;
  }
}

// Renders \a list on a thread of its own and gives the pixels of row \a y,
// or nothing if that takes longer than \a limit (the thread is then left
// running, so that a hang fails the test instead of the whole run).
std::optional<std::vector<Rgba>> row_within(std::chrono::seconds limit,
                                            const DisplayListRef& list,
                                            Size device, int y) {
  auto row = std::make_shared<std::promise<std::vector<Rgba>>>();
  std::future<std::vector<Rgba>> rendered = row->get_future();
  std::thread([row, list, device, y] {
    const Rendered pixels(list, device);
    std::vector<Rgba> result;
    result.reserve(static_cast<std::size_t>(device.w));
    for (int x = 0; x < static_cast<int>(device.w); x++) {
      result.push_back(pixels.at(x, y));
    }
    row->set_value(std::move(result));
  }).detach();
  if (rendered.wait_for(limit) != std::future_status::ready) {
    return std::nullopt;
  }
  return rendered.get();
}

TEST(Blend2DBackendTest, NestedClipsAreAppliedOnce) {
  // What is tested: 32 lists nested in each other, each clipped to its
  // bounds without the columns 4 and 5 (two rectangles), around a list
  // that fills 10 × 10 pixels red.
  // Success criteria: Rendered within 10 seconds (in milliseconds): the
  // row is red but for the columns 4 and 5, which stay white.
  // Why it matters: Each operation was drawn once per rectangle of its
  // clip, a nested list as well, so the passes multiplied with the depth:
  // 2^32 here, which never finished.
  //
  // Given
  Canvas leaf({0, 0, 10, 10});
  leaf.fill_rect({0, 0, 10, 10}, red_paint);
  DisplayListRef list = leaf.finish();
  for (int level = 0; level < 32; level++) {
    Canvas canvas({0, 0, 10, 10});
    canvas.clip_out_rect({4, 0, 6, 10});
    canvas.draw_list(list, {0, 0});
    list = canvas.finish();
  }

  // When
  const auto row = row_within(std::chrono::seconds(10), list, {10, 10}, 5);

  // Then
  if (!row.has_value()) {
    FAIL() << "the nested lists did not render within 10 seconds";
  }
  for (int x = 0; x < 10; x++) {
    EXPECT_EQ((*row)[static_cast<std::size_t>(x)],
              x == 4 || x == 5 ? opaque_white : opaque_red)
        << x;
  }
}

TEST(Blend2DBackendTest, FarReachingRoundedClipsVisitTheSurfaceOnly) {
  // What is tested: A red fill under the rounded clip (0, -1e9, 10, 1e9)
  // and one under (0, -1e30, 10, 1e30), both of radius 2, on 10 × 10
  // pixels.
  // Success criteria: Each is rendered within 10 seconds (in
  // milliseconds), and the whole row 5 is red: the corners lie far away.
  // Why it matters: The clip shape is stored as recorded. Its rows were
  // cut from its whole height, two billion of them for 1e9, and
  // converted to int unclamped: 1e30 is undefined behavior, and on x86 it
  // left no row at all, so nothing was drawn.
  //
  // Given
  const auto clipped = [](float reach) {
    Canvas canvas({0, 0, 10, 10});
    canvas.clip_rrect(
        {.rect = {0, -reach, 10, reach}, .radii = Radii::uniform(2)});
    canvas.fill_rect({0, 0, 10, 10}, red_paint);
    return canvas.finish();
  };

  // When
  const auto far =
      row_within(std::chrono::seconds(10), clipped(1e9F), {10, 10}, 5);
  const auto farther =
      row_within(std::chrono::seconds(10), clipped(1e30F), {10, 10}, 5);

  // Then
  if (!far.has_value()) {
    FAIL() << "the clip of 1e9 did not render within 10 seconds";
  }
  if (!farther.has_value()) {
    FAIL() << "the clip of 1e30 did not render within 10 seconds";
  }
  EXPECT_EQ(*far, std::vector<Rgba>(10, opaque_red));
  EXPECT_EQ(*farther, std::vector<Rgba>(10, opaque_red));
}

}  // namespace

namespace {

// The bytes of the bundled font \a name.
std::vector<std::byte> read_font(const std::string& name) {
  std::ifstream in(std::string(LIBNGUI_BUNDLED_FONTS_DIR) + "/" + name,
                   std::ios::binary);
  const std::vector<char> chars{std::istreambuf_iterator<char>(in),
                                std::istreambuf_iterator<char>()};
  const std::span<const std::byte> bytes = std::as_bytes(std::span(chars));
  return {bytes.begin(), bytes.end()};
}

// A surface of no backend, as another backend's surface looks to this one.
class ForeignSurface : public extension::Surface {
 public:
  [[nodiscard]] Size device_size() const override { return {10, 10}; }
  [[nodiscard]] float scale() const override { return 1; }
  [[nodiscard]] extension::SurfaceKind kind() const override {
    return extension::SurfaceKind::cpu_raster;
  }
  [[nodiscard]] std::optional<extension::CpuPixels> pixels() const override {
    return std::nullopt;
  }
};

TEST(Blend2DBackendTest, RoundedRectanglesRingsAndFrames) {
  // What is tested: fill_rrect without radii and with radii, fill_ring,
  // an ellipse and a rounded frame with a gradient, a rounded frame and
  // frames too thick for their rectangle, frames of no width, and
  // rectangles with one rounded corner each.
  // Success criteria: Without radii the corner pixel is red (rule A1),
  // with radii it stays white; the ring is red but white in its hole; the
  // gradient ellipse and frame are red at the top and blue at the bottom;
  // the thick frame fills its rectangle, the thick rounded frame and the
  // frames of no width draw nothing.
  // Why it matters: These are the shapes of the looks' buttons and
  // fields (specification 6.1); every one must reach the pixels.
  //
  // Given
  const std::array<GradientStop, 2> stops = {
      {{.offset = 0, .color = {1, 0, 0, 1}},
       {.offset = 1, .color = {0, 0, 1, 1}}}};
  const Paint gradient = {
      .gradient = *LinearGradient::create({0, 0}, {0, 20}, stops),
      .stroke_width = 4};
  Canvas canvas({0, 0, 100, 40});
  canvas.fill_rrect({.rect = {0, 0, 10, 10}, .radii = Radii::uniform(0)},
                    red_paint);
  canvas.fill_rrect({.rect = {10, 0, 30, 20}, .radii = Radii::uniform(6)},
                    red_paint);
  canvas.fill_ring({.rect = {30, 0, 50, 20}, .radii = Radii::uniform(4)},
                   {.rect = {34, 4, 46, 16}, .radii = Radii::uniform(2)},
                   red_paint);
  canvas.fill_ellipse({50, 0, 70, 20}, gradient);
  canvas.stroke_rrect({.rect = {70, 0, 90, 20}, .radii = Radii::uniform(4)},
                      gradient);
  canvas.stroke_rect({0, 20, 6, 26},
                     {.color = {0, 0, 1, 1}, .stroke_width = 4});
  canvas.stroke_rrect({.rect = {10, 20, 14, 24}, .radii = Radii::uniform(1)},
                      {.color = {0, 0, 1, 1}, .stroke_width = 6});
  canvas.stroke_rect({20, 20, 30, 30},
                     {.color = {0, 0, 1, 1}, .stroke_width = 0.3F});
  canvas.stroke_rrect({.rect = {30, 20, 40, 30}, .radii = Radii::uniform(2)},
                      {.color = {0, 0, 1, 1}, .stroke_width = 0});
  canvas.stroke_rect({40, 20, 60, 26},
                     {.color = {0, 0, 1, 1}, .stroke_width = 3});
  for (int corner = 0; corner < 3; corner++) {
    // the top right, the bottom right and the bottom left corner rounded
    const float x0 = 60 + (10 * static_cast<float>(corner));
    canvas.fill_rrect({.rect = {x0, 20, x0 + 10, 30},
                       .radii = {.tl = 0,
                                 .tr = corner == 0 ? 4.0F : 0.0F,
                                 .br = corner == 1 ? 4.0F : 0.0F,
                                 .bl = corner == 2 ? 4.0F : 0.0F}},
                      red_paint);
  }
  const DisplayListRef list = canvas.finish();

  // When
  const Rendered rendered(list, {100, 40});

  // Then
  EXPECT_EQ(rendered.at(0, 0), opaque_red);
  EXPECT_EQ(rendered.at(10, 0), opaque_white);
  EXPECT_EQ(rendered.at(20, 10), opaque_red);
  EXPECT_EQ(rendered.at(31, 10), opaque_red);
  EXPECT_EQ(rendered.at(40, 10), opaque_white);
  EXPECT_TRUE(near(rendered.at(60, 2), opaque_red, 40))
      << ::testing::PrintToString(rendered.at(60, 2));
  EXPECT_TRUE(near(rendered.at(60, 18), opaque_blue, 40))
      << ::testing::PrintToString(rendered.at(60, 18));
  EXPECT_TRUE(near(rendered.at(80, 1), opaque_red, 40))
      << ::testing::PrintToString(rendered.at(80, 1));
  EXPECT_TRUE(near(rendered.at(80, 18), opaque_blue, 40))
      << ::testing::PrintToString(rendered.at(80, 18));
  EXPECT_EQ(rendered.at(80, 10), opaque_white);
  EXPECT_EQ(rendered.at(3, 23), opaque_blue);
  EXPECT_EQ(rendered.at(12, 22), opaque_white);
  EXPECT_EQ(rendered.at(20, 20), opaque_white);
  EXPECT_EQ(rendered.at(30, 25), opaque_white);
  EXPECT_EQ(rendered.at(50, 23), opaque_blue);
  EXPECT_EQ(rendered.at(60, 20), opaque_red);
  EXPECT_EQ(rendered.at(69, 20), opaque_white);
  EXPECT_EQ(rendered.at(79, 29), opaque_white);
  EXPECT_EQ(rendered.at(80, 29), opaque_white);
  EXPECT_EQ(rendered.at(89, 20), opaque_red);
}

TEST(Blend2DBackendTest, StrokesHaveTheirCapsAndJoins) {
  // What is tested: Open polylines 4 wide with butt, square and round
  // caps; right-angled polylines 6 wide with miter, bevel and round
  // joins; draw_lines with round caps (a diagonal and a horizontal line),
  // a vertical line, lines of no length with square and with butt caps,
  // and a gradient with a hard edge between stops of different opacity.
  // Success criteria: The square cap covers the pixel before the start,
  // the butt cap leaves it white, the round cap covers the pixel on the
  // axis but only part of the one at the corner of the square, which the
  // square cap covers fully; the miter covers the outer corner, bevel and
  // round joins leave it (nearly) white; the vertical line and the square
  // dot are blue, the dot with butt caps is not drawn, the horizontal
  // round cap reaches before its start; the hard edge switches from red
  // to white without a blend.
  // Why it matters: Caps and joins are part of the paint (specification
  // 6.2); Blend2D must draw them as Skia does.
  //
  // Given
  Canvas canvas({0, 0, 120, 60});
  const auto cap_line = [&](float y, Paint::Cap cap) {
    const std::array<Point, 2> points = {Point{10, y}, Point{30, y}};
    canvas.stroke_polyline(
        points, false, {.color = {1, 0, 0, 1}, .stroke_width = 4, .cap = cap});
  };
  cap_line(5, Paint::Cap::butt);
  cap_line(15, Paint::Cap::square);
  cap_line(25, Paint::Cap::round);
  const auto join_line = [&](float x, Paint::Join join) {
    const std::array<Point, 3> points = {Point{x, 40}, Point{x + 20, 40},
                                         Point{x + 20, 58}};
    canvas.stroke_polyline(
        points, false,
        {.color = {1, 0, 0, 1}, .stroke_width = 6, .join = join});
  };
  join_line(40, Paint::Join::miter);
  join_line(70, Paint::Join::bevel);
  join_line(5, Paint::Join::round);
  const std::array<Line, 5> lines = {
      Line{.p0 = {40.5F, 2}, .p1 = {40.5F, 12}, .color = {0, 0, 1, 1}},
      Line{.p0 = {50, 5}, .p1 = {50, 5}, .color = {0, 0, 1, 1}},
      Line{.p0 = {60, 5}, .p1 = {80, 25}, .color = {0, 0, 1, 1}},
      Line{.p0 = {84, 5}, .p1 = {94, 5}, .color = {0, 0, 1, 1}},
      Line{.p0 = {56, 2}, .p1 = {56, 2}, .color = {0, 0, 1, 1}}};
  canvas.draw_lines(std::span(lines).first(2), 2, Paint::Cap::square);
  canvas.draw_lines(std::span(lines).subspan(2, 2), 2, Paint::Cap::round);
  canvas.draw_lines(std::span(lines).last(1), 2, Paint::Cap::butt);
  const std::array<GradientStop, 3> hard = {
      {{.offset = 0, .color = {1, 0, 0, 1}},
       {.offset = 0.5F, .color = {1, 0, 0, 1}},
       {.offset = 0.5F, .color = {1, 1, 1, 0}}}};
  canvas.fill_rect({100, 0, 110, 20}, {.gradient = *LinearGradient::create(
                                           {0, 0}, {0, 20}, hard)});
  const DisplayListRef list = canvas.finish();

  // When
  const Rendered rendered(list, {120, 60});

  // Then
  EXPECT_EQ(rendered.at(8, 5), opaque_white);
  EXPECT_EQ(rendered.at(8, 15), opaque_red);
  EXPECT_TRUE(near(rendered.at(8, 25), opaque_red, 40))
      << ::testing::PrintToString(rendered.at(8, 25));
  EXPECT_EQ(rendered.at(8, 13), opaque_red);
  EXPECT_GT(rendered.at(8, 23).g, 100);
  EXPECT_TRUE(near(rendered.at(62, 37), opaque_red, 8))
      << ::testing::PrintToString(rendered.at(62, 37));
  EXPECT_TRUE(near(rendered.at(92, 37), opaque_white, 8))
      << ::testing::PrintToString(rendered.at(92, 37));
  EXPECT_TRUE(near(rendered.at(27, 37), opaque_white, 8))
      << ::testing::PrintToString(rendered.at(27, 37));
  EXPECT_EQ(rendered.at(40, 6), opaque_blue);
  EXPECT_EQ(rendered.at(49, 4), opaque_blue);
  EXPECT_EQ(rendered.at(48, 5), opaque_white);
  EXPECT_TRUE(near(rendered.at(70, 15), opaque_blue, 8))
      << ::testing::PrintToString(rendered.at(70, 15));
  EXPECT_LT(rendered.at(83, 5).r, 160)
      << ::testing::PrintToString(rendered.at(83, 5));
  EXPECT_EQ(rendered.at(55, 1), opaque_white);
  EXPECT_EQ(rendered.at(56, 2), opaque_white);
  EXPECT_EQ(rendered.at(105, 8), opaque_red);
  EXPECT_EQ(rendered.at(105, 12), opaque_white);
}

TEST(Blend2DBackendTest, ClipsThatLeaveNothingDrawNothing) {
  // What is tested: Under a rounded clip with one square corner, a fill;
  // under a rounded clip beside its clip rectangle, a fill; under a clip
  // that lies off the surface, a nested list and a rounded clip; a list
  // nested as deep as lists go; a rounded clip narrower than a pixel; a
  // rectangle
  // smaller than a device pixel; at scale 0.4 a clip one pixel wide; and
  // an operation of an unknown opcode.
  // Success criteria: The square corner is red, the rounded one white;
  // the disjoint clip, the clip off the surface, the narrow shape, the
  // small rectangle and the clip that rounds to nothing leave white; the
  // list nested DisplayList::max_depth levels deep, the deepest the
  // Canvas records, is drawn down to its innermost level; the unknown
  // operation is skipped and the rest drawn.
  // Why it matters: Clips cut the drawing in whole device pixels on
  // Blend2D (specification 7.1, 14.2); one that leaves no pixel must
  // draw nothing rather than everything, and the deepest list there is
  // must be drawn without overflowing the stack.
  //
  // Given
  Canvas canvas({0, 0, 60, 20});
  canvas.save();
  canvas.clip_rrect(
      {.rect = {0, 0, 10, 10}, .radii = {.tl = 0, .tr = 4, .br = 4, .bl = 4}});
  canvas.fill_rect({0, 0, 10, 10}, red_paint);
  canvas.restore();
  canvas.save();
  canvas.clip_rect({10, 0, 20, 10});
  canvas.clip_rrect({.rect = {10, 0, 20, 10}, .radii = Radii::uniform(2)});
  canvas.clip_rrect(
      {.rect = {14.2F, 0.7F, 14.4F, 9}, .radii = Radii::uniform(0.1F)});
  canvas.fill_rect({10, 0, 20, 10}, red_paint);
  canvas.restore();
  canvas.fill_rect({30.2F, 0.2F, 30.4F, 0.4F}, red_paint);
  Canvas leaf({0, 0, 4, 4});
  leaf.fill_rect({0, 0, 4, 4}, red_paint);
  DisplayListRef deep = leaf.finish();
  for (int level = 1; level < DisplayList::max_depth; level++) {
    Canvas nested({0, 0, 4, 4});
    nested.draw_list(deep, {0, 0});
    deep = nested.finish();
  }
  canvas.draw_list(deep, {40, 0});
  const std::uint32_t dropped = canvas.discarded_operations();
  const DisplayListRef list = canvas.finish();

  Canvas outside({0, 0, 10, 10});
  outside.clip_rrect({.rect = {0, 0, 10, 10}, .radii = Radii::uniform(2)});
  outside.fill_rect({0, 0, 10, 10}, red_paint);
  outside.draw_list(leaf.finish(), {0, 0});
  const DisplayListRef off = outside.finish();

  Canvas thin({0, 0, 10, 10});
  thin.clip_rect({0, 0, 1, 10});
  thin.fill_rect({0, 0, 10, 10}, red_paint);
  const DisplayListRef small = thin.finish();

  Canvas arc({0, 0, 10, 10});
  arc.stroke_arc({0, 0, 10, 10}, 0, 90, red_paint);
  arc.fill_rect({0, 0, 10, 10}, red_paint);
  std::vector<std::byte> bytes = arc.finish()->serialize();
  // the arc behind the header and the clip (one rectangle, no rounded
  // rectangles), as in DisplayListDeserializeTest.UnknownOpcodesAreKept
  const std::uint16_t unknown = 999;
  std::memcpy(&bytes.at(48 + 24), &unknown, sizeof(unknown));
  const auto strange = DisplayList::deserialize(bytes);
  ASSERT_TRUE(strange.has_value()) << strange.error().message;

  // When
  const Rendered rendered(list, {60, 20});
  const Rendered shifted(off, {10, 10}, 1, {100, 100});
  const Rendered scaled(small, {4, 4}, 0.4F);
  const Rendered skipped(*strange, {10, 10});

  // Then
  EXPECT_EQ(rendered.at(0, 0), opaque_red);
  EXPECT_EQ(rendered.at(9, 0), opaque_white);
  EXPECT_EQ(rendered.at(5, 5), opaque_red);
  for (int x = 10; x < 20; x++) {
    EXPECT_EQ(rendered.at(x, 5), opaque_white) << x;
  }
  EXPECT_EQ(rendered.at(30, 0), opaque_white);
  EXPECT_EQ(dropped, 0U);
  EXPECT_EQ(rendered.at(41, 1), opaque_red);
  for (int y = 0; y < 10; y++) {
    for (int x = 0; x < 10; x++) {
      EXPECT_EQ(shifted.at(x, y), opaque_white) << x << " " << y;
    }
  }
  EXPECT_EQ(scaled.at(0, 0), opaque_white);
  EXPECT_EQ(skipped.at(5, 5), opaque_red);
}

TEST(Blend2DBackendTest, ARoundedClipInsideANarrowerClip) {
  // What is tested: At scale 2, a list clipped to x < 7 holding a list
  // that fills red under the rounded clip (6, 0.4, 10, 10) of radius 3.
  // Success criteria: Only the columns 12 and 13 of the device can be
  // red: they are in the middle rows, but not in the top row (whose
  // pixel centers lie above the shape) nor in the rows where the rounded
  // corners begin right of column 14.
  // Why it matters: Blend2D cuts rounded clips in rows of whole pixels
  // (specification 7.1); within an enclosing clip that leaves only a
  // sliver, rows the corner fills must stay empty, not span the sliver.
  //
  // Given
  Canvas child({0, 0, 10, 10});
  child.clip_rrect({.rect = {6, 0.4F, 10, 10}, .radii = Radii::uniform(3)});
  child.fill_rect({0, 0, 10, 10}, red_paint);
  Canvas canvas({0, 0, 10, 10});
  canvas.clip_rect({0, 0, 7, 10});
  canvas.draw_list(child.finish(), {0, 0});
  const DisplayListRef list = canvas.finish();

  // When
  const Rendered rendered(list, {20, 20}, 2);

  // Then
  EXPECT_EQ(rendered.at(12, 10), opaque_red);
  EXPECT_EQ(rendered.at(13, 10), opaque_red);
  EXPECT_EQ(rendered.at(14, 10), opaque_white);
  EXPECT_EQ(rendered.at(11, 10), opaque_white);
  EXPECT_EQ(rendered.at(12, 0), opaque_white);
  EXPECT_EQ(rendered.at(13, 1), opaque_white);
  EXPECT_EQ(rendered.at(13, 19), opaque_white);
}

TEST(Blend2DBackendTest, ImagesThatAreGoneOrScaled) {
  // What is tested: draw_image of a handle the registry does not know and
  // of a 2 × 2 image scaled to 4 × 4 and to 2 × 4; then the image
  // released while the backend still holds its copy.
  // Success criteria: The unknown image draws nothing; the scaled ones
  // are red inside (bilinear sampling); after the release the registry no
  // longer counts the image.
  // Why it matters: Images can be released while lists still name them
  // (specification 9); the backend must skip them and free its copy.
  //
  // Given
  const std::array<std::uint8_t, 16> pixels = {255, 0, 0, 255, 255, 0, 0, 255,
                                               255, 0, 0, 255, 255, 0, 0, 255};
  ImageRegistry& registry = ImageRegistry::get_default();
  const ImageHandle image =
      *registry.add({.width = 2, .height = 2, .stride = 8, .bytes = pixels});
  Canvas canvas({0, 0, 10, 4});
  canvas.draw_image(0x7fffffff, {0, 0, 2, 2}, {0, 0, 2, 2});
  canvas.draw_image(image, {0, 0, 2, 2}, {4, 0, 8, 4});
  canvas.draw_image(image, {0, 0, 2, 2}, {8, 0, 10, 4});
  DisplayListRef list = canvas.finish();
  Blend2DBackend backend;
  const extension::SurfaceRef surface =
      backend.create_offscreen_surface({10, 4}, 1);

  // When
  backend.begin_frame(*surface, {1, 1, 1, 1});
  backend.render(*list, {0, 0});
  backend.end_frame(*surface);
  const std::optional<extension::CpuPixels> drawn_pixels = surface->pixels();
  if (!drawn_pixels.has_value()) {
    FAIL() << "the surface has no pixels";
  }
  const Image drawn = Image::from_cpu_pixels(*drawn_pixels);
  list.reset();
  (void)registry.release(image);

  // Then
  EXPECT_EQ(drawn.at(0, 0), (Rgba8{255, 255, 255, 255}));
  EXPECT_EQ(drawn.at(5, 1), (Rgba8{255, 0, 0, 255}));
  EXPECT_EQ(drawn.at(9, 2), (Rgba8{255, 0, 0, 255}));
  EXPECT_EQ(registry.reference_count(image), std::nullopt);
}

TEST(Blend2DBackendTest, SurfacesSurviveMisuse) {
  // What is tested: Window surfaces for the CPU and the GPU; offscreen
  // surfaces of a size or scale that is not a number; resizing a foreign
  // surface, to no size, to a scale that is not a number, and the surface
  // of the open frame; frames begun twice, on a foreign surface, partial
  // frames without damage, with damage that is not finite, and on a
  // foreign surface; rendering without a frame or at an offset that is
  // not finite; ending another surface's frame; a frame left open when
  // the backend goes; add_font() with bad data, with a font, with the
  // same id again, after remove_fonts(), and with a face the font does not
  // have, and with a named instance; encode_png() and create_image() with bad
  // data; an infinite scale; a backend made by the registry.
  // Success criteria: The CPU window surface has the window's size in
  // device pixels and is a cpu_raster, there is no GPU one; the invalid
  // arguments give no surface and change nothing; the frames that start
  // on a usable surface clear it, the others draw nothing; the bad data
  // gives bad_data, invalid_argument and no image; the font loads, the
  // same id again is already_exists until remove_fonts() (ADR-138), its sixth
  // face is bad_data, and a named instance is taken as the default one; the
  // registry makes a backend.
  // Why it matters: The platform layer calls these in any order, for
  // instance on a resize during a frame (specification 12); the backend
  // must stay usable.
  //
  // Given
  auto backend = std::make_unique<Blend2DBackend>();
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const extension::NativeWindow window{.size = {10, 5}, .scale = 2};
  ForeignSurface foreign;
  Canvas canvas({0, 0, 10, 10});
  canvas.fill_rect({0, 0, 10, 10}, red_paint);
  const DisplayListRef list = canvas.finish();
  const std::array<Rect, 1> endless = {
      Rect{0, 0, std::numeric_limits<float>::infinity(), 1}};
  const std::array<std::uint8_t, 4> garbage = {1, 2, 3, 4};

  // When
  const extension::SurfaceRef surface = backend->create_window_surface(
      window, extension::SurfaceKind::cpu_raster);
  ASSERT_NE(surface, nullptr);
  const extension::SurfaceRef gpu =
      backend->create_window_surface(window, extension::SurfaceKind::gpu);
  const extension::SurfaceRef not_sized =
      backend->create_offscreen_surface({nan, 10}, 1);
  const extension::SurfaceRef not_scaled =
      backend->create_offscreen_surface({10, 10}, nan);
  backend->resize_surface(foreign, {4, 4}, 1);
  backend->resize_surface(*surface, {0, 4}, 1);
  backend->resize_surface(*surface, {4, 4}, nan);
  const Size unchanged = surface->device_size();
  backend->begin_frame(*surface, {1, 0, 0, 1});
  backend->begin_frame(*surface, {0, 0, 1, 1});
  backend->resize_surface(*surface, {6, 6}, 1);
  backend->render(*list, {0, 0});
  backend->begin_frame(foreign, {1, 1, 1, 1});
  backend->render(*list, {0, 0});
  backend->end_frame(foreign);
  backend->begin_partial_frame(*surface, {0, 1, 0, 1}, {});
  backend->render(*list, {nan, 0});
  backend->end_frame(foreign);
  backend->end_frame(*surface);
  const std::optional<extension::CpuPixels> green_pixels = surface->pixels();
  if (!green_pixels.has_value()) {
    FAIL() << "the surface has no pixels";
  }
  const Image green = Image::from_cpu_pixels(*green_pixels);
  backend->begin_frame(*surface, {1, 1, 1, 1});
  backend->begin_partial_frame(*surface, {1, 1, 1, 1}, endless);
  backend->end_frame(*surface);
  const std::array<Rect, 1> damage = {Rect{0, 0, 1, 1}};
  backend->begin_partial_frame(foreign, {1, 1, 1, 1}, damage);
  backend->begin_partial_frame(*surface, {0, 0, 0, 1}, damage);
  backend->begin_partial_frame(*surface, {0, 0, 1, 1}, damage);
  backend->begin_partial_frame(foreign, {1, 1, 1, 1}, damage);
  backend->begin_frame(*surface, {0, 0, 0, 1});
  const auto font = backend->add_font(1, std::as_bytes(std::span(garbage)));
  const std::vector<std::byte> noto = read_font("NotoSans-Regular.ttf");
  const auto noto_face = backend->add_font(2, noto, 0);
  const auto noto_again = backend->add_font(2, noto, 0);
  backend->remove_fonts();
  const auto after_removal = backend->add_font(2, noto, 0);
  const auto missing_face = backend->add_font(3, noto, 5);
  const auto instance = backend->add_font(4, noto, 7U << 16U);
  const extension::SurfaceRef endless_scale = backend->create_offscreen_surface(
      {10, 10}, std::numeric_limits<float>::infinity());
  backend->resize_surface(*surface, {8, 8},
                          std::numeric_limits<float>::infinity());
  BackendRegistry registry;
  const auto added = Blend2DBackend::add_to_registry(registry, 5);
  const auto added_again = Blend2DBackend::add_to_registry(registry, 5);
  const auto made = registry.create("blend2d");
  const auto png = backend->encode_png(
      {.width = 0, .height = 1, .stride = 4, .bytes = garbage});
  const ImageHandle no_image = backend->create_image(
      {.width = 0, .height = 1, .stride = 4, .bytes = garbage});
  backend.reset();

  // Then
  EXPECT_EQ(unchanged, (Size{20, 10}));
  EXPECT_EQ(surface->device_size(), (Size{6, 6}));
  EXPECT_EQ(surface->kind(), extension::SurfaceKind::cpu_raster);
  EXPECT_EQ(gpu, nullptr);
  EXPECT_EQ(not_sized, nullptr);
  EXPECT_EQ(not_scaled, nullptr);
  EXPECT_EQ(green.at(3, 3), (Rgba8{0, 255, 0, 255}));
  EXPECT_EQ(font.error().code, ngui::ErrorCode::bad_data);
  EXPECT_TRUE(noto_face.has_value());
  EXPECT_EQ(noto_again.error().code, ngui::ErrorCode::already_exists);
  EXPECT_TRUE(after_removal.has_value());
  EXPECT_EQ(missing_face.error().code, ngui::ErrorCode::bad_data);
  EXPECT_TRUE(instance.has_value());
  EXPECT_TRUE(added.has_value());
  EXPECT_EQ(added_again.error().code, ngui::ErrorCode::already_exists);
  EXPECT_EQ(endless_scale, nullptr);
  ASSERT_TRUE(made.has_value());
  EXPECT_NE(*made, nullptr);
  ASSERT_FALSE(png.has_value());
  EXPECT_EQ(png.error().code, ngui::ErrorCode::invalid_argument);
  EXPECT_EQ(no_image, 0U);
}

}  // namespace
