/*
 * Copyright 2006-2009, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Cursor: a mouse cursor, one of the system's (StandardCursor) or one
/// of its own image.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/platform/extension/platform.hpp>
#include <libngui/standard_cursor.hpp>

#include <cstddef>
#include <expected>
#include <memory>
#include <span>
#include <string_view>

namespace ngui {

namespace gfx {
class Bitmap;
}

/// A mouse cursor (Haiku's BCursor): one of the system's, or an image of its
/// own with a hot spot. View::set_view_cursor() shows it over a view,
/// Application::set_cursor() everywhere else.
///
/// Differences to Haiku: no archiving; a cursor is a value without a server
/// token (copies share the image); an image cursor is made from a gfx::Bitmap's
/// pixels at the time (Haiku: B_RGBA32 or B_CMAP8 only, here any color space).
/// The R5 cursor data (68 bytes) is taken as a span. New in NewGUI: cursors
/// drawn from SVG (from_svg()), with the hot spot in the SVG.
class LIBNGUI_EXPORT Cursor {
 public:
  /// A system cursor.
  /// \param id Which of the system's cursors.
  explicit Cursor(StandardCursor id);
  /// A cursor of the pixels of \a bitmap, its hot spot at \a hotspot (in the
  /// bitmap's pixels, clamped to it); init_check() fails for an invalid or
  /// empty bitmap.
  /// \param bitmap The image; its pixels are copied, in any color space.
  /// \param hotspot The pixel that points, in the bitmap's pixels; clamped to
  /// the bitmap, rounded down.
  Cursor(const gfx::Bitmap& bitmap, gfx::Point hotspot);
  /// A cursor of R5's format: 16 × 16 pixels at 1 bit, size 16, depth 1, the
  /// hot spot's y and x, 32 bytes of colors (1 for black), 32 bytes of mask (1
  /// for shown). init_check() fails for other data.
  /// \param cursor_data The 68 bytes of an R5 cursor, as described above.
  explicit Cursor(std::span<const std::byte> cursor_data);
  /// NewGUI: a cursor drawn from the SVG \a svg by
  /// VectorIconRenderer::get_default(), at the SVG's width and height times
  /// \a scale (2 on a screen of double density), whole pixels rounded up. The
  /// hot spot is the center of a circle element in the SVG whose id is
  /// svg_hotspot_id; its transforms and the view box count. Either r="0", so
  /// that it draws nothing, with cx and cy in the SVG's user units; or a
  /// radius with fill="none" and no stroke, which an SVG editor can pick and
  /// move, with cx and cy in any unit, and neither clipped nor masked itself.
  /// Without one it is the top left pixel. The hot spot lies on the pixel it
  /// falls into, as the gfx::Bitmap constructor places it. not_supported
  /// without a renderer, invalid_argument for a scale that is not positive or a
  /// cursor larger than svg_max_size pixels, bad_data for an SVG the renderer
  /// cannot read or a hot spot it cannot tell.
  /// \param svg The SVG document as bytes; not kept after the call.
  /// \param scale Factor for the SVG's width and height; must be positive.
  /// \return The cursor, or the error named above (not_supported,
  /// invalid_argument, bad_data; out_of_memory if no bitmap could be made).
  [[nodiscard]] static std::expected<Cursor, Error> from_svg(
      std::span<const std::byte> svg, float scale = 1);
  /// The id of the circle that marks the hot spot of a cursor drawn from SVG
  /// (from_svg()).
  static constexpr std::string_view svg_hotspot_id = "ngui.hotspot";
  /// The largest width and height of a cursor drawn from SVG, in pixels.
  static constexpr float svg_max_size = 512;

  /// Whether the cursor was made; invalid_argument otherwise.
  /// \return Nothing if the cursor was made, ErrorCode::invalid_argument if its
  /// bitmap or data were invalid.
  [[nodiscard]] std::expected<void, Error> init_check() const;
  /// The same system cursor, or the same image.
  /// \param other The cursor to compare with.
  /// \return true if both show the same system cursor or the same image (and
  /// both are valid or both invalid), false otherwise.
  bool operator==(const Cursor& other) const;

  /// NewGUI: what the platform shows.
  /// \return The system cursor id or the image with its hot spot, as handed to
  /// the platform; valid as long as the cursor.
  [[nodiscard]] const platform::extension::CursorSpec& shape() const;

 private:
  platform::extension::CursorSpec shape_;
  bool valid_ = true;
};

}  // namespace ngui
