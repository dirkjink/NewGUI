/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Blend2DBackend: the second CPU backend, drawing with Blend2D.

#include <cstddef>
#include <memory>
#include <span>

#include <libngui/export_blend2d.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>

namespace ngui::gfx {

/// The Blend2D backend (specification 14): a second, independent CPU backend
/// that proves the canvas layer is exchangeable (conformance level C1×, 21.4);
/// renders DisplayLists with Blend2D into PRGB32 images (premultiplied,
/// blending in the encoded space, 4.3). Part of the library ngui_blend2d, built
/// with LIBNGUI_WITH_BLEND2D; this header includes no Blend2D header.
///
/// - **A1:** axis-parallel rectangles, rectangle frames and axis-parallel
///   lines are filled in device pixels with edges rounded to whole pixels
///   after scaling (`floor(v + 0.5)`), so Blend2D's analytic antialiasing
///   covers them fully; frames as four rectangles. They are pixel for pixel
///   the same as with the Skia backend.
/// - **A2:** everything else is antialiased (Blend2D always is, so
///   Paint::antialias false is not honored).
/// - **Clip:** Blend2D clips to one rectangle only; an operation is drawn
///   once for each rectangle of its clip region (fan-out, 14.2).
/// - **Gradients** are interpolated without premultiplication
///   (specification 8): stops of different opacity are subdivided, since
///   Blend2D interpolates premultiplied.
/// - **Images** come from ImageRegistry::get_default(); **fonts** must be
///   added with add_font() before a glyph run can be drawn; a run in an
///   unknown font is skipped.
///
/// Window surfaces are CPU images of the window's size; the CPU presenter of
/// the platform layer shows them (specification 12).
class LIBNGUI_BLEND2D_EXPORT Blend2DBackend : public extension::Backend {
 public:
  /// A backend without surfaces, images or fonts.
  Blend2DBackend();
  /// Detaches from ImageRegistry::get_default().
  ~Blend2DBackend() override;
  Blend2DBackend(const Blend2DBackend&) = delete;
  Blend2DBackend& operator=(const Blend2DBackend&) = delete;
  Blend2DBackend(Blend2DBackend&&) = delete;
  Blend2DBackend& operator=(Blend2DBackend&&) = delete;

  /// Adds "blend2d" to \a registry, after Skia (100) by default; false if it is
  /// there.
  static bool add_to_registry(BackendRegistry& registry, int priority = 50);

  /// Makes a font face for \a font from the font file the text subsystem uses
  /// (a copy of the bytes); false if Blend2D cannot read it. Thread-safe.
  bool add_font(FontId font, std::span<const std::byte> font_file,
                std::uint32_t face_index = 0) override;
  /// Blend2D's PNG codec.
  std::expected<std::vector<std::byte>, Error> encode_png(
      const extension::PixelData& pixels) override;

  /// The core profile, Bézier paths and concave polygons.
  [[nodiscard]] extension::Caps capabilities() const override;
  /// A premultiplied copy of \a pixels; 0 if invalid.
  ImageHandle create_image(const extension::PixelData& pixels) override;
  /// Frees the image.
  void release_image(ImageHandle image) override;
  /// A CPU image of the window's size; nullptr for SurfaceKind::gpu.
  extension::SurfaceRef create_window_surface(
      const extension::NativeWindow& window,
      extension::SurfaceKind kind) override;
  /// A CPU image of \a device pixels, rounded.
  extension::SurfaceRef create_offscreen_surface(Size device,
                                                 float scale) override;
  /// A new image of the given size; the content is lost.
  void resize_surface(extension::Surface& surface, Size device,
                      float scale) override;
  /// Clears \a surface to \a clear.
  void begin_frame(extension::Surface& surface, const Color& clear) override;
  /// Clips the frame to the rectangle around \a damage (Blend2D clips to
  /// rectangles only) and clears it there.
  void begin_partial_frame(extension::Surface& surface, const Color& clear,
                           std::span<const Rect> damage) override;
  /// Draws \a list at \a offset (logical pixels).
  void render(const DisplayList& list, Point offset) override;
  /// Ends the frame.
  void end_frame(extension::Surface& surface) override;

 private:
  struct Data;

  std::unique_ptr<Data> data_;
};

}  // namespace ngui::gfx
