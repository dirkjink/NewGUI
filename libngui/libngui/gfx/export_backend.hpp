/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief ExportBackend: writes a DisplayList into a document format.

#include <cstdint>
#include <expected>
#include <ostream>

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>

namespace ngui::gfx {

/// How an export backend writes a DisplayList (specification 19.2).
struct LIBNGUI_EXPORT ExportOptions {
  /// How glyph runs are written.
  enum class TextMode : std::uint8_t {
    paths,  ///< The outlines of the glyphs: looks the same everywhere.
    /// The text with its font: selectable and searchable; falls back to paths
    /// where the glyphs do not map 1:1 to characters.
    text
  };

  TextMode text = TextMode::paths;  ///< How glyph runs are written.
  /// Images as data: URIs; otherwise without their pixels.
  bool embed_images = true;
  bool pretty = false;  ///< Indentation and line breaks.
  /// Factor for the size of the result; its coordinates stay logical.
  float scale = 1.0F;
};

/// Writes a DisplayList to a file format without rasterizing it (specification
/// 19.2): the same lists as the render backends, under the same rules (R1 to
/// R3), with the whole core profile.
class LIBNGUI_EXPORT ExportBackend {
 public:
  ExportBackend() = default;
  virtual ~ExportBackend() = default;
  ExportBackend(const ExportBackend&) = delete;
  ExportBackend& operator=(const ExportBackend&) = delete;
  ExportBackend(ExportBackend&&) = delete;
  ExportBackend& operator=(ExportBackend&&) = delete;

  /// What it can write; at least the core profile.
  /// \return The capabilities this backend writes; always includes the core
  /// profile.
  [[nodiscard]] virtual extension::Caps capabilities() const = 0;
  /// Writes \a list, cut to \a bounds (logical pixels), to \a out.
  /// invalid_argument for empty bounds or a scale that is not positive,
  /// io_error if \a out fails.
  /// \param list The drawing to write.
  /// \param bounds The area to write, in logical pixels; must not be empty.
  /// \param out The stream to write to.
  /// \param options Text mode, image embedding, indentation and scale; the
  /// scale must be positive.
  /// \return Nothing on success; ErrorCode::invalid_argument for empty \a
  /// bounds or a scale that is not positive, ErrorCode::io_error if \a out
  /// fails.
  virtual std::expected<void, Error> write(const DisplayList& list,
                                           const Rect& bounds,
                                           std::ostream& out,
                                           const ExportOptions& options) = 0;
};

}  // namespace ngui::gfx
