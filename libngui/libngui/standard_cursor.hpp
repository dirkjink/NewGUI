/*
 * Copyright 2006-2009, Haiku, Inc.
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 *
 * Ported from Haiku: headers/os/app/Cursor.h (commit b1d497bb69)
 */
#pragma once

/// \file
/// \brief StandardCursor: the system's mouse cursors. A header of its own, so
/// that the platform interface (platform::extension::CursorSpec) names them
/// without Cursor.

#include <cstdint>

namespace ngui {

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

}  // namespace ngui
