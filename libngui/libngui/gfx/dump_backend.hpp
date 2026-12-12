/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <atomic>
#include <cstdint>
#include <optional>
#include <string>

#include <libngui/export.hpp>
#include <libngui/gfx/extension/backend.hpp>

namespace ngui::gfx {

/*! A surface of the DumpBackend: it keeps the text of the last frame
    instead of pixels. */
class LIBNGUI_EXPORT DumpSurface : public extension::Surface {
 public:
  DumpSurface(Size device, float scale);
  /*!< A surface of \a device pixels at \a scale. */

  Size device_size() const override;
  /*!< Size in device pixels. */
  float scale() const override;
  /*!< Device pixels per logical pixel. */
  extension::SurfaceKind kind() const override;
  /*!< Always SurfaceKind::cpu_raster. */
  std::optional<extension::CpuPixels> pixels() const override;
  /*!< Nothing: the dump backend does not rasterize. */

  const std::string& text() const;
  /*!< The text of the last finished frame. */

 private:
  friend class DumpBackend;

  Size device_;
  float scale_;
  std::string frame_;
  std::string text_;
};

/*! The dump backend (specification 15) behind the Backend interface:
    renders nothing, but writes every frame as text, a `frame` line with
    size, scale and clear color, then each rendered list with dump_text()
    after a `render` line with its offset. For snapshot tests without a GPU
    and for debugging; selectable as "dump" in BackendRegistry.
*/
class LIBNGUI_EXPORT DumpBackend : public extension::Backend {
 public:
  DumpBackend() = default;
  /*!< A backend without surfaces. */
  ~DumpBackend() override;
  /*!< Detaches from ImageRegistry::get_default(). */

  extension::Caps capabilities() const override;
  /*!< The core profile only. */
  ImageHandle create_image(const extension::PixelData& pixels) override;
  /*!< A new handle; the pixels are not kept. */
  void release_image(ImageHandle image) override;
  /*!< Nothing to free. */
  extension::SurfaceRef create_window_surface(
      const extension::NativeWindow& window,
      extension::SurfaceKind kind) override;
  /*!< A DumpSurface of the window's size; nullptr for
       SurfaceKind::gpu. */
  extension::SurfaceRef create_offscreen_surface(Size device,
                                                 float scale) override;
  /*!< A DumpSurface. */
  void resize_surface(extension::Surface& surface, Size device,
                      float scale) override;
  /*!< Changes size and scale of a DumpSurface. */
  void begin_frame(extension::Surface& surface, const Color& clear) override;
  /*!< Starts the text of a frame. */
  void render(const DisplayList& list, Point offset) override;
  /*!< Appends the dump of \a list. */
  void end_frame(extension::Surface& surface) override;
  /*!< Makes the frame the surface's text(). */

 private:
  std::atomic<ImageHandle> last_image_ = 0;
  DumpSurface* current_ = nullptr;
};

}  // namespace ngui::gfx
