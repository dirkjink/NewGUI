/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief The interface a drawing backend implements: Backend, Surface and
/// their capabilities.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/color.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/gfx/rect.hpp>
#include <libngui/gfx/size.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace ngui::gfx::extension {

/// What a backend can do beyond the core profile (specification 12).
struct Caps {
  bool core = true;                ///< Always true.
  bool gpu_surfaces = false;       ///< SurfaceKind::gpu (13.3).
  bool affine_transform = false;   ///< Extended profile (16).
  bool path_clip = false;          ///< Extended profile.
  bool bezier_paths = false;       ///< Extended profile.
  bool concave_polygons = false;   ///< Extended profile.
  bool radial_gradient = false;    ///< Extended profile.
  bool conic_gradient = false;     ///< Extended profile.
  bool blend_modes = false;        ///< Extended profile.
  bool offscreen_targets = false;  ///< Extended profile.
  bool blur_filter = false;        ///< Extended profile.
  /// Blending::linear (specification 24.1).
  bool linear_blending = false;

  /// All flags equal.
  /// \param other The capabilities to compare with.
  /// \return Whether every flag is the same in both.
  bool operator==(const Caps& other) const = default;
};

/// How a backend blends colors and interpolates gradients (specification 4.3
/// and 24.1).
enum class Blending : std::uint8_t {
  /// In the sRGB-encoded values, gamma-naive, as Haiku's app_server draws (the
  /// default).
  encoded,
  /// In linear light: semi-transparent paint and antialiased edges as light
  /// physically adds up, only if Caps::linear_blending. The pixels stay
  /// sRGB-encoded.
  linear
};

/// The kind of a window surface (specification 13.3).
enum class SurfaceKind : std::uint8_t {
  cpu_raster,  ///< Rendered by the CPU, shown by the CPU presenter.
  gpu          ///< Rendered by the GPU, only if Caps::gpu_surfaces.
};

/// An image as handed to a backend (specification 9): RGBA, 8 bits per
/// component, **not** premultiplied, sRGB-encoded, rows from top to bottom. The
/// backend converts it to its own format. Borrowed: whoever passes it keeps the
/// bytes alive for the duration of the call.
struct LIBNGUI_EXPORT PixelData {
  std::int32_t width;   ///< Width in pixels, > 0.
  std::int32_t height;  ///< Height in pixels, > 0.
  std::size_t stride;   ///< Bytes per row, at least `width * 4`.
  /// `height` rows of `stride` bytes; the last row may
  /// end after `width * 4` bytes.
  std::span<const std::uint8_t> bytes;

  /// Positive extent, a sufficient stride, enough bytes.
  /// \return true if width and height are positive, the stride holds a row
  /// and #bytes holds all rows; false otherwise.
  [[nodiscard]] bool is_valid() const;
};

/// The pixel layout of a CPU surface, as the CPU presenter reads it.
enum class PixelFormat : std::uint8_t {
  rgba8_premul,  ///< R, G, B, A bytes, premultiplied alpha.
  /// B, G, R, A bytes, premultiplied alpha (Skia's N32 on x86).
  bgra8_premul
};

/// Read access to the pixels of a CPU surface.
struct CpuPixels {
  std::int32_t width;   ///< Width in device pixels.
  std::int32_t height;  ///< Height in device pixels.
  std::size_t stride;   ///< Bytes per row.
  PixelFormat format;   ///< Byte order and alpha.
  /// The pixels, valid until the next frame or resize.
  std::span<const std::byte> bytes;
};

/// Where a backend renders: a window or an offscreen buffer (specification 12
/// and 13.3). The device size is in physical pixels; the scale is applied by
/// the backend, a DisplayList does not know it (specification 4.2).
class LIBNGUI_EXPORT Surface {
 public:
  Surface() = default;
  virtual ~Surface() = default;
  Surface(const Surface&) = delete;
  Surface& operator=(const Surface&) = delete;
  Surface(Surface&&) = delete;
  Surface& operator=(Surface&&) = delete;

