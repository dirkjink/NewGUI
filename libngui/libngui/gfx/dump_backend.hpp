/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief DumpBackend: a backend that keeps each frame as text instead of
/// pixels.

#include <libngui/export.hpp>
#include <libngui/gfx/extension/backend.hpp>

#include <atomic>
#include <cstdint>
#include <optional>
#include <string>

namespace ngui::gfx {

/// A surface of the DumpBackend: it keeps the text of the last frame instead of
/// pixels.
class LIBNGUI_EXPORT DumpSurface : public extension::Surface {
 public:
  /// A surface of \a device pixels at \a scale.
  /// \param device Its size, in device pixels.
  /// \param scale Device pixels per logical pixel.
  DumpSurface(Size device, float scale);

  /// Size in device pixels.
  /// \return The size, in device pixels.
  [[nodiscard]] Size device_size() const override;
  /// Device pixels per logical pixel.
  /// \return Device pixels per logical pixel.
  [[nodiscard]] float scale() const override;
  /// Always SurfaceKind::cpu_raster.
  /// \return SurfaceKind::cpu_raster.
  [[nodiscard]] extension::SurfaceKind kind() const override;
  /// Nothing: the dump backend does not rasterize.
  /// \return std::nullopt.
  [[nodiscard]] std::optional<extension::CpuPixels> pixels() const override;

  /// The text of the last finished frame.
  /// \return The text of the last finished frame; empty before the first one.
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
  /// \return The capabilities of the core profile, with no optional feature.
  [[nodiscard]] extension::Caps capabilities() const override;
  /// A new handle; the pixels are not kept.
  /// \param pixels The image's pixels; only checked for validity.
  /// \return A new handle; 0 if \a pixels is invalid.
  [[nodiscard]] ImageHandle create_image(
      const extension::PixelData& pixels) override;
  /// Nothing to free.
  /// \param image The handle; ignored.
  void release_image(ImageHandle image) override;
  /// A DumpSurface of the window's size; nullptr for SurfaceKind::gpu.
  /// \param window The window; its size in logical pixels times its scale gives
  /// the surface's size in device pixels.
  /// \param kind The kind asked for; only SurfaceKind::cpu_raster is made.
  /// \return The new surface; nullptr for another kind or a size or scale that
  /// is empty or not finite.
  [[nodiscard]] extension::SurfaceRef create_window_surface(
      const extension::NativeWindow& window,
      extension::SurfaceKind kind) override;
  /// A DumpSurface.
  /// \param device Its size, in device pixels; not empty and finite.
  /// \param scale Device pixels per logical pixel; positive and finite.
  /// \return The new surface; nullptr for an empty or not finite size or scale.
  [[nodiscard]] extension::SurfaceRef create_offscreen_surface(
      Size device, float scale) override;
  /// Changes size and scale of a DumpSurface.
  /// \param surface The surface; nothing happens if it is no DumpSurface.
  /// \param device The new size, in device pixels; ignored if empty or not
  /// finite.
  /// \param scale The new device pixels per logical pixel; ignored unless
  /// positive and finite.
  void resize_surface(extension::Surface& surface, Size device,
                      float scale) override;
  /// Starts the text of a frame.
  /// \param surface The surface the frame is for; frames of other surfaces than
  /// DumpSurface are dropped.
  /// \param clear The color the frame is cleared with, written in the `frame`
  /// line.
  void begin_frame(extension::Surface& surface, const Color& clear) override;
  /// Appends the dump of \a list.
  /// \param list The display list to dump.
  /// \param offset Where the list is drawn, in logical pixels; written in the
  /// `render` line.
  void render(const DisplayList& list, Point offset) override;
  /// Makes the frame the surface's text().
  /// \param surface The surface begin_frame() started the frame for; nothing
  /// happens for another one.
  void end_frame(extension::Surface& surface) override;

 private:
  std::atomic<ImageHandle> last_image_ = 0;
  DumpSurface* current_ = nullptr;
};

}  // namespace ngui::gfx
