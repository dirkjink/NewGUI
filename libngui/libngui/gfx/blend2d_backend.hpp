/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Blend2DBackend: the second CPU backend, drawing with Blend2D.

#include <libngui/export_blend2d.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <vector>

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

  /// Adds "blend2d" to \a registry, after Skia (100) by default.
  /// \param registry The registry to add the backend to.
  /// \param priority Its priority there; higher is preferred.
  /// \return Nothing if it was added; BackendRegistry::add()'s error else,
  /// ErrorCode::already_exists if "blend2d" is registered.
  [[nodiscard]] static std::expected<void, Error> add_to_registry(
      BackendRegistry& registry, int priority = 50);

  /// Makes a font face for \a font from the font file the text subsystem uses
  /// (a copy of the bytes). Thread-safe.
  /// \param font The id the glyph runs use for the font; one it has stays.
  /// \param font_file The bytes of the font file; the backend copies them.
  /// \param face_index The face in a collection; 0 for a single font. Blend2D
  /// does not vary fonts: a named instance (the upper 16 bits) is drawn with
  /// the glyphs of the default one, at the positions of the glyph run.
  /// \return Nothing if the face was made; ErrorCode::already_exists if
  /// \a font has one, ErrorCode::bad_data if Blend2D cannot read it.
  [[nodiscard]] std::expected<void, Error> add_font(
      FontId font, std::span<const std::byte> font_file,
      std::uint32_t face_index = 0) override;
  /// Drops every font face add_font() made.
  void remove_fonts() override;
  /// Blend2D's PNG codec.
  /// \param pixels The image to encode, which has to live only during the call.
  /// \return The bytes of the PNG file; ErrorCode::invalid_argument for
  /// invalid \a pixels, ErrorCode::out_of_memory or ErrorCode::io_error if
  /// Blend2D fails.
  [[nodiscard]] std::expected<std::vector<std::byte>, Error> encode_png(
      const extension::PixelData& pixels) override;

  /// The core profile, Bézier paths and concave polygons.
  /// \return The capabilities: core, bezier_paths and concave_polygons.
  [[nodiscard]] extension::Caps capabilities() const override;
  /// A premultiplied copy of \a pixels; 0 if invalid.
  /// \param pixels The image, which has to live only during the call.
  /// \return The backend's handle for the copy; 0 if \a pixels is invalid.
  [[nodiscard]] ImageHandle create_image(
      const extension::PixelData& pixels) override;
  /// Frees the image.
  /// \param image A handle create_image() of this backend returned.
  void release_image(ImageHandle image) override;
  /// A CPU image of the window's size; nullptr for SurfaceKind::gpu.
  /// \param window The platform's window the surface shows in.
  /// \param kind Must be SurfaceKind::cpu_raster.
  /// \return The new surface, shared; nullptr for SurfaceKind::gpu.
  [[nodiscard]] extension::SurfaceRef create_window_surface(
      const extension::NativeWindow& window,
      extension::SurfaceKind kind) override;
  /// A CPU image of \a device pixels, rounded.
  /// \param device The size, in device pixels; rounded to whole pixels.
  /// \param scale Device pixels per logical pixel, greater than 0.
  /// \return The new surface, shared; nullptr if \a device is not finite,
  /// \a scale is not above 0 or the image cannot be made.
  [[nodiscard]] extension::SurfaceRef create_offscreen_surface(
      Size device, float scale) override;
  /// A new image of the given size; the content is lost.
  /// \param surface A surface of this backend.
  /// \param device The new size, in device pixels.
  /// \param scale The new device pixels per logical pixel, greater than 0.
  void resize_surface(extension::Surface& surface, Size device,
                      float scale) override;
  /// Clears \a surface to \a clear.
  /// \param surface The surface to render into, of this backend.
  /// \param clear The color the whole surface is cleared to.
  void begin_frame(extension::Surface& surface, const Color& clear) override;
  /// Clips the frame to the rectangle around \a damage (Blend2D clips to
  /// rectangles only) and clears it there.
  /// \param surface The surface to render into, of this backend.
  /// \param clear The color the damaged area is cleared to.
  /// \param damage The rectangles to draw anew, in logical pixels; empty for
  /// the whole surface.
  void begin_partial_frame(extension::Surface& surface, const Color& clear,
                           std::span<const Rect> damage) override;
  /// Draws \a list at \a offset (logical pixels).
  /// \param list The display list to render.
  /// \param offset Where the list's origin goes on the surface, in logical
  /// pixels.
  void render(const DisplayList& list, Point offset) override;
  /// Ends the frame.
  /// \param surface The surface the frame was begun on.
  void end_frame(extension::Surface& surface) override;

 private:
  struct Data;

  std::unique_ptr<Data> data_;
};

}  // namespace ngui::gfx