  /// Size in device pixels.
  /// \return The width and height, in device pixels.
  [[nodiscard]] virtual Size device_size() const = 0;
  /// Device pixels per logical pixel, > 0.
  /// \return The scale, device pixels per logical pixel; greater than 0.
  [[nodiscard]] virtual float scale() const = 0;
  /// CPU or GPU.
  /// \return Whether the CPU or the GPU renders it.
  [[nodiscard]] virtual SurfaceKind kind() const = 0;
  /// The pixels of a CPU surface; nothing for a GPU surface or a backend that
  /// does not rasterize.
  /// \return Read access to the pixels, valid until the next frame or resize;
  /// std::nullopt for a GPU surface or a backend that does not rasterize.
  [[nodiscard]] virtual std::optional<CpuPixels> pixels() const = 0;

  /// device_size() divided by scale().
  /// \return The size, in logical pixels.
  [[nodiscard]] Size logical_size() const;
};

/// A shared surface.
using SurfaceRef = std::shared_ptr<Surface>;

/// The window a surface shows in (gfx/extension/native_window.hpp), filled in
/// by the platform layer (specification 12); the Canvas layer only passes it
/// through.
struct NativeWindow;

/// Renders DisplayLists (specification 12). A backend implements the whole core
/// profile and passes the conformance tests (21); it skips operations it does
/// not know and must not crash on them.
///
/// Images: create_image() makes a resource of this backend and returns its own
/// handle for it. The handles a View uses are the frontend-wide ones of
/// ImageRegistry, which maps them to the handles of each backend; a backend
/// looks them up with ImageRegistry::backend_image(). A backend calls
/// ImageRegistry::detach_backend() in its destructor.
///
/// Fonts: add_font() gives the backend the font file behind a FontId, the same
/// file the text subsystem shapes with (13.4); a glyph run in a font the
/// backend does not know is skipped. Window adds the fonts of
/// TextSystem::get_default() before its first frame, and those the text system
/// loads later (a fallback) before the frame that uses them.
///
/// Threads (\ref threads): a backend has one render thread, the thread that
/// draws with it. For the backend of a Window that is the window's thread; for
/// a backend the platform draws GPU surfaces with, the main thread. Every
/// member of the backend and of its surfaces is called on the render thread
/// only, unless its own documentation says thread-safe. A thread-safe member
/// is called from any thread, also while the render thread is in a frame, so
/// an implementation has to lock for it. The statement at the member is the
/// one that holds; this block lists no members.
class LIBNGUI_EXPORT Backend {
 public:
  Backend() = default;
  virtual ~Backend() = default;
  Backend(const Backend&) = delete;
  Backend& operator=(const Backend&) = delete;
  Backend(Backend&&) = delete;
  Backend& operator=(Backend&&) = delete;

  /// What this backend supports.
  /// \return The flags of what it supports beyond the core profile.
  [[nodiscard]] virtual Caps capabilities() const = 0;

  /// A resource for \a pixels; 0 if it cannot be created. Thread-safe.
  /// \param pixels The image, which has to live only during the call.
  /// \return The backend's own handle for the image; 0 if it cannot be
  /// created.
  [[nodiscard]] virtual ImageHandle create_image(const PixelData& pixels) = 0;
  /// Frees the resource \a image. Thread-safe.
  /// \param image A handle create_image() of this backend returned.
  virtual void release_image(ImageHandle image) = 0;

