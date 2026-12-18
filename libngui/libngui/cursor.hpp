/*
 * Copyright 2006-2009, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief Mouse cursors: the system's standard cursors, and Cursor for a cursor
/// of its own image.

#include <libngui/error.hpp>
#include <libngui/export.hpp>
#include <libngui/gfx/point.hpp>
#include <libngui/platform/extension/platform.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string_view>

namespace ngui {

namespace gfx {
class Bitmap;
}

/// The system's mouse cursors (Haiku's BCursorID); the values are Haiku's. The
/// platform shows the nearest cursor it has: SDL has no context menu, copy,
/// link, help or zoom cursor and shows the arrow for them, the pointing hand
/// for follow_link and the move cursor for Grab and Grabbing.
enum class StandardCursor : std::uint8_t {
  system_default = 1,       ///< B_CURSOR_ID_SYSTEM_DEFAULT: the arrow.
  i_beam = 2,               ///< B_CURSOR_ID_I_BEAM: over text.
  context_menu = 3,         ///< B_CURSOR_ID_CONTEXT_MENU
  copy = 4,                 ///< B_CURSOR_ID_COPY
  cross_hair = 5,           ///< B_CURSOR_ID_CROSS_HAIR
  follow_link = 6,          ///< B_CURSOR_ID_FOLLOW_LINK: the pointing hand.
  grab = 7,                 ///< B_CURSOR_ID_GRAB
  grabbing = 8,             ///< B_CURSOR_ID_GRABBING
  help = 9,                 ///< B_CURSOR_ID_HELP
  i_beam_horizontal = 10,   ///< B_CURSOR_ID_I_BEAM_HORIZONTAL
  move = 11,                ///< B_CURSOR_ID_MOVE
  no_cursor = 12,           ///< B_CURSOR_ID_NO_CURSOR: none is shown.
  not_allowed = 13,         ///< B_CURSOR_ID_NOT_ALLOWED
  progress = 14,            ///< B_CURSOR_ID_PROGRESS
  resize_north = 15,        ///< B_CURSOR_ID_RESIZE_NORTH
  resize_east = 16,         ///< B_CURSOR_ID_RESIZE_EAST
  resize_south = 17,        ///< B_CURSOR_ID_RESIZE_SOUTH
  resize_west = 18,         ///< B_CURSOR_ID_RESIZE_WEST
  resize_north_east = 19,   ///< B_CURSOR_ID_RESIZE_NORTH_EAST
  resize_north_west = 20,   ///< B_CURSOR_ID_RESIZE_NORTH_WEST
  resize_south_east = 21,   ///< B_CURSOR_ID_RESIZE_SOUTH_EAST
  resize_south_west = 22,   ///< B_CURSOR_ID_RESIZE_SOUTH_WEST
  resize_north_south = 23,  ///< B_CURSOR_ID_RESIZE_NORTH_SOUTH
  resize_east_west = 24,    ///< B_CURSOR_ID_RESIZE_EAST_WEST
  resize_north_east_south_west =
      25,  ///< B_CURSOR_ID_RESIZE_NORTH_EAST_SOUTH_WEST
  resize_north_west_south_east =
      26,           ///< B_CURSOR_ID_RESIZE_NORTH_WEST_SOUTH_EAST
  zoom_in = 27,     ///< B_CURSOR_ID_ZOOM_IN
  zoom_out = 28,    ///< B_CURSOR_ID_ZOOM_OUT
  create_link = 29  ///< B_CURSOR_ID_CREATE_LINK
};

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
