/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include "support/fixed_text_system.hpp"
#include <libngui/gfx/blend2d_backend.hpp>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/paint.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/look/be_look.hpp>
#include <libngui/look/control_look.hpp>
#include <libngui/look/flat_look.hpp>
#include <libngui/look/haiku_look.hpp>
#include <libngui/look/palette.hpp>
#include <libngui/test/image.hpp>
#include <libngui/test/image_compare.hpp>
#include <libngui/test/look_calls.hpp>
#include <libngui/test/render.hpp>
#include <libngui/text/font_text_system.hpp>
#include <libngui/text/text_system.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace ngui;
using namespace ngui::gfx;
using namespace ngui::test;

// \a list rendered by Skia (first) and by Blend2D (second) at \a scale.
std::pair<Image, Image> render_both(
    const DisplayList& list, float scale,
    const std::vector<text::FontFile>& fonts = {}) {
  SkiaBackend skia;
  Blend2DBackend blend2d;
  for (const text::FontFile& font : fonts) {
    (void)skia.add_font(font.id, font.data, font.face_index);
    (void)blend2d.add_font(font.id, font.data, font.face_index);
  }
  auto reference = render_to_image(skia, list, scale);
  auto actual = render_to_image(blend2d, list, scale);
  if (!reference.has_value() || !actual.has_value()) {
    return {};
  }
  return {std::move(*reference), std::move(*actual)};
}

ImageComparison compare(const DisplayList& list, float scale,
                        const Tolerance& tolerance) {
  const auto [reference, actual] = render_both(list, scale);
  return compare_images(reference, actual, tolerance);
}

TEST(CrossBackendTest, AxisParallelPrimitivesArePixelIdentical) {
  // What is tested: Rectangles with fractional edges, frames of width 1
  // to 3, axis-parallel lines with butt and square caps through pixel
  // centers and on pixel edges, a gradient-free nested list under a clip
  // region with a hole, rendered by Skia and Blend2D at scales 1, 1.5 and
  // 2.
  // Success criteria: Both images are the same, pixel for pixel.
  // Why it matters: Conformance level C1× (21.4): the axis-parallel
  // primitives the BeOS look is made of must not depend on the backend;
  // rules A1 and A3 fix every pixel of them.
  //
  // Given
  Canvas child({0, 0, 20, 20});
  child.fill_rect({0, 0, 20, 20}, {.color = {0.2F, 0.4F, 0.6F, 1}});
  child.stroke_rect({2, 2, 18, 18}, {.color = {1, 1, 1, 1}, .stroke_width = 2});
  const DisplayListRef nested = child.finish();
  Canvas canvas({0, 0, 100, 60});
  canvas.fill_rect({1.3F, 1.6F, 20.5F, 10.4F}, {.color = {1, 0, 0, 1}});
  canvas.fill_rect({22, 2, 40, 12}, {.color = {0, 0.5F, 0, 0.5F}});
  for (int width = 1; width <= 3; width++) {
    const float x = 42.0F + (18.0F * static_cast<float>(width - 1));
    canvas.stroke_rect(
        {x, 2, x + 16, 16},
        {.color = {0, 0, 1, 1}, .stroke_width = static_cast<float>(width)});
  }
  const std::array<Line, 4> lines = {
      Line{.p0 = {2.5F, 20.5F}, .p1 = {30.5F, 20.5F}, .color = {1, 0, 0, 1}},
      Line{.p0 = {2, 24}, .p1 = {30, 24}, .color = {0, 0, 1, 1}},
      Line{
          .p0 = {34.5F, 20.5F}, .p1 = {34.5F, 40.5F}, .color = {0, 0.6F, 0, 1}},
      Line{.p0 = {38, 20}, .p1 = {38, 40}, .color = {0.5F, 0, 0.5F, 1}}};
  canvas.draw_lines(lines, 1, Paint::Cap::butt);
  canvas.draw_lines(lines, 2, Paint::Cap::square);
  canvas.save();
  canvas.clip_rect({50, 20, 90, 58});
  canvas.clip_out_rect({60, 30, 70, 40});
  canvas.draw_list(nested, {55, 25});
  canvas.restore();
  const DisplayListRef list = canvas.finish();

  for (const float scale : {1.0F, 1.5F, 2.0F}) {
    // When
    const ImageComparison comparison =
        compare(*list, scale, Tolerance::exact());

    // Then
    EXPECT_TRUE(comparison.passed)
        << "scale " << scale << ": " << comparison.describe();
  }
}

