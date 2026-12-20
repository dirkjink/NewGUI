/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

// Rendering a DisplayList with a backend and reading its pixels, for the
// tests of the backends and of the looks.

#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/text/text_system.hpp>

#include <cstddef>
#include <cstdlib>
#include <ostream>
#include <span>

namespace ngui::test {

using gfx::DisplayListRef;
using gfx::Point;
using gfx::Size;
using gfx::extension::CpuPixels;
using gfx::extension::PixelFormat;
using gfx::extension::SurfaceRef;

struct Rgba {
  int r;
  int g;
  int b;
  int a;

  bool operator==(const Rgba& other) const = default;
};

// GoogleTest finds the printer by this name
// NOLINTNEXTLINE(readability-identifier-naming)
inline void PrintTo(const Rgba& c, std::ostream* out) {
  *out << "(" << c.r << " " << c.g << " " << c.b << " " << c.a << ")";
}

inline constexpr Rgba opaque_white = {.r = 255, .g = 255, .b = 255, .a = 255};
inline constexpr Rgba opaque_red = {.r = 255, .g = 0, .b = 0, .a = 255};
inline constexpr Rgba opaque_blue = {.r = 0, .g = 0, .b = 255, .a = 255};

// Renders a list with a fresh \a BackendT into a new offscreen surface on
// white and keeps it for reading pixels; \a fonts are added to the backend
// first.
template <typename BackendT>
class RenderedWith {
 public:
  RenderedWith(const DisplayListRef& list, Size device, float scale = 1,
               Point offset = {0, 0},
               std::span<const text::FontFile> fonts = {});

  [[nodiscard]] Rgba at(int x, int y) const;

 private:
  BackendT backend_;
  gfx::extension::SurfaceRef surface_;
};

template <typename BackendT>
RenderedWith<BackendT>::RenderedWith(const DisplayListRef& list, Size device,
                                     float scale, Point offset,
                                     std::span<const text::FontFile> fonts)
    : surface_(backend_.create_offscreen_surface(device, scale)) {
  for (const text::FontFile& font : fonts) {
    (void)backend_.add_font(font.id, font.data, font.face_index);
  }
  backend_.begin_frame(*surface_, {1, 1, 1, 1});
  backend_.render(*list, offset);
  backend_.end_frame(*surface_);
}

template <typename BackendT>
Rgba RenderedWith<BackendT>::at(int x, int y) const {
  // an offscreen surface of a CPU backend always has its pixels
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  const gfx::extension::CpuPixels pixels = surface_->pixels().value();
  const std::span<const std::byte> pixel =
      pixels.bytes.subspan((static_cast<std::size_t>(y) * pixels.stride) +
                               (static_cast<std::size_t>(x) * 4),
                           4);
  const auto byte = [&](std::size_t i) { return static_cast<int>(pixel[i]); };
  return pixels.format == gfx::extension::PixelFormat::bgra8_premul
             ? Rgba{byte(2), byte(1), byte(0), byte(3)}
             : Rgba{byte(0), byte(1), byte(2), byte(3)};
}

inline bool near(const Rgba& actual, const Rgba& expected, int tolerance) {
  return std::abs(actual.r - expected.r) <= tolerance &&
         std::abs(actual.g - expected.g) <= tolerance &&
         std::abs(actual.b - expected.b) <= tolerance &&
         std::abs(actual.a - expected.a) <= tolerance;
}

}  // namespace ngui::test
