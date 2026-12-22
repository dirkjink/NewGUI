/*
 * Copyright 2026, The NewGUI Authors. All rights reserved.
 * Distributed under the terms of the MIT License.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/// \file
/// \brief A DisplayList as deterministic text, for snapshot tests and
/// debugging.

#include <libngui/export.hpp>
#include <libngui/gfx/display_list.hpp>

#include <string>

namespace ngui::gfx {

/// The DisplayList \a list as deterministic text (specification 15), for
/// snapshot tests and debugging: one line per operation with its name and
/// arguments, a `clip` line whenever the clip region changes (with all its
/// rectangles), nested lists indented below their DrawList. Numbers are
/// rounded to three decimals with trailing zeros removed, so the text is
/// the same on every platform. Lists nest at most DisplayList::max_depth
/// levels and are written down to that level, so every list of the Canvas or
/// of DisplayList::deserialize() is written completely; were one ever nested
/// deeper, the line `nested too deeply, not written` would stand below its
/// DrawList in its place.
///
/// \code
/// DisplayList bounds=[0 0 100 100] ops=2
/// clip [0 0 100 100]
/// FillRect rect=[0 0 50 50] color=(1 0 0 1) width=1 cap=Butt join=Miter aa=1
/// StrokeArc oval=[0 0 20 20] start=0 sweep=270 color=(0 0 0 1) width=1 …
/// \endcode
/// \param list The list to write, with its nested lists.
/// \return The text, one line per operation, each ending in a newline.
[[nodiscard]] LIBNGUI_EXPORT std::string dump_text(const DisplayList& list);

}  // namespace ngui::gfx