// Every drawing method of \a look in every state, recorded on 100 × 40 and
// rendered by both backends: pixel for pixel the same, except the methods
// in \a antialiased, which must look alike.
void expect_look_alike(const look::ControlLook& look,
                       const std::set<std::string>& antialiased) {
  const FixedTextSystem text;
  const gfx::extension::Caps caps;
  for (const LookCall& call : every_look_call(look)) {
    for (const look::ControlStateFlags state : look_states()) {
      Canvas canvas({0, 0, 100, 40});
      canvas.fill_rect({0, 0, 100, 40}, {.color = {1, 1, 1, 1}});
      look::DrawContext context{.canvas = canvas,
                                .caps = caps,
                                .palette = look::Palette::light(),
                                .text = text,
                                .scale = 1};
      gfx::Rect rect{0, 0, 100, 40};
      call.draw(context, rect, state);
      const DisplayListRef list = canvas.finish();
      const auto [reference, actual] = render_both(*list, 1);
      if (!antialiased.contains(call.name)) {
        const ImageComparison comparison =
            compare_images(reference, actual, Tolerance::exact());
        EXPECT_TRUE(comparison.passed) << call.name << " flags " << state.raw()
                                       << ": " << comparison.describe();
        continue;
      }
      const RasterizerComparison alike = compare_rasterizers(reference, actual);
      EXPECT_TRUE(alike.passed)
          << call.name << " flags " << state.raw() << ": " << alike.describe();
    }
  }
}

TEST(CrossBackendTest, TheBeOSLookLooksTheSame) {
  // What is tested: Every drawing method of the BeOS look in every state
  // (test::every_look_call()), rendered by Skia and Blend2D.
  // Success criteria: Pixel for pixel the same, except the five methods
  // with antialiased shapes (arrows, the check mark, radio buttons,
  // slider triangles, scroll bar arrows), which look alike: on average at
  // most 3/255 apart, at most 0.5 % of the pixels more than 64/255.
  // Why it matters: Conformance level C1× (21.4): every axis-parallel
  // primitive of the BeOS corpus is pixel-identical on both backends;
  // antialiased edges are where two rasterizers may differ.
  //
  // When / Then
  expect_look_alike(*look::create_be_look(),
                    {"DrawArrowShape", "DrawCheckBox", "DrawRadioButton",
                     "DrawSliderTriangle", "DrawScrollBarButton"});
}

TEST(CrossBackendTest, TheHaikuLookLooksTheSame) {
  // What is tested: Every drawing method of the Haiku look in every
  // state, rendered by Skia and Blend2D.
  // Success criteria: The methods without gradients or rounded corners
  // are pixel for pixel the same; the others look alike as in
  // TheBeOSLookLooksTheSame (their gradients are at most 1/255 apart).
  // Why it matters: Conformance level C2 on all backends (21.4): the
  // Haiku look's gradients and rounded corners must not depend on the
  // backend beyond its rasterizer.
  //
  // When / Then
  expect_look_alike(
      *look::create_haiku_look(),
      {"DrawArrowShape", "DrawButtonBackground", "DrawButtonFrame",
       "DrawButtonWithPopUpBackground", "DrawCheckBox", "DrawMenuBarBackground",
       "DrawMenuFieldBackground", "DrawMenuFieldFrame",
       "DrawMenuItemBackground", "DrawRadioButton", "DrawScrollBarButton",
       "DrawScrollBarThumb", "DrawSliderBar", "DrawSliderTriangle",
       "DrawStatusBar"});
}

