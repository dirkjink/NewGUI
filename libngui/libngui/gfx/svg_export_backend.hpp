/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief SvgExportBackend: a DisplayList as an SVG document.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/display_list.hpp>
#include <libngui/gfx/export_options.hpp>
#include <libngui/gfx/extension/backend.hpp>
#include <libngui/gfx/rect.hpp>

#include <expected>
#include <ostream>
#include <string>

namespace ngui::text {
class TextSystem;
}  // namespace ngui::text

namespace ngui::gfx {

/// The SVG export backend (specification 19.3, module M20): a DisplayList as an
/// SVG document.
///
/// - Axis-parallel rectangles and lines become `<rect>` with
///   `shape-rendering="crispEdges"` (rule A1), frames lie inside (6.1),
///   rounded rectangles, rings, arcs and paths become `<path>`.
/// - Linear gradients and clip regions go into `<defs>`, once each; images
///   as PNG data: URIs, once each, drawn with `<use>`; nested lists become
///   `<g transform="translate(…)">`.
/// - Glyph runs are the glyphs' outlines from the text system
///   (TextSystem::glyph_outline()), each glyph once in `<defs>`, or `<text>`
///   with the font's family and per-character positions (ExportOptions::
///   TextMode).
///
/// The output is deterministic (E1): the same list and options give the same
/// bytes, with ids numbered in order of first use and numbers with at most
/// three decimals. The viewBox is the bounds in logical pixels, width and
/// height the bounds times the scale (E2); colors are `#rrggbb` with a separate
/// opacity (E3).
class LIBNGUI_EXPORT SvgExportBackend final {
 public:
  /// Glyphs from \a text (outlines, family names); TextSystem::get_default() if
  /// nullptr.
  /// \param text The text system for glyph outlines and family names, or
  /// nullptr for the default; not owned, it must outlive the backend.
  explicit SvgExportBackend(const text::TextSystem* text = nullptr);
  ~SvgExportBackend() = default;
  SvgExportBackend(const SvgExportBackend&) = delete;
  SvgExportBackend& operator=(const SvgExportBackend&) = delete;
  SvgExportBackend(SvgExportBackend&&) = delete;
  SvgExportBackend& operator=(SvgExportBackend&&) = delete;

  /// The core profile, Bézier paths and concave polygons.
  /// \return The capabilities: core, `bezier_paths` and `concave_polygons`.
  [[nodiscard]] static extension::Caps capabilities();
  /// Writes \a list as SVG.
  /// \param list The list to write.
  /// \param bounds The area to export, in logical pixels; becomes the viewBox.
  /// \param out The stream the SVG document is written to.
  /// \param options The scale and the text mode.
  /// \return Nothing on success; ErrorCode::invalid_argument for empty or
  /// non-finite \a bounds or a scale that is not positive and finite,
  /// ErrorCode::io_error if \a out fails.
  [[nodiscard]] std::expected<void, Error> write(const DisplayList& list,
                                                 const Rect& bounds,
                                                 std::ostream& out,
                                                 const ExportOptions& options);

 private:
  const text::TextSystem* text_;
};

/// \a list as an SVG document of \a bounds, through SvgExportBackend with
/// \a text (TextSystem::get_default() if nullptr).
/// \param list The list to export.
/// \param bounds The area to export, in logical pixels; becomes the viewBox.
/// \param options The scale and the text mode.
/// \param text The text system for glyphs, or nullptr for the default.
/// \return The SVG document; ErrorCode::invalid_argument for empty bounds or
/// a scale that is not positive.
[[nodiscard]] LIBNGUI_EXPORT std::expected<std::string, Error> export_svg(
    const DisplayList& list, const Rect& bounds,
    const ExportOptions& options = {}, const text::TextSystem* text = nullptr);

}  // namespace ngui::gfx
