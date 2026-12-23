/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/size.hpp>

#include <optional>

namespace ngui::test {

// A surface of no backend, as another backend's surface looks to this one.
class ForeignSurface : public gfx::extension::Surface {
 public:
  [[nodiscard]] gfx::Size device_size() const override { return {10, 10}; }
  [[nodiscard]] float scale() const override { return 1; }
  [[nodiscard]] gfx::extension::SurfaceKind kind() const override {
    return gfx::extension::SurfaceKind::cpu_raster;
  }
  [[nodiscard]] std::optional<gfx::extension::CpuPixels> pixels()
      const override {
    return std::nullopt;
  }
};

}  // namespace ngui::test