TEST(CrossBackendTest, TheFlatLookLooksTheSame) {
  // What is tested: Every drawing method of the flat look in every state,
  // rendered by Skia and Blend2D.
  // Success criteria: Pixel for pixel the same, except the methods the
  // Haiku look draws with gradients or rounded corners and three more
  // the flat look draws so (the gradient of the scroll bar background,
  // the rounded slider thumb and text control border), which look alike
  // as in TheBeOSLookLooksTheSame.
  // Why it matters: Conformance level C2 on all backends (21.4), also for
  // the look that derives from the Haiku look.
  //
  // When / Then
  expect_look_alike(
      *look::create_flat_look(),
      {"DrawArrowShape", "DrawButtonBackground", "DrawButtonFrame",
       "DrawButtonWithPopUpBackground", "DrawCheckBox", "DrawMenuBarBackground",
       "DrawMenuFieldBackground", "DrawMenuFieldFrame",
       "DrawMenuItemBackground", "DrawRadioButton", "DrawScrollBarBackground",
       "DrawScrollBarButton", "DrawScrollBarThumb", "DrawSliderBar",
       "DrawSliderThumb", "DrawSliderTriangle", "DrawStatusBar",
       "DrawTextControlBorder"});
}

TEST(CrossBackendTest, TextLooksTheSame) {
  // What is tested: A line of text in the bundled Noto Sans and one in
  // its bold face, 12 px, shaped by the text subsystem, rendered by Skia
  // (FreeType) and Blend2D (its own rasterizer).
  // Success criteria: The text looks alike, as the antialiased shapes of
  // the looks do; the glyphs are at the same places, only their
  // antialiasing differs.
  // Why it matters: Both backends draw the glyph runs of the same font
  // files (specification 10, 14.1); text must not move or change size
  // with the backend.
  //
  // Given
  const auto text = text::FontTextSystem::create_bundled(12);
  ASSERT_TRUE(text.has_value());
  Canvas canvas({0, 0, 220, 50});
  canvas.fill_rect({0, 0, 220, 50}, {.color = {1, 1, 1, 1}});
  (*text)
      ->shape("Haiku's Interface Kit", text::FontRole::plain)
      .draw(canvas, {4, 16}, {.color = {0, 0, 0, 1}});
  (*text)
      ->shape("Quick brown fox", text::FontRole::bold)
      .draw(canvas, {4, 40}, {.color = {0.2F, 0.2F, 0.6F, 1}});
  const DisplayListRef list = canvas.finish();

  // When
  const auto [reference, actual] = render_both(*list, 1, (*text)->fonts());

  // Then
  const RasterizerComparison alike = compare_rasterizers(reference, actual);
  EXPECT_TRUE(alike.passed) << alike.describe();
}

TEST(CrossBackendTest, TurnedTextLooksTheSame) {
  // What is tested: "Tabs" in the bundled Noto Sans, 12 px, drawn four
  // times around the middle of 120 × 120 pixels: upright above it, turned
  // clockwise right of it, half a turn below it, counterclockwise left of
  // it (Canvas::set_text_turn()); rendered by Skia and Blend2D; then the
  // clockwise one alone by each.
  // Success criteria: Both backends draw the turned text alike; the ink
  // of the clockwise text alone is higher than wide with each backend.
  // Why it matters: The labels of side tabs are turned glyph runs
  // (specification 16); every backend must turn them, the same way.
  //
  // Given
  const auto text = text::FontTextSystem::create_bundled(12);
  ASSERT_TRUE(text.has_value());
  const auto word = (*text)->shape("Tabs", text::FontRole::plain);
  const auto turned = [&](std::initializer_list<QuarterTurn> turns) {
    Canvas canvas({0, 0, 120, 120});
    canvas.fill_rect({0, 0, 120, 120}, {.color = {1, 1, 1, 1}});
    for (const QuarterTurn turn : turns) {
      canvas.set_text_turn(turn, {60, 60});
      word.draw(canvas, {45, 30}, {.color = {0, 0, 0, 1}});
    }
    return canvas.finish();
  };
  const DisplayListRef all =
      turned({QuarterTurn::none, QuarterTurn::clockwise, QuarterTurn::half,
              QuarterTurn::counterclockwise});
  const DisplayListRef clockwise = turned({QuarterTurn::clockwise});
  // the size of the ink (not white) of \a image
  const auto ink = [](const Image& image) {
    std::int32_t x0 = image.width();
    std::int32_t y0 = image.height();
    std::int32_t x1 = -1;
    std::int32_t y1 = -1;
    for (std::int32_t y = 0; y < image.height(); y++) {
      for (std::int32_t x = 0; x < image.width(); x++) {
        if (image.at(x, y).r < 200) {
          x0 = std::min(x0, x);
          y0 = std::min(y0, y);
          x1 = std::max(x1, x);
          y1 = std::max(y1, y);
        }
      }
    }
    return std::pair{x1 - x0 + 1, y1 - y0 + 1};
  };

  // When
  const auto [reference, actual] = render_both(*all, 1, (*text)->fonts());
  const auto [skia_turned, blend2d_turned] =
      render_both(*clockwise, 1, (*text)->fonts());

  // Then
  const RasterizerComparison alike = compare_rasterizers(reference, actual);
  EXPECT_TRUE(alike.passed) << alike.describe();
  for (const Image* image : {&skia_turned, &blend2d_turned}) {
    const auto [width, height] = ink(*image);
    EXPECT_GT(height, 2 * width) << width << " x " << height;
    EXPECT_GT(width, 4);
  }
}

