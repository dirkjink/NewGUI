/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/blend2d_backend.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/path.hpp>
#include <libngui/gfx/rrect.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <future>
#include <memory>
#include <numbers>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/image_registry.hpp>
#include <libngui/gfx/polygon.hpp>
#include <libngui/gfx/shape.hpp>

#include <libngui/test/image.hpp>

#include "support/rendered_with.hpp"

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
  registry.release(image);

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
  EXPECT_EQ(registry.reference_count(image), 0U);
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
  registry.add("dump", 0, [] { return nullptr; });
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
  EXPECT_TRUE(Blend2DBackend::add_to_registry(registry));
  EXPECT_FALSE(Blend2DBackend::add_to_registry(registry));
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
