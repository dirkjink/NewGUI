/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief ExportOptions: how a DisplayList is written into a document.

#include <cstdint>

namespace ngui::gfx {

/// How SvgExportBackend and PdfExportBackend write a DisplayList
/// (specification 19.2).
struct ExportOptions {
  /// How glyph runs are written.
  enum class TextMode : std::uint8_t {
    paths,  ///< The outlines of the glyphs: looks the same everywhere.
    /// The text with its font: selectable and searchable; falls back to paths
    /// where the glyphs do not map 1:1 to characters, and for text that XML
    /// cannot hold (a control character, bytes that are no UTF-8).
    text
  };

  TextMode text = TextMode::paths;  ///< How glyph runs are written.
  /// Images as data: URIs; otherwise without their pixels.
  bool embed_images = true;
  bool pretty = false;  ///< Indentation and line breaks.
  /// Factor for the size of the result; its coordinates stay logical.
  float scale = 1.0F;
};

}  // namespace ngui::gfx
