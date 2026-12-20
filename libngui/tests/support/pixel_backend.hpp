/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/error.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/extension/native_window.hpp>

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace ngui::test {

// A backend whose surfaces have pixel buffers but which draws nothing, so
// that a window's frames reach its platform window's presenter without
// Skia. Counts the lists it renders and records the fonts added to it in
// #added_fonts, if set (read it once the window has quit).
class PixelBackend : public gfx::extension::Backend {
 public:
  class PixelSurface : public gfx::extension::Surface {
   public:
    PixelSurface(gfx::Size device, float scale)
        : device_{std::round(device.w), std::round(device.h)},
          scale_(scale),
          bytes_(static_cast<std::size_t>(device_.w * device_.h * 4)) {}

    [[nodiscard]] gfx::Size device_size() const override { return device_; }

    [[nodiscard]] float scale() const override { return scale_; }

    [[nodiscard]] gfx::extension::SurfaceKind kind() const override {
      return gfx::extension::SurfaceKind::cpu_raster;
    }

    [[nodiscard]] std::optional<gfx::extension::CpuPixels> pixels()
        const override {
      const auto width = static_cast<std::int32_t>(device_.w);
      const auto height = static_cast<std::int32_t>(device_.h);
      return gfx::extension::CpuPixels{
          .width = width,
          .height = height,
          .stride = static_cast<std::size_t>(width) * 4,
          .format = gfx::extension::PixelFormat::bgra8_premul,
          .bytes = bytes_};
    }

   private:
    gfx::Size device_;
    float scale_;
    std::vector<std::byte> bytes_;
  };

  [[nodiscard]] gfx::extension::Caps capabilities() const override {
    return {};
  }

  [[nodiscard]] gfx::ImageHandle create_image(
      const gfx::extension::PixelData& /*pixels*/) override {
    return 0;
  }

  void release_image(gfx::ImageHandle /*image*/) override {}

  [[nodiscard]] gfx::extension::SurfaceRef create_window_surface(
      const gfx::extension::NativeWindow& window,
      gfx::extension::SurfaceKind kind) override {
    if (kind != gfx::extension::SurfaceKind::cpu_raster) {
      return nullptr;
    }
    return std::make_shared<PixelSurface>(
        gfx::Size{window.size.w * window.scale, window.size.h * window.scale},
        window.scale);
  }

  [[nodiscard]] gfx::extension::SurfaceRef create_offscreen_surface(
      gfx::Size device, float scale) override {
    return std::make_shared<PixelSurface>(device, scale);
  }

  void resize_surface(gfx::extension::Surface& /*surface*/,
                      gfx::Size /*device*/, float /*scale*/) override {}

  void begin_frame(gfx::extension::Surface& /*surface*/,
                   const gfx::Color& /*clear*/) override {}

  void render(const gfx::DisplayList& /*list*/,
              gfx::Point /*offset*/) override {
    renders++;
    // font 0 marks a frame among the added fonts
    if (added_fonts != nullptr && mark_renders) {
      added_fonts->push_back(0);
    }
  }

  void end_frame(gfx::extension::Surface& /*surface*/) override {}

  [[nodiscard]] std::expected<void, Error> add_font(
      gfx::FontId font, std::span<const std::byte> /*font_file*/,
      std::uint32_t /*face_index*/ = 0) override {
    if (added_fonts != nullptr) {
      added_fonts->push_back(font);
    }
    return {};
  }

  std::atomic<int> renders = 0;
  std::shared_ptr<std::vector<gfx::FontId>> added_fonts;
  bool mark_renders = false;
};

}  // namespace ngui::test
