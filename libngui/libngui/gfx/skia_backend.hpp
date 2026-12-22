/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief SkiaBackend: the target backend, drawing with Skia.

#include <libngui/export_skia.hpp>
#include <libngui/gfx/backend_registry.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <vector>

class SkCanvas;

namespace ngui::print {
class SkiaPrintService;
}  // namespace ngui::print

namespace ngui::gfx {

class PdfDocument;

/// The Skia backend (specification 13), the target backend: renders
/// DisplayLists with Skia into CPU raster surfaces (N32, premultiplied, without
/// a color space, so blending happens in the encoded space, 4.3). With
/// Blending::linear (set_blending(), specification 24.1) the surfaces are
/// kSRGBA_8888 in linear sRGB: the pixels stay sRGB-encoded, Skia blends and
/// interpolates in linear light; pixels() converts them to the CPU presenter's
/// format, a GPU surface draws into such a target and copies it into the
/// framebuffer at end_frame(). Part of the library ngui_skia, built with
/// LIBNGUI_WITH_SKIA; this header includes no Skia header (13.5).
///
/// - **A1:** axis-parallel rectangles, rectangle frames and axis-parallel
///   lines are drawn without antialiasing, their edges rounded to whole
///   device pixels after scaling (`floor(v + 0.5)`); frames as four
///   rectangles, so they are exact at every scale.
/// - **A2:** everything else is antialiased if the paint says so.
/// - **Clip:** the clip region of each operation, scaled to device pixels
///   and rounded the same way, via `SkRegion` (13.2); nested lists are
///   clipped by their own regions and by the one of their draw_list.
/// - **Images** come from ImageRegistry::get_default(); **fonts** must be
///   added with add_font() before a glyph run can be drawn (13.4); a run in
///   an unknown font is skipped.
///
/// Window surfaces are CPU raster surfaces of the window's size; the CPU
/// presenter of the platform layer shows them (specification 12).
class LIBNGUI_SKIA_EXPORT SkiaBackend : public extension::Backend {
 public:
  /// A backend without surfaces, images or fonts.
  SkiaBackend();
  /// Detaches from ImageRegistry::get_default().
  ~SkiaBackend() override;
  SkiaBackend(const SkiaBackend&) = delete;
  SkiaBackend& operator=(const SkiaBackend&) = delete;
  SkiaBackend(SkiaBackend&&) = delete;
  SkiaBackend& operator=(SkiaBackend&&) = delete;

  /// Adds "skia" to \a registry.
  /// \param registry The registry to add the "skia" factory to.
  /// \param priority Its priority in \a registry; the highest priority is the
  /// default backend.
  /// \return Nothing if it was added; BackendRegistry::add()'s error else,
  /// ErrorCode::already_exists if "skia" is registered.
  [[nodiscard]] static std::expected<void, Error> add_to_registry(
      BackendRegistry& registry, int priority = 100);

  /// Makes a typeface for \a font from the font file the text subsystem uses
  /// (SkFontMgr::makeFromData, a copy of the bytes). Thread-safe.
  /// \param font The font the glyph runs name; one it has stays.
  /// \param font_file The font file's bytes; copied, so they may go after the
  /// call.
  /// \param face_index The face in a font collection; 0 for a single font
  /// file. The upper 16 bits are the named instance of a variable font, from 1;
  /// 0 for the default one.
  /// \return Nothing if Skia read the face; ErrorCode::already_exists if
  /// \a font has a typeface, ErrorCode::invalid_argument for \a face_index
  /// above 0x7fffffff, ErrorCode::bad_data if Skia cannot read the face.
  [[nodiscard]] std::expected<void, Error> add_font(
      FontId font, std::span<const std::byte> font_file,
      std::uint32_t face_index = 0) override;
  /// Drops every typeface add_font() made.
  void remove_fonts() override;
  /// SkPngEncoder with its default options.
  /// \param pixels The pixels to encode.
  /// \return The PNG file's bytes; ErrorCode::invalid_argument for invalid
  /// \a pixels, ErrorCode::io_error if Skia cannot encode them.
  [[nodiscard]] std::expected<std::vector<std::byte>, Error> encode_png(
      const extension::PixelData& pixels) override;

