/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

// What a clip of many rectangles costs (specification 14.2, open point
// 24.7). Skia clips to the region once (SkRegion); Blend2D clips only to
// rectangles and draws every operation once per rectangle (the fan-out).
// The list is like a window of controls: 8 × 8 cells of 64 pixels, each
// with a gradient in a rounded rectangle, its frame, a fill, two lines, an
// ellipse and a label, 448 operations. The clip takes about the same
// pixels for every n: n horizontal strips over the whole area with a gap
// of one pixel between them, so mostly the number of rectangles changes.

#include <ngui_bench/clip_bench.hpp>

#include <array>
#include <optional>
#include <string>
#include <vector>

#include <benchmark/benchmark.h>

#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/text/text_system.hpp>
#ifdef NGUI_BENCH_WITH_BLEND2D
#include <libngui/gfx/blend2d_backend.hpp>
#endif

namespace ngui_bench_app {

namespace {

using namespace ngui;

constexpr float kSide = 512;
constexpr float kCell = 64;
constexpr std::array<int, 7> kCounts = {1, 4, 16, 32, 64, 128, 256};

// The controls under a clip of \a count strips.
gfx::DisplayListRef ClippedControls(int count) {
  gfx::Canvas canvas({0, 0, kSide, kSide});
  const float strip = kSide / static_cast<float>(count);
  for (int i = 1; i < count; i++) {
    const float y = strip * static_cast<float>(i);
    canvas.clip_out_rect({0, y - 1, kSide, y});
  }
  const std::array<gfx::GradientStop, 2> stops = {
      gfx::GradientStop{0, {0.95f, 0.95f, 0.95f, 1}},
      gfx::GradientStop{1, {0.75f, 0.75f, 0.75f, 1}}};
  const text::ShapedText label =
      text::TextSystem::get_default().shape("Button", text::FontRole::plain);
  const std::vector<gfx::GlyphRun> runs = label.runs();
  for (float y = 0; y < kSide; y += kCell) {
    for (float x = 0; x < kSide; x += kCell) {
      const gfx::Rect cell{x + 4, y + 4, x + kCell - 4, y + kCell - 4};
      const auto gradient =
          gfx::LinearGradient::create({x, y + 4}, {x, y + kCell - 4}, stops);
      canvas.fill_rrect(
          {cell, gfx::Radii::uniform(4)},
          {.gradient =
               gradient.has_value() ? std::optional(*gradient) : std::nullopt});
      canvas.stroke_rrect({cell, gfx::Radii::uniform(4)},
                          {.color = {0.4f, 0.4f, 0.4f, 1}});
      canvas.fill_rect({x + 8, y + 8, x + 20, y + 20},
                       {.color = {0.2f, 0.4f, 0.8f, 1}});
      constexpr gfx::Color kLineColor{0.6f, 0.6f, 0.6f, 1};
      const std::array<gfx::Line, 2> lines = {
          gfx::Line{{x + 8, y + 40}, {x + kCell - 8, y + 40}, kLineColor},
          gfx::Line{{x + 8, y + 44}, {x + kCell - 8, y + 44}, kLineColor}};
      canvas.draw_lines(lines, 1, gfx::Paint::Cap::butt);
      canvas.fill_ellipse({x + 40, y + 8, x + 54, y + 22},
                          {.color = {0.8f, 0.3f, 0.2f, 1}});
      for (const gfx::GlyphRun& run : runs) {
        canvas.draw_glyph_run(run, {x + 8, y + 34}, {.color = {0, 0, 0, 1}});
      }
    }
  }
  return canvas.finish();
}

template <typename Backend>
void ClipBenchmark(benchmark::State& state, int count) {
  const gfx::DisplayListRef list = ClippedControls(count);
  Backend backend;
  for (const text::FontFile& font : text::TextSystem::get_default().fonts()) {
    (void)backend.add_font(font.id, font.data, font.face_index);
  }
  const gfx::extension::SurfaceRef surface =
      backend.create_offscreen_surface({kSide, kSide}, 1);
  for (auto _ : state) {
    backend.begin_frame(*surface, {1, 1, 1, 1});
    backend.render(*list, {0, 0});
    backend.end_frame(*surface);
    benchmark::DoNotOptimize(surface->pixels());
  }
  state.counters["rects"] = count;
}

}  // namespace

void RegisterClipBenchmarks() {
  for (const int count : kCounts) {
    benchmark::RegisterBenchmark("Clip/Skia/" + std::to_string(count),
                                 [=](benchmark::State& state) {
                                   ClipBenchmark<gfx::SkiaBackend>(state,
                                                                   count);
                                 })
        ->Unit(benchmark::kMillisecond)
        ->Iterations(20);
#ifdef NGUI_BENCH_WITH_BLEND2D
    benchmark::RegisterBenchmark("Clip/Blend2D/" + std::to_string(count),
                                 [=](benchmark::State& state) {
                                   ClipBenchmark<gfx::Blend2DBackend>(state,
                                                                      count);
                                 })
        ->Unit(benchmark::kMillisecond)
        ->Iterations(20);
#endif
  }
}

}  // namespace ngui_bench_app
