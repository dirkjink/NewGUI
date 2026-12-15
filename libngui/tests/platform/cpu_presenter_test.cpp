/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */

#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/int_rect.hpp>
#include <libngui/platform/cpu_presenter.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include <gtest/gtest.h>

#include <libngui/gfx/dump_backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>

namespace {

using namespace ngui;
using namespace ngui::platform;

// 4 × 3 pixels, each (x, y, 10 * x + y, 255) in its byte order.
std::vector<std::byte> numbered(std::size_t stride) {
  std::vector<std::byte> bytes(stride * 3, std::byte{0xee});
  for (std::size_t y = 0; y < 3; y++) {
    for (std::size_t x = 0; x < 4; x++) {
      const std::span<std::byte> p =
          std::span(bytes).subspan((y * stride) + (x * 4), 4);
      p[0] = static_cast<std::byte>(x);
      p[1] = static_cast<std::byte>(y);
      p[2] = static_cast<std::byte>((10 * x) + y);
      p[3] = std::byte{255};
    }
  }
  return bytes;
}

TEST(CpuPresenterTest, OnlyTheDirtyRegionsAreCopied) {
  // What is tested: copy_pixels() from a 4 × 3 source with padded rows to a
  // target of another byte order and stride, with one region inside, one
  // reaching over the edge and one empty.
  // Success criteria: Exactly the pixels of the regions, clipped to the
  // images, arrive, red and blue swapped; all others keep their old
  // value; the count of copied pixels is returned.
  // Why it matters: The CPU presenter copies only the union of the
  // invalidated areas into the window (specification 12); a wrong clip
  // would write outside the window's buffer.
  //
  // Given
  const std::vector<std::byte> source_bytes = numbered(20);
  const gfx::extension::CpuPixels source{
      .width = 4,
      .height = 3,
      .stride = 20,
      .format = gfx::extension::PixelFormat::bgra8_premul,
      .bytes = source_bytes};
  std::vector<std::byte> target_bytes(static_cast<std::size_t>(16 * 3),
                                      std::byte{0});
  const PixelTarget target{.width = 4,
                           .height = 3,
                           .stride = 16,
                           .format = gfx::extension::PixelFormat::rgba8_premul,
                           .bytes = target_bytes};
  const std::array<gfx::IntRect, 3> regions = {
      {{.x0 = 1, .y0 = 0, .x1 = 2, .y1 = 1},
       {.x0 = 2, .y0 = 2, .x1 = 9, .y1 = 9},
       {.x0 = 3, .y0 = 1, .x1 = 3, .y1 = 2}}};

  // When
  const std::int64_t copied = copy_pixels(source, target, regions);

  // Then
  EXPECT_EQ(copied, 3);
  const auto at = [&](int x, int y) {
    const int at = (y * 16) + (x * 4);
    const std::span<const std::byte> p =
        std::span(target_bytes).subspan(static_cast<std::size_t>(at), 4);
    return std::array<int, 4>{static_cast<int>(p[0]), static_cast<int>(p[1]),
                              static_cast<int>(p[2]), static_cast<int>(p[3])};
  };
  EXPECT_EQ(at(1, 0), (std::array<int, 4>{10, 0, 1, 255}));
  EXPECT_EQ(at(2, 2), (std::array<int, 4>{22, 2, 2, 255}));
  EXPECT_EQ(at(3, 2), (std::array<int, 4>{32, 2, 3, 255}));
  EXPECT_EQ(at(0, 0), (std::array<int, 4>{0, 0, 0, 0}));
  EXPECT_EQ(at(3, 1), (std::array<int, 4>{0, 0, 0, 0}));
}

TEST(CpuPresenterTest, TooSmallBuffersAreRefused) {
  // What is tested: copy_pixels() with a source and a target whose bytes do
  // not cover their size and stride, and with the same byte order.
  // Success criteria: Nothing is copied from or into a short buffer; with
  // matching byte orders the bytes are copied unchanged.
  // Why it matters: The buffers come from a window system that may have
  // resized the window meanwhile; a short buffer must not be overrun.
  //
  // Given
  const std::vector<std::byte> source_bytes = numbered(16);
  const gfx::extension::CpuPixels source{
      .width = 4,
      .height = 3,
      .stride = 16,
      .format = gfx::extension::PixelFormat::bgra8_premul,
      .bytes = source_bytes};
  std::vector<std::byte> short_bytes(static_cast<std::size_t>(16 * 2));
  std::vector<std::byte> target_bytes(static_cast<std::size_t>(16 * 3));
  const std::array<gfx::IntRect, 1> all = {
      {{.x0 = 0, .y0 = 0, .x1 = 4, .y1 = 3}}};

  // When / Then
  EXPECT_EQ(copy_pixels(source,
                        {4, 3, 16, gfx::extension::PixelFormat::bgra8_premul,
                         short_bytes},
                        all),
            0);
  const gfx::extension::CpuPixels short_source{
      .width = 4,
      .height = 3,
      .stride = 16,
      .format = gfx::extension::PixelFormat::bgra8_premul,
      .bytes = std::span(source_bytes).first(30)};
  EXPECT_EQ(copy_pixels(short_source,
                        {4, 3, 16, gfx::extension::PixelFormat::bgra8_premul,
                         target_bytes},
                        all),
            0);
  EXPECT_EQ(copy_pixels(source,
                        {4, 3, 16, gfx::extension::PixelFormat::bgra8_premul,
                         target_bytes},
                        all),
            12);
  EXPECT_EQ(target_bytes, source_bytes);
}

TEST(CpuPresenterTest, WindowSurfacesHaveTheWindowsDevicePixels) {
  // What is tested: Backend::create_window_surface() of the dump backend
  // for a window of 100 × 50 logical pixels at scale 2, and for a GPU
  // surface.
  // Success criteria: A CPU surface of 200 × 100 device pixels at scale
  // 2; nullptr for SurfaceKind::gpu.
  // Why it matters: The surface a window renders into must match the
  // pixels the presenter copies into the window.
  //
  // Given
  gfx::DumpBackend backend;
  gfx::extension::NativeWindow window;
  window.size = {100, 50};
  window.scale = 2;

  // When
  const gfx::extension::SurfaceRef surface = backend.create_window_surface(
      window, gfx::extension::SurfaceKind::cpu_raster);

  // Then
  ASSERT_NE(surface, nullptr);
  EXPECT_EQ(surface->device_size(), (gfx::Size{200, 100}));
  EXPECT_EQ(surface->scale(), 2);
  EXPECT_EQ(
      backend.create_window_surface(window, gfx::extension::SurfaceKind::gpu),
      nullptr);
}

}  // namespace
