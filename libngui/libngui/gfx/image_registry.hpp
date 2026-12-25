// SPDX-FileCopyrightText: 2026 The NewGUI Authors
//
// SPDX-License-Identifier: MIT

#pragma once

/// \file
/// \brief ImageRegistry: the images views draw, by ImageHandle.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/glyph_run.hpp>
#include <libngui/gfx/size.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ngui::gfx {

/// The frontend-wide images (specification 9): hands out the ImageHandle that
/// Views draw with, keeps the pixels, counts references, and maps each handle
/// to the resource of every backend that drew it. Switching the backend
/// therefore needs no change in any View.
///
/// - add() copies the pixels and returns a handle with one reference,
///   which belongs to the caller. Handles are never reused.
/// - Every DisplayList that draws an image holds a reference of its own,
///   given back when it is destroyed, so an image lives as long as any list
///   uses it. A list being recorded takes it at its first draw of the image
///   (Canvas::draw_image()), so the owner may release its handle right after
///   drawing; a deserialized list takes it when it is made.
/// - The last release() frees the pixels and calls Backend::release_image()
///   on every backend that has a resource for it.
///
/// Thread-safe. The registry calls Backend::create_image() and
/// Backend::release_image() while holding its lock; a backend must not call
/// back into the registry from them.
class LIBNGUI_EXPORT ImageRegistry {
 public:
  /// An empty registry; normally get_default() is used.
  ImageRegistry() = default;
  ~ImageRegistry() = default;

  /// Not copyable.
  ImageRegistry(const ImageRegistry&) = delete;
  /// Not copyable.
  ImageRegistry& operator=(const ImageRegistry&) = delete;
  ImageRegistry(ImageRegistry&&) = delete;
  ImageRegistry& operator=(ImageRegistry&&) = delete;

  /// The registry of the process; the one DisplayLists use.
  /// \return The process-wide registry; it lives until the process ends.
  [[nodiscard]] static ImageRegistry& get_default();

  /// A new handle for a copy of \a pixels, with one reference;
  /// ErrorCode::invalid_argument if \a pixels is not valid,
  /// ErrorCode::out_of_range once the 2^32 - 1 handles of the process are
  /// spent (handles are not reused), ErrorCode::out_of_memory if there is no
  /// memory for the copy.
  /// \param pixels The pixels to copy; the registry keeps no reference to them.
  /// \param logical_size logical_size() of the image; std::nullopt for as many
  /// logical pixels as it has pixels.
  /// \return The new handle, whose one reference belongs to the caller;
  /// ErrorCode::invalid_argument, ErrorCode::out_of_range or
  /// ErrorCode::out_of_memory as above.
  [[nodiscard]] std::expected<ImageHandle, Error> add(
      const extension::PixelData& pixels,
      std::optional<Size> logical_size = std::nullopt);
  /// Adds a reference; not_found (and nothing changes) for an unknown handle.
  /// \param image The handle to add a reference to.
  /// \return Nothing if the reference was added; ErrorCode::not_found for an
  /// unknown handle.
  [[nodiscard]] std::expected<void, Error> retain(ImageHandle image);
  /// Gives a reference back; the last one frees the image. not_found (and
  /// nothing changes) for an unknown handle.
  /// \param image The handle whose reference is given back.
  /// \return Nothing if the reference was given back; ErrorCode::not_found for
  /// an unknown handle.
  [[nodiscard]] std::expected<void, Error> release(ImageHandle image);

  /// References of \a image, if it is known.
  /// \param image The handle to look up.
  /// \return The number of references, at least 1; std::nullopt for an
  /// unknown handle.
  [[nodiscard]] std::optional<std::uint32_t> reference_count(
      ImageHandle image) const;
  /// Width and height in pixels, if \a image is known.
  /// \param image The handle to look up.
  /// \return Width and height in pixels; std::nullopt for an unknown handle.
  [[nodiscard]] std::optional<Size> pixel_size(ImageHandle image) const;
  /// The size \a image has on the screen beside a label, in logical pixels:
  /// smaller than pixel_size() for an icon drawn for a scale above 1. A look
  /// draws the icon of a control at this size.
  /// \param image The handle to look up.
  /// \return Width and height in logical pixels; std::nullopt for an unknown
  /// handle.
  [[nodiscard]] std::optional<Size> logical_size(ImageHandle image) const;
  /// A copy of the pixels of \a image, if it is known: pixel_size() rows of
  /// RGBA, 8 bits each, not premultiplied, without padding; for export
  /// backends, which encode them themselves.
  /// \param image The handle to look up.
  /// \return The RGBA bytes; std::nullopt for an unknown handle.
  [[nodiscard]] std::optional<std::vector<std::uint8_t>> pixels(
      ImageHandle image) const;

  /// The resource of \a backend for \a image, created with
  /// Backend::create_image() on first use; std::nullopt for an unknown handle
  /// or if the backend fails.
  /// \param image The frontend handle.
  /// \param backend The backend whose resource is wanted.
  /// \return The backend's own handle for the image, not 0; std::nullopt for an
  /// unknown handle or if the backend fails.
  [[nodiscard]] std::optional<ImageHandle> backend_image(
      ImageHandle image, extension::Backend& backend);
  /// Forgets all resources of \a backend, without calling it; for its
  /// destructor.
  /// \param backend The backend being destroyed; it is not called.
  void detach_backend(extension::Backend& backend);

 private:
  struct LIBNGUI_EXPORT Image {
    std::int32_t width;
    std::int32_t height;
    Size logical_size;
    std::vector<std::uint8_t> rgba;
    std::uint32_t references;
    std::vector<std::pair<extension::Backend*, ImageHandle>> resources;
  };

  mutable std::mutex lock_;
  std::unordered_map<ImageHandle, Image> images_;
  ImageHandle last_handle_ = 0;
};

}  // namespace ngui::gfx