  /// The core profile, paths, linear blending, and GPU surfaces if Skia is
  /// built with OpenGL (phase G).
  /// \return The capabilities; gpu_surfaces only if Skia has OpenGL.
  [[nodiscard]] extension::Caps capabilities() const override;
  /// encoded or linear for the frames begun from now on.
  /// \param blending Blending::encoded or Blending::linear.
  void set_blending(extension::Blending blending) override;
  /// An SkImage copy of \a pixels; 0 if invalid.
  /// \param pixels The pixels to copy.
  /// \return This backend's handle for the image; 0 if \a pixels is invalid.
  [[nodiscard]] ImageHandle create_image(
      const extension::PixelData& pixels) override;
  /// Frees the image.
  /// \param image This backend's handle, from create_image().
  void release_image(ImageHandle image) override;
  /// A CPU raster surface of the window's size, or for SurfaceKind::gpu one
  /// over the default framebuffer of the window's OpenGL context
  /// (NativeWindow::gl_proc_address, current on this thread, which must also be
  /// current when the surface is resized, drawn and destroyed); nullptr if that
  /// fails or Skia has no OpenGL.
  /// \param window The native window to draw into.
  /// \param kind SurfaceKind::cpu for a raster surface, SurfaceKind::gpu for
  /// the
  /// window's OpenGL framebuffer.
  /// \return The surface; nullptr if it cannot be made.
  [[nodiscard]] extension::SurfaceRef create_window_surface(
      const extension::NativeWindow& window,
      extension::SurfaceKind kind) override;
  /// A CPU raster surface of \a device pixels, rounded.
  /// \param device The size in device pixels; rounded.
  /// \param scale Device pixels per logical pixel; greater than 0.
  /// \return The surface; nullptr for a size or scale that is not finite, or
  /// if Skia cannot make it.
  [[nodiscard]] extension::SurfaceRef create_offscreen_surface(
      Size device, float scale) override;
  /// A new raster of the given size; the content is lost.
  /// \param surface A surface of this backend.
  /// \param device The new size in device pixels.
  /// \param scale The new number of device pixels per logical pixel.
  void resize_surface(extension::Surface& surface, Size device,
                      float scale) override;
  /// Clears \a surface to \a clear.
  /// \param surface A surface of this backend.
  /// \param clear The color the whole surface is cleared to.
  void begin_frame(extension::Surface& surface, const Color& clear) override;
  /// Clips the frame to \a damage (an SkRegion of its device rectangles) and
  /// clears it there; the whole surface after it was adapted to the blending.
  /// \param surface A surface of this backend.
  /// \param clear The color the damaged area is cleared to.
  /// \param damage The rectangles to draw anew, in logical pixels; empty draws
  /// the whole surface.
  void begin_partial_frame(extension::Surface& surface, const Color& clear,
                           std::span<const Rect> damage) override;
  /// Draws \a list at \a offset (logical pixels).
  /// \param list The list to draw.
  /// \param offset Where the list's origin goes, in logical pixels of the
  /// surface.
  void render(const DisplayList& list, Point offset) override;
  /// Ends the frame; a GPU surface's commands go to the GPU, the caller swaps
  /// the buffers.
  /// \param surface The surface the frame was begun on.
  void end_frame(extension::Surface& surface) override;

 private:
  // Begins a frame on \a surface, adapted to the blending; its
  // canvas, nullptr if none, \a adapted whether it was made anew.
  SkCanvas* start_frame(extension::Surface& surface, bool* adapted);
  friend class PdfDocument;
  friend class ngui::print::SkiaPrintService;

  struct Data;

  // Draws \a list on \a canvas at \a offset, \a scale device units
  // per logical pixel. For \a vector canvases (documents) the canvas
  // may map device units to its own; clips are then set as paths,
  // since regions ignore the canvas matrix.
  void render_on_canvas(SkCanvas* canvas, const DisplayList& list, Point offset,
                        float scale, bool vector);

  std::unique_ptr<Data> data_;
};

}  // namespace ngui::gfx
