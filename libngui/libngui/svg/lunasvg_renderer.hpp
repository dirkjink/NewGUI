/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief LunaSvgRenderer: the vector icon renderer for SVG.

#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>

#include <libngui/error.hpp>
#include <libngui/export_svg.hpp>
#include <libngui/gfx/icon_utils.hpp>

namespace ngui::svg {

/// The vector icon renderer for SVG (library ngui_svg, vcpkg feature svg):
/// lunasvg reads the icon, its rasterizer plutovg draws it, independent of
/// the drawing backend. Install it with VectorIconRenderer::set_default().
/// It blends in linear light as Haiku's IconRenderer does: the icon's colors
/// go through a gamma table of 2.2 before drawing, the pixels through its
/// inverse after, so semi-transparent shadows and edges look as in Haiku.
/// Dashed strokes are drawn dashed where they can be seen, at most 100 000
/// dashes per path, otherwise solid: NewGUI's plutovg (overlay port
/// vcpkg-ports/plutovg) bounds them. Media queries on the width are
/// resolved for the width drawn (resolve_media_queries()), so Haiku's icons
/// show their level of detail. An SVG whose
/// content reaches more than 65536 pixels out of the bitmap is bad_data:
/// plutovg's rasterizer hangs on such coordinates where long has 32 bits
/// (Windows). Clip paths and masks are not measured; NewGUI's plutovg
/// (overlay port vcpkg-ports/plutovg) clamps their points instead. An SVG with
/// more than 8 `<svg>` elements, the outer one included, is bad_data as
/// well: lunasvg's work for the viewports of nested ones doubles with
/// every level.
///
/// \code
/// ngui::svg::LunaSvgRenderer icons;
/// ngui::gfx::VectorIconRenderer::set_default(&icons);
/// \endcode
class LIBNGUI_SVG_EXPORT LunaSvgRenderer : public gfx::VectorIconRenderer {
 public:
  /// Draws the SVG \a icon into \a result (rgba32), fitted by its width and
  /// height (or view box), centered; invalid_argument for another bitmap,
  /// bad_data for an SVG lunasvg cannot read, without size, reaching too far or
  /// with too many `<svg>` elements.
  /// \param icon The SVG document's bytes.
  /// \param result The bitmap to draw into, valid and ColorSpace::rgba32; its
  /// size sets the icon's size.
  /// \return Nothing on success; ErrorCode::invalid_argument for another
  /// bitmap, ErrorCode::bad_data for an SVG it cannot draw as described.
  std::expected<void, Error> render(std::span<const std::uint8_t> icon,
                                    gfx::Bitmap& result) const override;
  /// The SVG's width and height (from its view box where it has none); bad_data
  /// for an SVG lunasvg cannot read, without size or with too many `<svg>`
  /// elements.
  /// \param icon The SVG document's bytes.
  /// \return The SVG's width and height, in pixels; ErrorCode::bad_data for an
  /// SVG it cannot read, without size or with too many `<svg>` elements.
  [[nodiscard]] std::expected<gfx::Size, Error> intrinsic_size(
      std::span<const std::uint8_t> icon) const override;
  /// The point cx, cy of the element \a id (a circle; numbers in user units,
  /// alone or in px), through its transforms and the view box, where render()
  /// would put it in a bitmap of \a size. invalid_argument for a size no bitmap
  /// has (below 1 pixel, at least 2^31, or NaN), bad_data for an SVG lunasvg
  /// cannot read, without size or with too many `<svg>` elements, or a center
  /// in other units.
  /// \param icon The SVG document's bytes.
  /// \param id The id of the circle element.
  /// \param size The size of the bitmap render() would draw into, in pixels.
  /// \return The center in the bitmap's pixels; std::nullopt if \a icon has no
  /// element \a id; ErrorCode::invalid_argument or ErrorCode::bad_data as
  /// above.
  [[nodiscard]] std::expected<std::optional<gfx::Point>, Error> circle_center(
      std::span<const std::uint8_t> icon, std::string_view id,
      gfx::Size size) const override;
};

}  // namespace ngui::svg