TEST(CrossBackendTest, FalseBoldLooksTheSame) {
  // What is tested: "Haiku" in the bundled Noto Sans, 16 px, once plain
  // and once with a false bold width of 0.75 pixels, rendered by Skia and
  // Blend2D.
  // Success criteria: The plain text looks alike (the usual limits of
  // 21.2); the false bold text differs between the backends at most a
  // quarter more than the plain one (thickened glyphs have more edge
  // pixels and close narrow counters, where the rasterizers' coverage
  // differs most), with at most 1 % of the pixels more than 64/255 apart;
  // with each backend its ink (pixels darker than the middle gray) covers
  // clearly more than the plain text's.
  // Why it matters: False bold (Haiku's SetFalseBoldWidth(),
  // specification 16) thickens the glyphs on every backend, the same way.
  //
  // Given
  const auto text = text::FontTextSystem::create_bundled(16);
  ASSERT_TRUE(text.has_value());
  const auto drawn = [&](float bold) {
    Canvas canvas({0, 0, 80, 30});
    canvas.fill_rect({0, 0, 80, 30}, {.color = {1, 1, 1, 1}});
    text::ShapedText shaped = (*text)->shape("Haiku", text::FontRole::plain);
    shaped.false_bold_width = bold;
    shaped.draw(canvas, {4, 22}, {.color = {0, 0, 0, 1}});
    return canvas.finish();
  };
  const auto ink = [](const Image& image) {
    std::int32_t count = 0;
    for (std::int32_t y = 0; y < image.height(); y++) {
      for (std::int32_t x = 0; x < image.width(); x++) {
        count += image.at(x, y).r < 128 ? 1 : 0;
      }
    }
    return count;
  };

  // When
  const auto [skia_plain, blend2d_plain] =
      render_both(*drawn(0), 1, (*text)->fonts());
  const auto [skia_bold, blend2d_bold] =
      render_both(*drawn(0.75F), 1, (*text)->fonts());

  // Then
  const RasterizerComparison plain =
      compare_rasterizers(skia_plain, blend2d_plain);
  const RasterizerComparison bold =
      compare_rasterizers(skia_bold, blend2d_bold);
  EXPECT_TRUE(plain.passed) << plain.describe();
  EXPECT_LE(bold.mean_difference, plain.mean_difference * 1.25)
      << bold.describe();
  EXPECT_LE(bold.strong_pixels, skia_bold.width() * skia_bold.height() / 100)
      << bold.describe();
  EXPECT_GT(ink(skia_bold), ink(skia_plain) * 5 / 4)
      << ink(skia_bold) << " " << ink(skia_plain);
  EXPECT_GT(ink(blend2d_bold), ink(blend2d_plain) * 5 / 4)
      << ink(blend2d_bold) << " " << ink(blend2d_plain);
}

