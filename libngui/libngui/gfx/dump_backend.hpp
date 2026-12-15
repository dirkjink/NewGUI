/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief DumpBackend: a backend that keeps each frame as text instead of
/// pixels.

#include <atomic>
#include <cstdint>
#include <optional>
#include <string>

#include <libngui/export.hpp>
#include <libngui/gfx/extension/backend.hpp>

namespace ngui::gfx {

/// A surface of the DumpBackend: it keeps the text of the last frame instead of
/// pixels.
class LIBNGUI_EXPORT DumpSurface : public extension::Surface {
 public:
  /// A surface of \a device pixels at \a scale.
  DumpSurface(Size device, float scale);

  /// Size in device pixels.
  [[nodiscard]] Size device_size() const override;
  /// Device pixels per logical pixel.
  [[nodiscard]] float scale() const override;
  /// Always SurfaceKind::cpu_raster.
  [[nodiscard]] extension::SurfaceKind kind() const override;
  /// Nothing: the dump backend does not rasterize.
  [[nodiscard]] std::optional<extension::CpuPixels> pixels() const override;

  /// The text of the last finished frame.
  [[nodiscard]] const std::string& text() const;

 private:
  friend class DumpBackend;

  Size device_;
  float scale_;
  std::string frame_;
  std::string text_;
};

/// The dump backend (specification 15) behind the Backend interface: renders
/// nothing, but writes every frame as text, a `frame` line with size, scale and
/// clear color, then each rendered list with dump_text() after a `render` line
/// with its offset. For snapshot tests without a GPU and for debugging;
/// selectable as "dump" in BackendRegistry.
class LIBNGUI_EXPORT DumpBackend : public extension::Backend {
 public:
  /// A backend without surfaces.
  DumpBackend() = default;
  /// Detaches from ImageRegistry::get_default().
  ~DumpBackend() override;
  DumpBackend(const DumpBackend&) = delete;
  DumpBackend& operator=(const DumpBackend&) = delete;
  DumpBackend(DumpBackend&&) = delete;
  DumpBackend& operator=(DumpBackend&&) = delete;

  /// The core profile only.
  [[nodiscard]] extension::Caps capabilities() const override;
  /// A new handle; the pixels are not kept.
  ImageHandle create_image(const extension::PixelData& pixels) override;
  /// Nothing to free.
  void release_image(ImageHandle image) override;
  /// A DumpSurface of the window's size; nullptr for SurfaceKind::gpu.
  extension::SurfaceRef create_window_surface(
      const extension::NativeWindow& window,
      extension::SurfaceKind kind) override;
  /// A DumpSurface.
  extension::SurfaceRef create_offscreen_surface(Size device,
                                                 float scale) override;
  /// Changes size and scale of a DumpSurface.
  void resize_surface(extension::Surface& surface, Size device,
                      float scale) override;
  /// Starts the text of a frame.
  void begin_frame(extension::Surface& surface, const Color& clear) override;
  /// Appends the dump of \a list.
  void render(const DisplayList& list, Point offset) override;
  /// Makes the frame the surface's text().
  void end_frame(extension::Surface& surface) override;

 private:
  std::atomic<ImageHandle> last_image_ = 0;
  DumpSurface* current_ = nullptr;
};

}  // namespace ngui::gfx
