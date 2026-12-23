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

#include <benchmark/benchmark.h>
#include <libngui/gfx/canvas.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/line.hpp>
#include <libngui/gfx/linear_gradient.hpp>
#include <libngui/gfx/rrect.hpp>
#include <libngui/gfx/skia_backend.hpp>
#include <libngui/text/text_system.hpp>

#include <array>
#include <optional>
#include <string>
#include <vector>
#ifdef NGUI_BENCH_WITH_BLEND2D
#  include <libngui/gfx/blend2d_backend.hpp>
#endif

namespace ngui_bench_app {

namespace {

using namespace ngui;

constexpr float side = 512;
constexpr float cell_size = 64;
constexpr std::array<int, 7> counts = {1, 4, 16, 32, 64, 128, 256};

// The controls under a clip of \a count strips.
gfx::DisplayListRef clipped_controls(int count) {
  gfx::Canvas canvas({0, 0, side, side});
  const float strip = side / static_cast<float>(count);
  for (int i = 1; i < count; i++) {
    const float y = strip * static_cast<float>(i);
    canvas.clip_out_rect({0, y - 1, side, y});
  }
  const std::array<gfx::GradientStop, 2> stops = {
      gfx::GradientStop{.offset = 0, .color = {0.95F, 0.95F, 0.95F, 1}},
      gfx::GradientStop{.offset = 1, .color = {0.75F, 0.75F, 0.75F, 1}}};
  const text::ShapedText label =
      text::TextSystem::get_default().shape("Button", text::FontRole::plain);
  const std::vector<gfx::GlyphRun> runs = label.runs();
  for (int row = 0; static_cast<float>(row) * cell_size < side; row++) {
    const float y = static_cast<float>(row) * cell_size;
    for (int column = 0; static_cast<float>(column) * cell_size < side;
         column++) {
      const float x = static_cast<float>(column) * cell_size;
      const gfx::Rect cell{x + 4, y + 4, x + cell_size - 4, y + cell_size - 4};
      const auto gradient = gfx::LinearGradient::create(
          {x, y + 4}, {x, y + cell_size - 4}, stops);
      canvas.fill_rrect(
          {.rect = cell, .radii = gfx::Radii::uniform(4)},
          {.gradient =
               gradient.has_value() ? std::optional(*gradient) : std::nullopt});
      canvas.stroke_rrect({.rect = cell, .radii = gfx::Radii::uniform(4)},
                          {.color = {0.4F, 0.4F, 0.4F, 1}});
      canvas.fill_rect({x + 8, y + 8, x + 20, y + 20},
                       {.color = {0.2F, 0.4F, 0.8F, 1}});
      constexpr gfx::Color line_color{0.6F, 0.6F, 0.6F, 1};
      const std::array<gfx::Line, 2> lines = {
          gfx::Line{.p0 = {x + 8, y + 40},
                    .p1 = {x + cell_size - 8, y + 40},
                    .color = line_color},
          gfx::Line{.p0 = {x + 8, y + 44},
                    .p1 = {x + cell_size - 8, y + 44},
                    .color = line_color}};
      canvas.draw_lines(lines, 1, gfx::Paint::Cap::butt);
      canvas.fill_ellipse({x + 40, y + 8, x + 54, y + 22},
                          {.color = {0.8F, 0.3F, 0.2F, 1}});
      for (const gfx::GlyphRun& run : runs) {
        canvas.draw_glyph_run(run, {x + 8, y + 34}, {.color = {0, 0, 0, 1}});
      }
    }
  }
  return canvas.finish();
}

template <typename Backend>
void clip_benchmark(benchmark::State& state, int count) {
  const gfx::DisplayListRef list = clipped_controls(count);
  Backend backend;
  for (const text::FontFile& font : text::TextSystem::get_default().fonts()) {
    (void)backend.add_font(font.id, font.data, font.face_index);
  }
  const gfx::extension::SurfaceRef surface =
      backend.create_offscreen_surface({side, side}, 1);
  for ([[maybe_unused]] auto _ : state) {
    backend.begin_frame(*surface, {1, 1, 1, 1});
    backend.render(*list, {0, 0});
    backend.end_frame(*surface);
    benchmark::DoNotOptimize(surface->pixels());
  }
  state.counters["rects"] = count;
}

}  // namespace

void register_clip_benchmarks() {
  for (const int count : counts) {
    benchmark::RegisterBenchmark("Clip/Skia/" + std::to_string(count),
                                 [=](benchmark::State& state) {
                                   clip_benchmark<gfx::SkiaBackend>(state,
                                                                    count);
                                 })
        ->Unit(benchmark::kMillisecond)
        ->Iterations(20);
#ifdef NGUI_BENCH_WITH_BLEND2D
    benchmark::RegisterBenchmark("Clip/Blend2D/" + std::to_string(count),
                                 [=](benchmark::State& state) {
                                   clip_benchmark<gfx::Blend2DBackend>(state,
                                                                       count);
                                 })
        ->Unit(benchmark::kMillisecond)
        ->Iterations(20);
#endif
  }
}

}  // namespace ngui_bench_app