  /// Makes face \a face_index of \a font_file (0 unless it is a collection) the
  /// font of the glyph runs in \a font. The bytes have to live only for the
  /// call. A font \a font has already stays: remove_fonts() first for the
  /// fonts of another text system (ADR-138). Thread-safe.
  /// \param font The id the glyph runs use for the font.
  /// \param font_file The bytes of the font file, which have to live only
  /// during the call.
  /// \param face_index The face in a collection; 0 for a single font. The
  /// upper 16 bits are the named instance of a variable font, from 1, 0 for
  /// the default one; a backend that cannot vary fonts draws the default one.
  /// \return Nothing if the backend took the font; ErrorCode::already_exists
  /// if \a font has one, ErrorCode::bad_data if the backend cannot read it,
  /// ErrorCode::not_supported by default: a backend that does not draw text.
  [[nodiscard]] virtual std::expected<void, Error> add_font(
      FontId font, std::span<const std::byte> font_file,
      std::uint32_t face_index = 0);
  /// Forgets every font add_font() gave, for the fonts of another text system,
  /// whose ids may be the same. Nothing by default. Thread-safe.
  virtual void remove_fonts();
  /// \a pixels as a PNG file, by the backend's encoder (specification 19.1,
  /// S4); not_supported by default. Thread-safe.
  /// \param pixels The image to encode, which has to live only during the call.
  /// \return The bytes of the PNG file, or an Error; ErrorCode::not_supported
  /// by default.
  [[nodiscard]] virtual std::expected<std::vector<std::byte>, Error> encode_png(
      const PixelData& pixels);

  /// How the frames begun from now on blend; a surface made for the other way
  /// is adapted at begin_frame(). Ignored by default: a backend without
  /// Caps::linear_blending blends Encoded. Render thread only.
  /// \param blending Whether to blend in the encoded values or in linear
  /// light.
  virtual void set_blending(Blending blending);
  /// A surface for \a window; nullptr if \a kind is not supported. Render
  /// thread only.
  /// \param window The platform's window the surface shows in.
  /// \param kind Whether the CPU or the GPU renders the surface.
  /// \return The new surface, shared; nullptr if \a kind is not supported.
  [[nodiscard]] virtual SurfaceRef create_window_surface(
      const NativeWindow& window, SurfaceKind kind) = 0;
  /// A CPU surface without a window, for tests.
  /// \param device The size, in device pixels.
  /// \param scale Device pixels per logical pixel, greater than 0.
  /// \return The new surface, shared; nullptr if \a device is not finite or
  /// rounds to no pixel, \a scale is not finite and greater than 0, or the
  /// pixels cannot be allocated.
  [[nodiscard]] virtual SurfaceRef create_offscreen_surface(Size device,
                                                            float scale) = 0;
  /// Changes size and scale of \a surface.
  /// \param surface A surface of this backend.
  /// \param device The new size, in device pixels.
  /// \param scale The new device pixels per logical pixel, greater than 0.
  virtual void resize_surface(Surface& surface, Size device, float scale) = 0;

  /// Starts a frame on \a surface, cleared to \a clear.
  /// \param surface The surface to render into, of this backend.
  /// \param clear The color the whole surface is cleared to.
  virtual void begin_frame(Surface& surface, const Color& clear) = 0;
  /// Starts a frame that draws only \a damage anew (logical rectangles at the
  /// surface's scale, rounded outwards to device pixels): cleared to \a clear
  /// there, render() clipped to it, the rest of the surface keeps the pixels of
  /// the frames before (specification 24.12). The caller draws the whole
  /// surface after making or resizing it. By default, and for an empty
  /// \a damage, begin_frame(): a backend may always draw more than \a damage.
  /// \param surface The surface to render into, of this backend.
  /// \param clear The color the damaged area is cleared to.
  /// \param damage The rectangles to draw anew, in logical pixels; empty for
  /// the whole surface.
  virtual void begin_partial_frame(Surface& surface, const Color& clear,
                                   std::span<const Rect> damage);
  /// Renders \a list at \a offset into the current frame.
  /// \param list The display list to render.
  /// \param offset Where the list's origin goes on the surface, in logical
  /// pixels.
  virtual void render(const DisplayList& list, Point offset) = 0;
  /// Ends the frame and presents it.
  /// \param surface The surface the frame was begun on.
  virtual void end_frame(Surface& surface) = 0;
};

}  // namespace ngui::gfx::extension