// Two frames on one surface of \a BackendT at \a scale: the first all red,
// the second only \a damage anew, its list all blue; the pixels read.
template <typename BackendT>
Image partial_frame(float scale, std::span<const Rect> damage,
                    bool linear_between = false) {
  Canvas red({0, 0, 10, 10});
  red.fill_rect({0, 0, 10, 10}, {.color = {1, 0, 0, 1}});
  Canvas blue({0, 0, 10, 10});
  blue.fill_rect({0, 0, 10, 10}, {.color = {0, 0, 1, 1}});
  BackendT backend;
  const gfx::extension::SurfaceRef surface =
      backend.create_offscreen_surface({10 * scale, 10 * scale}, scale);
  backend.begin_frame(*surface, {1, 1, 1, 1});
  backend.render(*red.finish(), {0, 0});
  backend.end_frame(*surface);
  if (linear_between) {
    backend.set_blending(gfx::extension::Blending::linear);
  }
  backend.begin_partial_frame(*surface, {1, 1, 1, 1}, damage);
  backend.render(*blue.finish(), {0, 0});
  backend.end_frame(*surface);
  const std::optional<gfx::extension::CpuPixels> pixels = surface->pixels();
  return pixels.has_value() ? Image::from_cpu_pixels(*pixels) : Image();
}

TEST(CrossBackendTest, PartialFramesKeepTheRest) {
  // What is tested: With Skia and with Blend2D: a surface drawn all red,
  // then a partial frame with the damage (2, 2) to (5, 4) whose list is
  // all blue; at scale 2 the damage (1.25, 1.25) to (2.5, 2.5); with Skia
  // a partial frame after switching to linear blending; a damage that is
  // not finite.
  // Success criteria: Blue inside the damage, red outside; at scale 2 the
  // damage rounded outwards to device pixels (2, 2) to (5, 5); Skia's
  // surface made anew for linear blending and the infinite damage draw
  // all of it blue. Blend2D clips to the rectangle around the damage, so
  // both damages there are one rectangle.
  // Why it matters: A window rasters only what changed (specification
  // 24.12); the rest of its surface must keep what the frames before drew.
  //
  // Given
  const std::array<Rect, 1> damage = {Rect{2, 2, 5, 4}};
  const std::array<Rect, 1> fractional = {Rect{1.25F, 1.25F, 2.5F, 2.5F}};
  const std::array<Rect, 1> infinite = {Rect{0, 0, INFINITY, 10}};
  constexpr Rgba8 blue{.r = 0, .g = 0, .b = 255, .a = 255};
  constexpr Rgba8 red_pixel{.r = 255, .g = 0, .b = 0, .a = 255};

  // When
  const Image skia = partial_frame<SkiaBackend>(1, damage);
  const Image blend2d = partial_frame<Blend2DBackend>(1, damage);
  const Image skia_scaled = partial_frame<SkiaBackend>(2, fractional);
  const Image blend2d_scaled = partial_frame<Blend2DBackend>(2, fractional);
  const Image adapted = partial_frame<SkiaBackend>(1, damage, true);
  const Image all = partial_frame<SkiaBackend>(1, infinite);

  // Then
  for (const Image* image : {&skia, &blend2d}) {
    EXPECT_EQ(image->at(2, 2), blue);
    EXPECT_EQ(image->at(4, 3), blue);
    EXPECT_EQ(image->at(5, 3), red_pixel);
    EXPECT_EQ(image->at(2, 4), red_pixel);
    EXPECT_EQ(image->at(1, 1), red_pixel);
  }
  for (const Image* image : {&skia_scaled, &blend2d_scaled}) {
    EXPECT_EQ(image->at(2, 2), blue);
    EXPECT_EQ(image->at(4, 4), blue);
    EXPECT_EQ(image->at(5, 5), red_pixel);
    EXPECT_EQ(image->at(1, 1), red_pixel);
  }
  EXPECT_EQ(adapted.at(8, 8), blue);
  EXPECT_EQ(all.at(8, 8), blue);
}

}  // namespace
